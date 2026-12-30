// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu
/* libnbt_aa_hook.so: the bigger SRM hook, loaded by libnbt_aa_guard.so (src/srm/aa_guard.c).
 *
 * srm.cfg puts only the tiny global guard into HmiMain3D's LD_PRELOAD through SRM's <EnvSpec>. The guard
 * checks disabled/stick and slot validity, marks a non-proven chosen slot unproven, writes /fs/ram3/nbt-aa-srm
 * and then dlopens this library from the chosen slot (slot-<x>/libnbt_aa_hook.so) and calls
 * nbt_aa_hook_start(slot, slot_dir). No checks already done by the guard are repeated here.
 *
 * Two ways to get the plugin running without REMOTE_HMI / TERMINAL_UI in the head unit's coding (the current
 * plugin normally needs both, README):
 *
 *   1. "coding": make HmiMain3D's coding queries answer as if REMOTE_HMI, A4A, A4A_REMOTE_APPS and TERMINAL_UI
 *      were coded aktiv. The four raw feature ids are resolved dynamically by name ("va_REMOTE_HMI", "va_A4A",
 *      "va_A4A_REMOTE_APPS", "va_TERMINAL_UI") from HmiMain3D's coding table in .data, and
 *      CVACoding::isCodingFeature is resolved via Itanium RTTI ("17CHmiVariantServer" -> getVariant tail-jump,
 *      with a call-site vote fallback using the resolved ids). Its first bytes are replaced by a jump to
 *      hook_isCodingFeature, which answers 1 for those four ids and forwards everything else to the original
 *      function. HmiMain3D then loads Plugins/NbtAndroidAuto, the loader and the real plugin as on a coded head
 *      unit.
 *
 *   2. "direct" (default): the raw CAFD features stay as coded. Before main(), CHmiVariantServer::getVariant
 *      (located by Itanium RTTI name "17CHmiVariantServer") is patched to answer 1 for the two derived coding
 *      features that gate A4A and Remoting in CHmiMainProcess::init (resolved dynamically from
 *      CHmiMainProcess::init around "NULL != m_pA4AProcUnit" and cross-checked with CSpecialAppsHelper::allow via
 *      RTTI "18CSpecialAppsHelper"). CHmiMainProcess::init then creates and starts its A4A and Remoting proc units
 *      and scans Plugins/NbtAndroidAuto even with REMOTE_HMI / A4A_REMOTE_APPS off. The slot's RAM link
 *      /fs/ram3/nbt-aa-slot and /fs/ram3/nbt-aa-slot-info are made as the loader makes them, the slot's
 *      libNbtAndroidAutoMain.so is loaded by this library and its nbt_aa_direct_attach() entry
 *      (aa_entry_plugin.cpp) starts the plugin's ManagedPluginApp itself (connector, create, activate).
 *
 * The mode is read from /var/opt/hmi/data/rw/NbtAndroidAutoRT/srm-mode ("1"/"coding" or "2"/"direct"); without
 * that file mode 2 is used. All findings and errors go to NbtAndroidAutoRT/logs/srm-hook.log (also
 * /dev/shmem/nbt-aa-srm-hook.log when the first cannot be opened).
 *
 * No HmiMain3D file on disk is changed: the overrides live in HmiMain3D's process memory only and end at the
 * next boot. Built with qcc (scripts/build_qnx.py); links only libc.
 */
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifndef NBT_AA_HOOK_HOST_TEST
#include <dlfcn.h>
#include <pthread.h>
#include <sched.h>
#include <time.h>
#include <devctl.h>
#include <sys/mman.h>
#include <sys/pathmgr.h>
#include <sys/procfs.h>
#endif

#define RT "/var/opt/hmi/data/rw/NbtAndroidAutoRT/"
#define SLOT_LINK "/fs/ram3/nbt-aa-slot"
#define SLOT_INFO "/fs/ram3/nbt-aa-slot-info"
#define MARK "/fs/ram3/nbt-aa-srm"
#define LOG1 RT "logs/srm-hook.log"
#define LOG2 "/dev/shmem/nbt-aa-srm-hook.log"   /* not /fs/ram3: it may not be mounted yet (worker()) */

/* raw coding feature names resolved dynamically from HmiMain3D's .data coding table */
static const char *const kCodingNames[] = {
    "va_REMOTE_HMI", "va_A4A", "va_A4A_REMOTE_APPS", "va_TERMINAL_UI"
};
#define N_CODING_IDS (sizeof(kCodingNames) / sizeof(kCodingNames[0]))

#ifdef NBT_AA_HOOK_HOST_TEST
static void hlog(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    (void)vfprintf(stderr, fmt, ap);
    (void)fputc('\n', stderr);
    va_end(ap);
}
#else
static unsigned g_codingIds[N_CODING_IDS];
static unsigned g_derivedId1 = 0;
static unsigned g_derivedId2 = 0;
static char g_slot = 'a';
static char g_slotDir[160];

static int length(const char *s) { int n = 0; while (s[n]) ++n; return n; }

static void hlog(const char *fmt, ...)
{
    char line[480];
    va_list ap;
    int n;
    int fd;
    va_start(ap, fmt);
    n = vsnprintf(line, sizeof(line) - 2, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if (n > (int)sizeof(line) - 2) n = (int)sizeof(line) - 2;
    line[n++] = '\n';
    fd = open(LOG1, O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd < 0) fd = open(LOG2, O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd >= 0) { (void)write(fd, line, (unsigned)n); close(fd); }
}

static int read_small(const char *path, char *buf, int size)
{
    int fd = open(path, O_RDONLY), n;
    if (fd < 0) return -1;
    n = (int)read(fd, buf, (unsigned)(size - 1));
    close(fd);
    if (n < 0) return -1;
    buf[n] = 0;
    return n;
}

/* mode from NbtAndroidAutoRT/srm-mode: "1"/"coding" -> 1 (coding override), absent or "2"/"direct" -> 2 */
static int read_mode(void)
{
    char buf[64];
    int n = read_small(RT "srm-mode", buf, sizeof(buf));
    if (n > 0) {
        if (buf[0] == '1' || (n >= 6 && strncmp(buf, "coding", 6) == 0)) return 1;
    }
    return 2;
}
#endif

/* ---------------------------------------------------------------------------------------------------------------- */
/* process maps (as src/idrive/aa_entry_plugin.cpp's oeMaps) */

typedef struct { unsigned long long start, end; int x, w; } Map;
#define MAX_MAPS 1024

#ifndef NBT_AA_HOOK_HOST_TEST
static int maps(Map *out, int max)
{
    static procfs_mapinfo info[2048];
    int as = open("/proc/self/as", O_RDONLY);
    int total = 0, got = 0, i, n = 0;
    if (as < 0) return 0;
    if (devctl(as, DCMD_PROC_MAPINFO, NULL, 0, &total) != EOK || total <= 0) { close(as); return 0; }
    if (total > 2048) total = 2048;
    if (devctl(as, DCMD_PROC_MAPINFO, info, (size_t)total * sizeof(info[0]), &got) != EOK) { close(as); return 0; }
    close(as);
    if (got > total) got = total;
    for (i = 0; i < got && n < max; ++i) {
        if (info[i].vaddr >= 0xc0000000ULL) continue;
        if (!(info[i].flags & PROT_READ)) continue;
        out[n].start = info[i].vaddr;
        out[n].end = info[i].vaddr + info[i].size;
        out[n].x = (info[i].flags & PROT_EXEC) ? 1 : 0;
        out[n].w = (info[i].flags & PROT_WRITE) ? 1 : 0;
        ++n;
    }
    return n;
}
#endif

static uint32_t rd32(unsigned long a)
{
    uint32_t v;
    memcpy(&v, (const void *)a, 4);
    return v;
}

static int32_t rds32(unsigned long a)
{
    int32_t v;
    memcpy(&v, (const void *)a, 4);
    return v;
}

static int is_ident_byte(unsigned char c)
{
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_';
}

static int in_any_map(const Map *m, int n, unsigned long a, unsigned long len)
{
    int i;
    if (!a || a + len < a) return 0;
    for (i = 0; i < n; ++i)
        if (a >= m[i].start && a + len <= m[i].end) return 1;
    return 0;
}

static int in_rodata(const Map *m, int n, unsigned long a, unsigned long len)
{
    int i;
    if (!a || a + len < a) return 0;
    for (i = 0; i < n; ++i)
        if (!m[i].w && a >= m[i].start && a + len <= m[i].end) return 1;
    return 0;
}

static int in_exec(const Map *m, int n, unsigned long a)
{
    int i;
    for (i = 0; i < n; ++i)
        if (a >= m[i].start && a < m[i].end && m[i].x) return 1;
    return 0;
}

static int is_func(const Map *m, int n, unsigned long a)
{
    return a && in_exec(m, n, a) && in_any_map(m, n, a, 3) &&
           *(const unsigned char *)a == 0x55 && *(const unsigned char *)(a + 1) == 0x89 &&
           *(const unsigned char *)(a + 2) == 0xe5;
}

/* ---------------------------------------------------------------------------------------------------------------- */
/* minimal x86 length decoder: enough for non-PC-relative prologues at the entry of a C++ method.
 * Returns instruction length (> 0), or 0 for unsupported or PC-relative instructions (call/jmp/jcc) that
 * must not be copied verbatim into a trampoline at a different address. */

static int modrm_len(const unsigned char *p, int avail)
{
    unsigned char modrm;
    int len = 1;
    if (avail < 1) return 0;
    modrm = p[0];
    if ((modrm >> 6) != 3) {
        unsigned char rm = modrm & 7;
        if (rm == 4) { if (avail < len + 1) return 0; len++; }   /* SIB */
        if ((modrm >> 6) == 1) len += 1;
        else if ((modrm >> 6) == 2) len += 4;
        else if (rm == 5) len += 4;                              /* disp32 */
    }
    return len;
}

static int insn_len(const unsigned char *p, int avail)
{
    int i = 0, prefixes = 0, len, has_66 = 0;
    unsigned char op;
    while (i < avail && prefixes < 4) {
        unsigned char c = p[i];
        if (c == 0x67) return 0; /* 16-bit address-size changes ModR/M layout */
        if (c == 0x66) { has_66 = 1; i++; prefixes++; continue; }
        if (c == 0xf0 || c == 0xf2 || c == 0xf3 ||
            c == 0x2e || c == 0x36 || c == 0x3e || c == 0x26 || c == 0x64 || c == 0x65) { i++; prefixes++; continue; }
        break;
    }
    if (i >= avail) return 0;
    op = p[i++];
    if (op == 0x0f) {
        if (i >= avail) return 0;
        op = p[i++];
        if (op >= 0x80 && op <= 0x8f) return 0; /* jcc rel32: PC-relative, do not relocate verbatim */
        if (op == 0x31 || (op >= 0xc8 && op <= 0xcf)) return i; /* rdtsc, bswap r32 */
        if (op == 0x1f || (op >= 0x40 && op <= 0x4f) || (op >= 0x90 && op <= 0x9f) ||
            op == 0xa3 || op == 0xab || op == 0xaf || (op >= 0xb0 && op <= 0xb7) ||
            op == 0xbb || op == 0xbc || op == 0xbd || op == 0xbe || op == 0xbf) {
            len = modrm_len(p + i, avail - i);
            return len ? i + len : 0;
        }
        if (op == 0xba || op == 0xa4 || op == 0xac) {
            len = modrm_len(p + i, avail - i);
            return (len && i + len + 1 <= avail) ? i + len + 1 : 0;
        }
        return 0;
    }
    /* reject PC-relative control transfer instructions (cannot run unrelocated in trampoline) */
    if (op == 0xe8 || op == 0xe9 || op == 0xeb || (op >= 0x70 && op <= 0x7f) || (op >= 0xe0 && op <= 0xe3))
        return 0;
    /* no-modrm opcodes */
    if ((op >= 0x50 && op <= 0x5f) || op == 0x90 || op == 0x98 || op == 0x99 || op == 0xc3 || op == 0xc9 ||
        op == 0xcc || op == 0xf4) return i;
    if (op == 0x6a || op == 0xcd || (op >= 0xb0 && op <= 0xb7) ||
        (op >= 0x04 && op <= 0x3c && (op & 7) == 4)) { return (i + 1 <= avail) ? i + 1 : 0; }
    if (op == 0x68 || (op >= 0xb8 && op <= 0xbf) || (op >= 0x05 && op <= 0x3d && (op & 7) == 5)) {
        int imm = has_66 ? 2 : 4;
        return (i + imm <= avail) ? i + imm : 0;
    }
    if (op == 0xa0 || op == 0xa1 || op == 0xa2 || op == 0xa3) return (i + 4 <= avail) ? i + 4 : 0;
    /* modrm opcodes */
    if (i >= avail) return 0;
    {
        unsigned char modrm = p[i];
        int reg = (modrm >> 3) & 7;
        len = modrm_len(p + i, avail - i);
        if (!len) return 0;
        i += len;
        if (op == 0x6b || op == 0x80 || op == 0x82 || op == 0x83 || op == 0xc0 || op == 0xc1 || op == 0xc6) {
            return (i + 1 <= avail) ? i + 1 : 0;
        }
        if (op == 0xf6) {
            int imm = (reg <= 1) ? 1 : 0; /* TEST r/m8, imm8 only; NOT/NEG/MUL/DIV have no imm */
            return (i + imm <= avail) ? i + imm : 0;
        }
        if (op == 0x81 || op == 0x69 || op == 0xc7) {
            int imm = has_66 ? 2 : 4;
            return (i + imm <= avail) ? i + imm : 0;
        }
        if (op == 0xf7) {
            int imm = (reg <= 1) ? (has_66 ? 2 : 4) : 0; /* TEST r/m, imm only */
            return (i + imm <= avail) ? i + imm : 0;
        }
    }
    /* the rest of the modrm opcodes we expect have no immediate: mov, lea, test, xor, cmp, sub, add, and, or, xchg,
     * push/pop r/m, sbb, adc ... */
    if (op == 0x88 || op == 0x89 || op == 0x8a || op == 0x8b || op == 0x8d || op == 0x8f ||
        op == 0x01 || op == 0x02 || op == 0x03 || op == 0x09 || op == 0x0a || op == 0x0b ||
        op == 0x21 || op == 0x22 || op == 0x23 || op == 0x29 || op == 0x2a || op == 0x2b ||
        op == 0x31 || op == 0x32 || op == 0x33 || op == 0x39 || op == 0x3a || op == 0x3b ||
        op == 0x84 || op == 0x85 || op == 0x86 || op == 0x87 || op == 0xd0 || op == 0xd1 || op == 0xd2 ||
        op == 0xd3 || op == 0xfe || op == 0xff || op == 0x63) return i;
    return 0;
}

/* ---------------------------------------------------------------------------------------------------------------- */
/* RTTI, string & dynamic coding-id resolution (prefers main HmiMain3D image < 0x10000000 first) */

/* Collect all NUL-terminated rodata matches of s. If whole_ident is set, reject matches immediately preceded by an
 * identifier character so e.g. "17CHmiVariantServer" never matches the tail of "P17CHmiVariantServer". */
static int find_cstrs_in_rodata(const Map *m, int n, const char *s, int whole_ident,
                                unsigned long *out, int max_out)
{
    size_t L = strlen(s) + 1;
    int pass, i, count = 0;
    for (pass = 0; pass < 2 && count == 0; ++pass) {
        for (i = 0; i < n && count < max_out; ++i) {
            const unsigned char *b, *e, *p;
            int main_img;
            if (m[i].w || m[i].start >= 0xc0000000ULL) continue;
            main_img = (m[i].start < 0x10000000ULL);
            if ((pass == 0) != main_img) continue;
            b = (const unsigned char *)(unsigned long)m[i].start;
            e = (const unsigned char *)(unsigned long)m[i].end;
            p = b;
            while (p + L <= e && count < max_out) {
                const unsigned char *hit = (const unsigned char *)memchr(p, (unsigned char)s[0], (size_t)(e - L - p + 1));
                if (!hit) break;
                if (memcmp(hit, s, L) == 0) {
                    if (!whole_ident || hit == b || !is_ident_byte(hit[-1]))
                        out[count++] = (unsigned long)hit;
                }
                p = hit + 1;
            }
        }
    }
    return count;
}

/* primary vtable (offset-to-top == 0, valid function at vt + 8) of an Itanium RTTI class name */
static unsigned long find_primary_vtable(const Map *m, int n, const char *name)
{
    unsigned long strs[8];
    int ns = find_cstrs_in_rodata(m, n, name, 1, strs, 8);
    int si, pass, i, j;
    for (si = 0; si < ns; ++si) {
        uint32_t s = (uint32_t)strs[si];
        for (pass = 0; pass < 2; ++pass) {
            for (i = 0; i < n; ++i) {
                unsigned long a, e;
                int main_img;
                if (m[i].w || m[i].start >= 0xc0000000ULL) continue;
                main_img = (m[i].start < 0x10000000ULL);
                if ((pass == 0) != main_img) continue;
                a = (unsigned long)((m[i].start + 3ULL) & ~3ULL);
                e = (unsigned long)(m[i].end & ~3ULL);
                for (; a + 4 <= e; a += 4) {
                    unsigned long ti;
                    if (rd32(a) != s) continue;
                    if (a < (unsigned long)m[i].start + 4) continue;
                    ti = a - 4;
                    if (!in_rodata(m, n, ti, 8) || in_exec(m, n, rd32(ti))) continue;
                    for (j = 0; j < n; ++j) {
                        unsigned long va, ve;
                        if (m[j].w || m[j].start >= 0xc0000000ULL) continue;
                        if ((pass == 0) != (m[j].start < 0x10000000ULL)) continue;
                        va = (unsigned long)((m[j].start + 3ULL) & ~3ULL);
                        ve = (unsigned long)(m[j].end & ~3ULL);
                        for (; va + 4 <= ve; va += 4) {
                            unsigned long vt;
                            if (rd32(va) != (uint32_t)ti) continue;
                            vt = va + 4;
                            if (in_rodata(m, n, vt - 8, 0x14) && rds32(vt - 8) == 0 &&
                                is_func(m, n, rd32(vt + 8)))
                                return vt;
                        }
                    }
                }
            }
        }
    }
    return 0;
}

/* Resolve a raw coding feature id by its name in HmiMain3D's .data table: { uint32_t id; const char *name; uint32_t 0; }. */
static int resolve_coding_id_by_name(const Map *m, int n, const char *name, unsigned *id_out)
{
    unsigned long strs[8];
    int ns = find_cstrs_in_rodata(m, n, name, 1, strs, 8);
    int si, pass, i, hits = 0, conflict = 0;
    unsigned found_id = 0;
    for (si = 0; si < ns; ++si) {
        uint32_t s = (uint32_t)strs[si];
        for (pass = 0; pass < 2 && !hits; ++pass) {
            for (i = 0; i < n; ++i) {
                unsigned long a, e;
                int main_img;
                if (!m[i].w || m[i].start >= 0xc0000000ULL) continue;
                main_img = (m[i].start < 0x10000000ULL);
                if ((pass == 0) != main_img) continue;
                if (m[i].end - m[i].start < 12) continue;
                a = (unsigned long)((m[i].start + 4ULL + 3ULL) & ~3ULL);
                e = (unsigned long)((m[i].end - 4ULL) & ~3ULL);
                for (; a + 4 <= e; a += 4) {
                    if (rd32(a) == s) {
                        uint32_t fid = rd32(a - 4);
                        uint32_t zero = rd32(a + 4);
                        if (fid >= 1u && fid <= 0x4000u && zero == 0u) {
                            if (!hits) { found_id = fid; hits = 1; }
                            else if (found_id == fid) { hits++; }
                            else { conflict = 1; }
                        }
                    }
                }
            }
        }
    }
    if (!hits || conflict) return 0;
    *id_out = found_id;
    return 1;
}

static int resolve_coding_ids(const Map *m, int n, unsigned ids[N_CODING_IDS])
{
    unsigned k, j;
    for (k = 0; k < N_CODING_IDS; ++k) {
        if (!resolve_coding_id_by_name(m, n, kCodingNames[k], &ids[k])) {
            hlog("coding: failed to resolve feature id for %s", kCodingNames[k]);
            return 0;
        }
    }
    for (k = 0; k < N_CODING_IDS; ++k) {
        for (j = k + 1; j < N_CODING_IDS; ++j) {
            if (ids[k] == ids[j]) {
                hlog("coding: duplicate resolved id 0x%x for %s / %s", ids[k], kCodingNames[k], kCodingNames[j]);
                return 0;
            }
        }
    }
    hlog("coding: resolved ids %s=0x%x %s=0x%x %s=0x%x %s=0x%x",
         kCodingNames[0], ids[0], kCodingNames[1], ids[1], kCodingNames[2], ids[2], kCodingNames[3], ids[3]);
    return 1;
}

/* Primary method for CVACoding::isCodingFeature: CHmiVariantServer::getVariant (RTTI "17CHmiVariantServer" vt+8)
 * tail-jumps directly to CVACoding::isCodingFeature (`leave; jmp rel32` = c9 e9, or `pop ebp; jmp rel32` = 5d e9). */
static unsigned long find_is_coding_feature_rtti(const Map *m, int n)
{
    unsigned long vt = find_primary_vtable(m, n, "17CHmiVariantServer");
    unsigned long gv, off;
    const unsigned char *p;
    if (!vt) return 0;
    gv = rd32(vt + 8);
    if (!is_func(m, n, gv) || !in_any_map(m, n, gv, 0x40)) return 0;
    p = (const unsigned char *)gv;
    for (off = 6; off + 6 <= 0x40; ++off) {
        if ((p[off] == 0xc9 || p[off] == 0x5d) && p[off + 1] == 0xe9) {
            unsigned long target = gv + off + 6 + (long)rds32(gv + off + 2);
            if (is_func(m, n, target)) return target;
        }
    }
    return 0;
}

/* Fallback scanner for CVACoding::isCodingFeature: using the dynamically resolved raw feature ids, find
 * `push imm32; push <reg>; call rel32` sites and vote on the target function. */
static unsigned long find_is_coding_feature_scan(const Map *m, int n, const unsigned ids[N_CODING_IDS])
{
    struct { unsigned long target; int votes; unsigned int ids; } cand[64];
    int nc = 0, i, k, pass;
    for (pass = 0; pass < 2 && nc == 0; ++pass) {
        for (k = 0; k < (int)N_CODING_IDS; ++k) {
            uint32_t id = ids[k];
            for (i = 0; i < n; ++i) {
                const unsigned char *s, *e, *p;
                int main_img;
                if (!m[i].x || m[i].start >= 0xc0000000ULL) continue;
                main_img = (m[i].start < 0x10000000ULL);
                if ((pass == 0) != main_img) continue;
                s = (const unsigned char *)(unsigned long)m[i].start;
                e = (const unsigned char *)(unsigned long)m[i].end;
                p = s;
                while (p + 11 <= e) {
                    const unsigned char *hit = (const unsigned char *)memchr(p, 0x68, (size_t)(e - 11 - p + 1));
                    if (!hit) break;
                    if (rd32((unsigned long)(hit + 1)) == id &&
                        hit[5] >= 0x50 && hit[5] <= 0x57 && hit[6] == 0xe8) {
                        unsigned long target = (unsigned long)(hit + 11) + (long)rds32((unsigned long)(hit + 7));
                        if (is_func(m, n, target)) {
                            int j;
                            for (j = 0; j < nc; ++j) if (cand[j].target == target) break;
                            if (j == nc && nc < 64) {
                                cand[nc].target = target; cand[nc].votes = 0; cand[nc].ids = 0;
                                j = nc++;
                            }
                            if (j < nc) {
                                cand[j].votes++;
                                cand[j].ids |= (1u << k);
                            }
                        }
                    }
                    p = hit + 1;
                }
            }
        }
    }
    {
        int best = -1, bestScore = -1;
        for (i = 0; i < nc; ++i) {
            int idCount = 0, b;
            for (b = 0; b < (int)N_CODING_IDS; ++b) if (cand[i].ids & (1u << b)) idCount++;
            hlog("coding: candidate %08lx votes=%d ids=%d", cand[i].target, cand[i].votes, idCount);
            if (idCount >= 2 && cand[i].votes >= 2) {
                int score = idCount * 1000 + cand[i].votes;
                if (score > bestScore) { bestScore = score; best = i; }
            }
        }
        if (best < 0) return 0;
        return cand[best].target;
    }
}

/* ---------------------------------------------------------------------------------------------------------------- */
/* avenue 2: dynamic resolution of the two derived feature ids that gate A4A and Remoting in CHmiMainProcess::init */

/* Source A: CSpecialAppsHelper::allow (RTTI "18CSpecialAppsHelper" vt+8) checks raw A4A_REMOTE_APPS then tail-calls
 * getVariant(derived_id1) via `movl $id1, 0xc(%ebp)` (c7 45 0c <id1>) or `push $id1; push <reg>; call *8(<reg>)`. */
static unsigned find_derived_id_from_helper(const Map *m, int n)
{
    unsigned long vt = find_primary_vtable(m, n, "18CSpecialAppsHelper");
    unsigned long fn, off;
    const unsigned char *p;
    int saw_raw = 0;
    if (!vt) return 0;
    fn = rd32(vt + 8);
    if (!is_func(m, n, fn) || !in_any_map(m, n, fn, 0x70)) return 0;
    p = (const unsigned char *)fn;
    for (off = 3; off + 7 <= 0x68; ++off) {
        if (p[off] == 0x68 && p[off + 5] >= 0x50 && p[off + 5] <= 0x57 &&
            off + 9 <= 0x68 && p[off + 6] == 0xff &&
            (p[off + 7] == 0x50 || p[off + 7] == 0x52) && p[off + 8] == 0x08) {
            uint32_t v = rd32(fn + off + 1);
            if (v >= 0x100u && v <= 0x2000u) saw_raw = 1;
            else if (saw_raw && v >= 0x4000u && v <= 0x7fffu) return v;
        }
        if (p[off] == 0xc7 && p[off + 1] == 0x45 && p[off + 2] == 0x0c) {
            uint32_t v = rd32(fn + off + 3);
            if (v >= 0x4000u && v <= 0x7fffu) return v;
        }
    }
    return 0;
}

/* Source B: CHmiMainProcess::init queries the two derived feature ids right before creating m_pA4AProcUnit and
 * asserting "NULL != m_pA4AProcUnit" (`push $id; push <reg>; call *0x8(<reg>)`). */
static int find_derived_ids_from_init(const Map *m, int n, unsigned *id1_out, unsigned *id2_out)
{
    unsigned long strs[4];
    int ns = find_cstrs_in_rodata(m, n, "NULL != m_pA4AProcUnit", 0, strs, 4);
    int si, pass, i;
    unsigned single = 0;
    for (si = 0; si < ns; ++si) {
        uint32_t s = (uint32_t)strs[si];
        for (pass = 0; pass < 2; ++pass) {
            for (i = 0; i < n; ++i) {
                const unsigned char *b, *e, *p;
                int main_img;
                if (!m[i].x || m[i].start >= 0xc0000000ULL) continue;
                main_img = (m[i].start < 0x10000000ULL);
                if ((pass == 0) != main_img) continue;
                b = (const unsigned char *)(unsigned long)m[i].start;
                e = (const unsigned char *)(unsigned long)m[i].end;
                p = b;
                while (p + 5 <= e) {
                    const unsigned char *hit = (const unsigned char *)memchr(p, 0x68, (size_t)(e - 5 - p + 1));
                    if (!hit) break;
                    if (rd32((unsigned long)(hit + 1)) == s) {
                        const unsigned char *ws = (hit >= b + 0x100) ? (hit - 0x100) : b;
                        const unsigned char *q;
                        unsigned found[8];
                        int nf = 0;
                        for (q = ws; q + 9 <= hit; ++q) {
                            if (q[0] == 0x68 && q[5] >= 0x50 && q[5] <= 0x57 && q[6] == 0xff &&
                                (q[7] == 0x50 || q[7] == 0x51 || q[7] == 0x52 ||
                                 q[7] == 0x53 || q[7] == 0x56 || q[7] == 0x57) && q[8] == 0x08) {
                                uint32_t id = rd32((unsigned long)(q + 1));
                                if (id >= 0x4000u && id <= 0x7fffu) {
                                    int dup = 0, d;
                                    for (d = 0; d < nf; ++d) if (found[d] == id) dup = 1;
                                    if (!dup && nf < 8) found[nf++] = id;
                                }
                            }
                        }
                        if (nf >= 2) {
                            *id1_out = found[nf - 2];
                            *id2_out = found[nf - 1];
                            return 1;
                        }
                        if (nf == 1 && !single) single = found[0];
                    }
                    p = hit + 1;
                }
            }
        }
    }
    /* no place with two: NBT_C12341I (2012) has one derived feature (0x4f3f), it gates both proc units */
    *id1_out = *id2_out = single;
    return single != 0;
}

static int resolve_derived_ids(const Map *m, int n, unsigned *id1_out, unsigned *id2_out)
{
    unsigned h_id = find_derived_id_from_helper(m, n);
    unsigned i_id1 = 0, i_id2 = 0;
    int i_ok = find_derived_ids_from_init(m, n, &i_id1, &i_id2);
    if (!i_ok) {
        hlog("variant: failed to resolve derived ids from CHmiMainProcess::init (helper=0x%04x)", h_id);
        return 0;
    }
    if (h_id && h_id != i_id1 && h_id != i_id2) {
        hlog("variant: derived id mismatch (helper=0x%04x, init=0x%04x/0x%04x)", h_id, i_id1, i_id2);
        return 0;
    }
    *id1_out = i_id1;
    *id2_out = i_id2;
    hlog("variant: resolved derived ids 0x%04x, 0x%04x (helper=0x%04x)", i_id1, i_id2, h_id);
    return 1;
}

#ifndef NBT_AA_HOOK_HOST_TEST

/* ---------------------------------------------------------------------------------------------------------------- */
/* avenue 1: isCodingFeature override */

static int (*g_orig_isCodingFeature)(void *, unsigned);
static int hook_isCodingFeature(void *self, unsigned id);

static int id_overridden(unsigned id)
{
    unsigned i;
    for (i = 0; i < N_CODING_IDS; ++i) if (id == g_codingIds[i]) return 1;
    return 0;
}

/* exported? no, static; the patch jumps to this C function with the original cdecl call frame */
static int hook_isCodingFeature(void *self, unsigned id)
{
    if (id_overridden(id)) return 1;
    return g_orig_isCodingFeature(self, id);
}

static void put_abs_jump(unsigned char *at, unsigned long target)
{
    at[0] = 0x68;                                  /* push imm32 */
    at[1] = (unsigned char)(target);
    at[2] = (unsigned char)(target >> 8);
    at[3] = (unsigned char)(target >> 16);
    at[4] = (unsigned char)(target >> 24);
    at[5] = 0xc3;                                  /* ret */
}

static int make_exec_page(void **page, unsigned long *addr)
{
    void *p = mmap(0, 4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANON, -1, 0);
    if (p == MAP_FAILED) return 0;
    *page = p;
    *addr = (unsigned long)p;
    return 1;
}

/* QNX imagefs text pages cannot gain WRITE protection (mprotect EACCES; see the emulator's
 * work/bridge-v2/guest/native_patch.c). In that case replace the page with a process-private anonymous copy at the
 * same address (MAP_FIXED), as the emulator's guest patches do, then patch the copy. */
static int writable_page(unsigned long site, unsigned long *page_out)
{
    unsigned long page = site & ~0xfffUL;
    void *copy;
    void *replacement;
    if (mprotect((void *)page, 4096, PROT_READ | PROT_WRITE | PROT_EXEC) == 0) {
        *page_out = page;
        return 0;
    }
    copy = malloc(4096);
    if (!copy) return -1;
    memcpy(copy, (void *)page, 4096);
    replacement = mmap((void *)page, 4096, PROT_READ | PROT_WRITE | PROT_EXEC,
                       MAP_PRIVATE | MAP_ANON | MAP_FIXED, -1, 0);
    if (replacement != (void *)page) {
        if (replacement != MAP_FAILED) munmap(replacement, 4096);
        free(copy);
        return -1;
    }
    memcpy((void *)page, copy, 4096);
    free(copy);
    *page_out = page;
    return 1;
}

static int install_coding_override(void)
{
    static Map maps_[MAX_MAPS];
    int n = maps(maps_, MAX_MAPS);
    unsigned long site, tramp;
    void *trampPage = 0;
    unsigned char save[32];
    long len = 0;
    int i;
    unsigned long page, endPage;
    const char *how = "rtti";

    if (n <= 0) { hlog("coding: no maps"); return 0; }
    if (!resolve_coding_ids(maps_, n, g_codingIds)) return 0;
    site = find_is_coding_feature_rtti(maps_, n);
    if (!site) {
        how = "scan";
        site = find_is_coding_feature_scan(maps_, n, g_codingIds);
    }
    if (!site) { hlog("coding: CVACoding::isCodingFeature not found"); return 0; }
    hlog("coding: isCodingFeature at %08lx (%s)", site, how);
    if (!is_func(maps_, n, site)) { hlog("coding: %08lx is not a function prologue", site); return 0; }

    /* decode and copy whole prologue instructions until >= 6 bytes */
    while (len < 6) {
        int l = insn_len((const unsigned char *)site + len, 32 - (int)len);
        if (l <= 0) { hlog("coding: cannot decode prologue at +%ld", len); return 0; }
        len += l;
        if (len > 24) { hlog("coding: prologue too long"); return 0; }
    }
    memcpy(save, (const void *)site, (size_t)len);

    if (!make_exec_page(&trampPage, &tramp)) { hlog("coding: mmap trampoline failed errno=%d", errno); return 0; }
    memcpy(trampPage, save, (size_t)len);
    put_abs_jump((unsigned char *)trampPage + len, site + (unsigned long)len);
    (void)msync(trampPage, 4096, MS_SYNC | MS_INVALIDATE_ICACHE);
    g_orig_isCodingFeature = (int (*)(void *, unsigned))trampPage;

    page = site & ~0xfffUL;
    endPage = (site + (unsigned long)len + 0xfffUL) & ~0xfffUL;
    if (endPage != page + 0x1000) {
        hlog("coding: patch spans pages at %08lx", site);
        munmap(trampPage, 4096);
        g_orig_isCodingFeature = 0;
        return 0;
    }
    i = writable_page(site, &page);
    if (i < 0) {
        hlog("coding: cannot make text page %08lx writable errno=%d", page, errno);
        munmap(trampPage, 4096);
        g_orig_isCodingFeature = 0;
        return 0;
    }
    put_abs_jump((unsigned char *)site, (unsigned long)&hook_isCodingFeature);
    (void)msync((void *)page, 4096, MS_SYNC | MS_INVALIDATE_ICACHE);
    if (mprotect((void *)page, 4096, PROT_READ | PROT_EXEC) != 0)
        hlog("coding: mprotect restore at %08lx failed errno=%d", site, errno);
    hlog("coding: override installed (%ld bytes copied, hook=%08lx, private page %s)", len,
         (unsigned long)&hook_isCodingFeature, i ? "replaced" : "mprotect");
    return 1;
}

/* avenue 2: CHmiVariantServer::getVariant(id) (CHmiVariantServer vtable slot +8) evaluates derived coding
 * features; the two dynamically resolved ids g_derivedId1/g_derivedId2 gate the A4A and Remoting proc units in
 * CHmiMainProcess::init. Intercept that method and answer 1 for those two ids (the CAFD bits themselves are not
 * changed) so HmiMain3D creates its remote UI infrastructure even with REMOTE_HMI / A4A_REMOTE_APPS off. */
static int (*g_orig_variant_get)(void *, unsigned);

static int hook_variant_get(void *self, unsigned id)
{
    if (id == g_derivedId1 || id == g_derivedId2) {
        hlog("variant: derived feature %04x -> 1", id);
        return 1;
    }
    return g_orig_variant_get(self, id);
}

static int install_variant_override(void)
{
    static Map maps_[MAX_MAPS];
    int n = maps(maps_, MAX_MAPS), i;
    unsigned long vt, site, tramp, page, endPage;
    void *trampPage = 0;
    unsigned char save[32];
    long len = 0;
    if (n <= 0) return 0;
    if (!resolve_derived_ids(maps_, n, &g_derivedId1, &g_derivedId2)) return 0;
    vt = find_primary_vtable(maps_, n, "17CHmiVariantServer");
    if (!vt) { hlog("variant: CHmiVariantServer vtable not found"); return 0; }
    site = rd32(vt + 8);
    hlog("variant: CHmiVariantServer vt=%08lx getter=%08lx", vt, site);
    if (!is_func(maps_, n, site)) { hlog("variant: getter is not a function prologue"); return 0; }
    while (len < 6) {
        int l = insn_len((const unsigned char *)site + len, 32 - (int)len);
        if (l <= 0) { hlog("variant: cannot decode prologue"); return 0; }
        len += l;
        if (len > 24) { hlog("variant: prologue too long"); return 0; }
    }
    memcpy(save, (const void *)site, (size_t)len);
    if (!make_exec_page(&trampPage, &tramp)) { hlog("variant: mmap trampoline failed"); return 0; }
    memcpy(trampPage, save, (size_t)len);
    put_abs_jump((unsigned char *)trampPage + len, site + (unsigned long)len);
    (void)msync(trampPage, 4096, MS_SYNC | MS_INVALIDATE_ICACHE);
    g_orig_variant_get = (int (*)(void *, unsigned))trampPage;
    page = site & ~0xfffUL;
    endPage = (site + (unsigned long)len + 0xfffUL) & ~0xfffUL;
    if (endPage != page + 0x1000) {
        hlog("variant: patch spans pages");
        munmap(trampPage, 4096);
        g_orig_variant_get = 0;
        return 0;
    }
    i = writable_page(site, &page);
    if (i < 0) {
        hlog("variant: cannot make text page writable errno=%d", errno);
        munmap(trampPage, 4096);
        g_orig_variant_get = 0;
        return 0;
    }
    put_abs_jump((unsigned char *)site, (unsigned long)&hook_variant_get);
    (void)msync((void *)page, 4096, MS_SYNC | MS_INVALIDATE_ICACHE);
    if (mprotect((void *)page, 4096, PROT_READ | PROT_EXEC) != 0)
        hlog("variant: mprotect restore failed errno=%d", errno);
    hlog("variant: getter override installed, private page %s", i ? "replaced" : "mprotect");
    return 1;
}

/* ---------------------------------------------------------------------------------------------------------------- */
/* avenue 2: direct attach (no coding change) */

static int write_file(const char *path, const char *data)
{
    char tmp[200];
    int fd, n = length(data), ok;
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return 0;
    ok = write(fd, data, (unsigned)n) == n;
    close(fd);
    if (ok && rename(tmp, path) == 0) return 1;
    unlink(tmp);
    return 0;
}

static char read_selected_slot(void)
{
    char buf[32];
    int i, n = read_small(RT "slot", buf, sizeof(buf));
    for (i = 0; i < n; ++i) {
        if (buf[i] == 'b' || buf[i] == 'B') return 'b';
        if (buf[i] == 'a' || buf[i] == 'A') return 'a';
    }
    return g_slot;
}

static void make_slot_ram_state(void)
{
    char dir[160], info[64];
    int i;
    snprintf(dir, sizeof(dir), "%s", g_slotDir);
    i = length(dir);
    while (i > 0 && dir[i - 1] == '/') dir[--i] = 0;
    pathmgr_unlink(SLOT_LINK);
    if (pathmgr_symlink(dir, SLOT_LINK) != 0) hlog("direct: pathmgr_symlink failed errno=%d", errno);
    snprintf(info, sizeof(info), "running=%c\nselected=%c\n", g_slot, read_selected_slot());
    write_file(SLOT_INFO, info);
}

static void *worker(void *mode)
{
    char path[192], mark[] = "slot=a\n";
    void *lib;
    void (*attach)(const char *);
    int i;
    /* The guard's marker again: an early 2012 unit mounts /fs/ram3 3 s after HmiMain3D's start. Nothing of ours goes
     * under that name before: srm waits for it to appear in the path space. */
    mark[5] = g_slot;
    for (i = 0; !write_file(MARK, mark); ++i) {
        if (i == 300) {
            hlog("hook: no /fs/ram3 after 30 s");
            /* no crash: the guard's mark of this start would keep the slot off at the next one */
            snprintf(path, sizeof(path), "%sunproven", g_slotDir);
            unlink(path);
            return 0;
        }
        usleep(100000);
    }
    hlog("hook: worker started (pid %d), /fs/ram3 there after %d.%d s", (int)getpid(), i / 10, i % 10);
    if (!mode) return 0;
    make_slot_ram_state();
    /* Let ldqnx finish its pre-main constructor phase before calling dlopen() on another thread, avoiding
     * loader-lock deadlocks or running plugin constructors before libAppFramework/libCoreFramework init. */
    usleep(500000);
    hlog("direct: slot link and info written, polling for HmiMain3D plugin manager");
    snprintf(path, sizeof(path), "%slibNbtAndroidAutoMain.so", g_slotDir);
    lib = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!lib) {
        const char *e = dlerror();
        hlog("direct: dlopen %s failed: %s", path, e ? e : "?");
        return 0;
    }
    attach = (void (*)(const char *))dlsym(lib, "nbt_aa_direct_attach");
    if (!attach) {
        hlog("direct: nbt_aa_direct_attach not found in %s", path);
        return 0;
    }
    hlog("direct: calling nbt_aa_direct_attach(%s)", g_slotDir);
    attach(g_slotDir);
    return 0;
}

static int start_worker(void *mode)
{
    pthread_t th;
    pthread_attr_t at;
    struct sched_param sp;
    int rc;
    pthread_attr_init(&at);
    pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
    /* HmiMain3D's threads run at priority 10..12 and can keep the CPU busy for the first seconds (the emulator's
     * hmi_start.c notes the same); the worker must get CPU right after its wait. */
    memset(&sp, 0, sizeof(sp));
    sp.sched_priority = 11;
    (void)pthread_attr_setinheritsched(&at, PTHREAD_EXPLICIT_SCHED);
    (void)pthread_attr_setschedpolicy(&at, SCHED_RR);
    (void)pthread_attr_setschedparam(&at, &sp);
    rc = pthread_create(&th, &at, worker, mode);
    if (rc != 0) {
        hlog("direct: pthread_create (priority 11) failed rc=%d; trying default priority", rc);
        pthread_attr_destroy(&at);
        pthread_attr_init(&at);
        pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
        if (pthread_create(&th, &at, worker, mode) != 0) {
            hlog("direct: pthread_create failed errno=%d", errno);
            pthread_attr_destroy(&at);
            return 0;
        }
    }
    pthread_attr_destroy(&at);
    return 1;
}

/* ---------------------------------------------------------------------------------------------------------------- */

/* Called by libnbt_aa_guard.so after its disabled/stick/valid/slot and unproven checks. */
int nbt_aa_hook_start(char slot, const char *slot_dir)
{
    int mode, n;
    if (slot != 'a' && slot != 'b') return 0;
    if (!slot_dir || !*slot_dir) return 0;
    g_slot = slot;
    snprintf(g_slotDir, sizeof(g_slotDir), "%s", slot_dir);
    n = length(g_slotDir);
    if (n == 0 || n >= (int)sizeof(g_slotDir) - 1) return 0;
    if (g_slotDir[n - 1] != '/') {
        if (n + 1 >= (int)sizeof(g_slotDir)) return 0;
        g_slotDir[n] = '/';
        g_slotDir[n + 1] = 0;
    }
    mode = read_mode();
    hlog("hook: slot %c (SRM guard), mode %d (coding override %s, direct %s)",
         g_slot, mode, mode == 1 ? "on" : "off", mode == 2 ? "on" : "off");
    if (mode == 2) {
        if (!install_variant_override()) {
            hlog("variant: override failed; direct attach skipped");
            return 0;
        }
    } else {
        if (!install_coding_override()) {
            hlog("hook: coding override failed; HmiMain3D keeps its real coding");
            return 0;
        }
    }
    return start_worker(mode == 2 ? &g_slot : 0);
}
#endif /* !NBT_AA_HOOK_HOST_TEST */
