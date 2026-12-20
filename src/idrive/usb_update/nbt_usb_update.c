/* nbt_usb_update: verify and install an NBT-AACP update from a FAT32 USB stick into the inactive A/B slot.
 *
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * Usage:
 *   nbt_usb_update --check     scan /fs/usb{0,1,2}/aacp-update/manifest.json, write status, exit:
 *                              0 = valid update ready (different version from running slot)
 *                              1 = no update package found on USB
 *                              2 = package version is already running
 *                              3 = manifest invalid
 *   nbt_usb_update --install   verify every file's size + SHA-256 before touching disk, install into the
 *                              inactive slot (keeping all user settings), switch slot, sync, exit 0.
 *
 * Status lines are written atomically to /fs/ram3/nbt-usb-update.status (overridable via NBT_USB_STATUS_FILE)
 * so the iDrive plugin can show live progress on the Update from USB page.
 */
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define RT_DIR "/var/opt/hmi/data/rw/NbtAndroidAutoRT"
#define PLUGIN_DIR "/var/opt/hmi/data/rw/Plugins/NbtAndroidAuto"
#define SLOT_INFO_FILE "/fs/ram3/nbt-aa-slot-info"
#define DEFAULT_STATUS_FILE "/fs/ram3/nbt-usb-update.status"
#define MAX_FILES 96
#define MAX_MANIFEST_BYTES (128 * 1024)

/* ---- Compact RFC 6234 SHA-256 -------------------------------------------------------------------- */

typedef struct {
    uint32_t state[8];
    uint64_t bitlen;
    uint8_t data[64];
    size_t datalen;
} Sha256Ctx;

static const uint32_t kSha256K[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
};

static uint32_t rotr32(uint32_t x, unsigned n) { return (x >> n) | (x << (32u - n)); }

static void sha256_transform(Sha256Ctx* ctx, const uint8_t block[64]) {
    uint32_t w[64], a, b, c, d, e, f, g, h, t1, t2;
    int i;
    for (i = 0; i < 16; ++i) {
        w[i] = ((uint32_t)block[i * 4] << 24) | ((uint32_t)block[i * 4 + 1] << 16) |
               ((uint32_t)block[i * 4 + 2] << 8) | (uint32_t)block[i * 4 + 3];
    }
    for (i = 16; i < 64; ++i) {
        uint32_t s0 = rotr32(w[i - 15], 7) ^ rotr32(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = rotr32(w[i - 2], 17) ^ rotr32(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    a = ctx->state[0]; b = ctx->state[1]; c = ctx->state[2]; d = ctx->state[3];
    e = ctx->state[4]; f = ctx->state[5]; g = ctx->state[6]; h = ctx->state[7];
    for (i = 0; i < 64; ++i) {
        uint32_t S1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        t1 = h + S1 + ch + kSha256K[i] + w[i];
        uint32_t S0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        t2 = S0 + maj;
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    ctx->state[0] += a; ctx->state[1] += b; ctx->state[2] += c; ctx->state[3] += d;
    ctx->state[4] += e; ctx->state[5] += f; ctx->state[6] += g; ctx->state[7] += h;
}

static void sha256_init(Sha256Ctx* ctx) {
    ctx->datalen = 0;
    ctx->bitlen = 0;
    ctx->state[0] = 0x6a09e667u; ctx->state[1] = 0xbb67ae85u;
    ctx->state[2] = 0x3c6ef372u; ctx->state[3] = 0xa54ff53au;
    ctx->state[4] = 0x510e527fu; ctx->state[5] = 0x9b05688cu;
    ctx->state[6] = 0x1f83d9abu; ctx->state[7] = 0x5be0cd19u;
}

static void sha256_update(Sha256Ctx* ctx, const uint8_t* data, size_t len) {
    size_t i;
    for (i = 0; i < len; ++i) {
        ctx->data[ctx->datalen++] = data[i];
        if (ctx->datalen == 64) {
            sha256_transform(ctx, ctx->data);
            ctx->bitlen += 512;
            ctx->datalen = 0;
        }
    }
}

static void sha256_final_hex(Sha256Ctx* ctx, char out_hex[65]) {
    static const char kHex[] = "0123456789abcdef";
    size_t i = ctx->datalen;
    ctx->bitlen += (uint64_t)ctx->datalen * 8u;
    ctx->data[i++] = 0x80u;
    if (i > 56) {
        while (i < 64) ctx->data[i++] = 0;
        sha256_transform(ctx, ctx->data);
        i = 0;
    }
    while (i < 56) ctx->data[i++] = 0;
    for (i = 0; i < 8; ++i) ctx->data[63 - i] = (uint8_t)((ctx->bitlen >> (i * 8)) & 0xFFu);
    sha256_transform(ctx, ctx->data);
    for (i = 0; i < 8; ++i) {
        uint32_t v = ctx->state[i];
        out_hex[i * 8 + 0] = kHex[(v >> 28) & 0xFu];
        out_hex[i * 8 + 1] = kHex[(v >> 24) & 0xFu];
        out_hex[i * 8 + 2] = kHex[(v >> 20) & 0xFu];
        out_hex[i * 8 + 3] = kHex[(v >> 16) & 0xFu];
        out_hex[i * 8 + 4] = kHex[(v >> 12) & 0xFu];
        out_hex[i * 8 + 5] = kHex[(v >> 8)  & 0xFu];
        out_hex[i * 8 + 6] = kHex[(v >> 4)  & 0xFu];
        out_hex[i * 8 + 7] = kHex[v & 0xFu];
    }
    out_hex[64] = '\0';
}

/* ---- Status & path helpers ----------------------------------------------------------------------- */

static const char* status_path(void) {
    const char* env = getenv("NBT_USB_STATUS_FILE");
    return (env && env[0]) ? env : DEFAULT_STATUS_FILE;
}

static void write_status(const char* line1, const char* line2) {
    const char* p = status_path();
    char tmp[256];
    snprintf(tmp, sizeof(tmp), "%s.tmp", p);
    FILE* f = fopen(tmp, "w");
    if (!f) return;
    fprintf(f, "%s\n%s\n", line1 ? line1 : "", line2 ? line2 : "");
    fclose(f);
    chmod(tmp, 0644);
    rename(tmp, p);
}

static int mkdir_p(const char* path) {
    char tmp[320];
    char* p;
    size_t len = strlen(path);
    if (len == 0 || len >= sizeof(tmp)) return -1;
    memcpy(tmp, path, len + 1);
    for (p = tmp + 1; *p; ++p) {
        if (*p == '/') {
            *p = '\0';
            (void)mkdir(tmp, 0755);
            *p = '/';
        }
    }
    if (mkdir(tmp, 0755) != 0 && errno != EEXIST) return -1;
    return 0;
}

static int mkdir_parent(const char* file_path) {
    char dir[320];
    const char* slash = strrchr(file_path, '/');
    if (!slash || slash == file_path) return 0;
    size_t n = (size_t)(slash - file_path);
    if (n >= sizeof(dir)) return -1;
    memcpy(dir, file_path, n);
    dir[n] = '\0';
    return mkdir_p(dir);
}

/* ---- Minimal manifest.json parser ---------------------------------------------------------------- */

typedef struct {
    char source[160];
    char target[220];
    char mode[12];
    unsigned long size;
    char sha256[65];
} FileEntry;

typedef struct {
    char version[96];
    char layout[32];
    int count;
    FileEntry files[MAX_FILES];
} Manifest;

static const char* skip_ws(const char* p) {
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') ++p;
    return p;
}

static const char* parse_json_str(const char* p, char* out, size_t out_sz) {
    p = skip_ws(p);
    if (*p != '"') return NULL;
    ++p;
    size_t i = 0;
    while (*p && *p != '"') {
        if (*p == '\\' && p[1]) ++p;
        if (i + 1 < out_sz) out[i++] = *p;
        ++p;
    }
    if (*p != '"') return NULL;
    out[i] = '\0';
    return p + 1;
}

static int extract_str_in_range(const char* start, const char* end, const char* key, char* out, size_t out_sz) {
    char pat[64];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char* p = start;
    size_t pat_len = strlen(pat);
    while (p < end) {
        const char* hit = strstr(p, pat);
        if (!hit || hit >= end) return 0;
        const char* q = skip_ws(hit + pat_len);
        if (*q == ':') {
            return parse_json_str(q + 1, out, out_sz) != NULL;
        }
        p = hit + pat_len;
    }
    return 0;
}

static int extract_ulong_in_range(const char* start, const char* end, const char* key, unsigned long* out) {
    char pat[64];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char* p = start;
    size_t pat_len = strlen(pat);
    while (p < end) {
        const char* hit = strstr(p, pat);
        if (!hit || hit >= end) return 0;
        const char* q = skip_ws(hit + pat_len);
        if (*q == ':') {
            q = skip_ws(q + 1);
            if (!isdigit((unsigned char)*q)) return 0;
            *out = strtoul(q, NULL, 10);
            return 1;
        }
        p = hit + pat_len;
    }
    return 0;
}

static const char* find_obj_end(const char* p) {
    int in_str = 0;
    int depth = 0;
    for (; *p; ++p) {
        if (in_str) {
            if (*p == '\\' && p[1]) { ++p; continue; }
            if (*p == '"') in_str = 0;
        } else {
            if (*p == '"') in_str = 1;
            else if (*p == '{') ++depth;
            else if (*p == '}') { if (--depth == 0) return p; }
        }
    }
    return NULL;
}

static int load_manifest(const char* path, Manifest* m) {
    memset(m, 0, sizeof(*m));
    FILE* f = fopen(path, "rb");
    if (!f) return -1;
    char* buf = (char*)malloc(MAX_MANIFEST_BYTES + 1);
    if (!buf) { fclose(f); return -1; }
    size_t n = fread(buf, 1, MAX_MANIFEST_BYTES, f);
    fclose(f);
    buf[n] = '\0';

    const char* files_pos = strstr(buf, "\"files\"");
    if (!files_pos) { free(buf); return -2; }

    if (!extract_str_in_range(buf, files_pos, "version", m->version, sizeof(m->version)) ||
        !extract_str_in_range(buf, files_pos, "layout", m->layout, sizeof(m->layout))) {
        /* Try whole buffer in case keys are after files */
        if (!m->version[0]) extract_str_in_range(buf, buf + n, "version", m->version, sizeof(m->version));
        if (!m->layout[0])  extract_str_in_range(buf, buf + n, "layout", m->layout, sizeof(m->layout));
    }
    if (!m->version[0] || strcmp(m->layout, "slots") != 0) {
        free(buf);
        return -3;
    }

    const char* p = strchr(files_pos, '[');
    if (!p) { free(buf); return -4; }
    ++p;
    while (*p && m->count < MAX_FILES) {
        p = skip_ws(p);
        if (*p == ']') break;
        if (*p == ',') { ++p; continue; }
        if (*p != '{') break;
        const char* obj_start = p;
        const char* obj_end = find_obj_end(obj_start);
        if (!obj_end) { free(buf); return -5; }
        FileEntry* e = &m->files[m->count];
        memset(e, 0, sizeof(*e));
        if (!extract_str_in_range(obj_start, obj_end, "source", e->source, sizeof(e->source)) ||
            !extract_str_in_range(obj_start, obj_end, "target", e->target, sizeof(e->target)) ||
            !extract_str_in_range(obj_start, obj_end, "mode",   e->mode,   sizeof(e->mode))   ||
            !extract_str_in_range(obj_start, obj_end, "sha256", e->sha256, sizeof(e->sha256)) ||
            !extract_ulong_in_range(obj_start, obj_end, "size", &e->size)) {
            free(buf);
            return -6;
        }
        /* Lowercase expected sha256 */
        {
            int k;
            for (k = 0; e->sha256[k]; ++k) e->sha256[k] = (char)tolower((unsigned char)e->sha256[k]);
        }
        if (strlen(e->sha256) != 64) { free(buf); return -7; }
        ++m->count;
        p = obj_end + 1;
    }

    free(buf);
    return (m->count > 0) ? 0 : -8;
}

/* ---- Slot & USB discovery ------------------------------------------------------------------------ */

static const char* rt_dir(void) {
    const char* e = getenv("NBT_USB_RT_DIR");
    return (e && e[0]) ? e : RT_DIR;
}

static const char* plugin_dir(void) {
    const char* e = getenv("NBT_USB_PLUGIN_DIR");
    return (e && e[0]) ? e : PLUGIN_DIR;
}

static char read_running_slot(void) {
    const char* info_path = getenv("NBT_USB_SLOT_INFO");
    if (!info_path || !info_path[0]) info_path = SLOT_INFO_FILE;
    FILE* f = fopen(info_path, "r");
    if (f) {
        char line[128];
        while (fgets(line, sizeof(line), f)) {
            if (strncmp(line, "running=", 8) == 0 && (line[8] == 'a' || line[8] == 'b')) {
                char s = line[8];
                fclose(f);
                return s;
            }
        }
        fclose(f);
    }
    char sp[256];
    snprintf(sp, sizeof(sp), "%s/slot", rt_dir());
    f = fopen(sp, "r");
    if (f) {
        int c = fgetc(f);
        fclose(f);
        if (c == 'a' || c == 'b') return (char)c;
    }
    return 'a';
}

static void read_slot_version(char slot, char* out, size_t out_sz) {
    out[0] = '\0';
    char vp[256];
    snprintf(vp, sizeof(vp), "%s/slot-%c/version", rt_dir(), slot);
    FILE* f = fopen(vp, "r");
    if (!f) return;
    if (fgets(out, (int)out_sz, f)) {
        size_t n = strlen(out);
        while (n && (out[n - 1] == '\n' || out[n - 1] == '\r' || out[n - 1] == ' ')) out[--n] = '\0';
    }
    fclose(f);
}

static int find_usb_update_dir(char* out_dir, size_t out_sz) {
    const char* override_dir = getenv("NBT_USB_UPDATE_DIR");
    if (override_dir && override_dir[0]) {
        char mf[320];
        snprintf(mf, sizeof(mf), "%s/manifest.json", override_dir);
        if (access(mf, R_OK) == 0) {
            snprintf(out_dir, out_sz, "%s", override_dir);
            return 1;
        }
        return 0;
    }
    static const char* const kDirs[] = {
        "/fs/usb0/aacp-update",
        "/fs/usb1/aacp-update",
        "/fs/usb2/aacp-update",
    };
    {
        unsigned i;
        for (i = 0; i < sizeof(kDirs) / sizeof(kDirs[0]); ++i) {
            char mf[320];
            snprintf(mf, sizeof(mf), "%s/manifest.json", kDirs[i]);
            if (access(mf, R_OK) == 0) {
                snprintf(out_dir, out_sz, "%s", kDirs[i]);
                return 1;
            }
        }
    }
    return 0;
}

static int is_safe_entry(const FileEntry* e) {
    if (!e->source[0] || e->source[0] == '/' || strstr(e->source, "..") != NULL) return 0;
    if (strstr(e->target, "..") != NULL) return 0;
    if (strncmp(e->target, "{slot}/", 7) == 0) return 1;
    if (strncmp(e->target, RT_DIR "/", strlen(RT_DIR) + 1) == 0) return 1;
    if (strncmp(e->target, PLUGIN_DIR "/", strlen(PLUGIN_DIR) + 1) == 0) return 1;
    return 0;
}

static void resolve_target(const char* raw_target, const char* slot_path, char* out, size_t out_sz) {
    if (strncmp(raw_target, "{slot}/", 7) == 0) {
        snprintf(out, out_sz, "%s/%s", slot_path, raw_target + 7);
    } else if (strncmp(raw_target, RT_DIR "/", strlen(RT_DIR) + 1) == 0) {
        snprintf(out, out_sz, "%s/%s", rt_dir(), raw_target + strlen(RT_DIR) + 1);
    } else if (strncmp(raw_target, PLUGIN_DIR "/", strlen(PLUGIN_DIR) + 1) == 0) {
        snprintf(out, out_sz, "%s/%s", plugin_dir(), raw_target + strlen(PLUGIN_DIR) + 1);
    } else {
        out[0] = '\0';
    }
}

static int verify_file(const char* full_path, unsigned long expected_size, const char* expected_sha256) {
    FILE* f = fopen(full_path, "rb");
    if (!f) return -1;
    Sha256Ctx ctx;
    sha256_init(&ctx);
    uint8_t buf[16384];
    unsigned long total = 0;
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) {
        sha256_update(&ctx, buf, n);
        total += (unsigned long)n;
    }
    int err = ferror(f);
    fclose(f);
    if (err || total != expected_size) return -2;
    char actual[65];
    sha256_final_hex(&ctx, actual);
    return (strcmp(actual, expected_sha256) == 0) ? 0 : -3;
}

static int copy_atomic(const char* src, const char* dst, const char* mode_str) {
    if (mkdir_parent(dst) != 0) return -1;
    char tmp[360];
    snprintf(tmp, sizeof(tmp), "%s.usb.tmp", dst);
    FILE* in = fopen(src, "rb");
    if (!in) return -2;
    FILE* out = fopen(tmp, "wb");
    if (!out) { fclose(in); return -3; }
    uint8_t buf[16384];
    size_t n;
    int ok = 1;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
        if (fwrite(buf, 1, n, out) != n) { ok = 0; break; }
    }
    if (ferror(in)) ok = 0;
    fclose(in);
    if (fclose(out) != 0) ok = 0;
    if (!ok) { unlink(tmp); return -4; }
    mode_t mode = (mode_t)strtoul(mode_str, NULL, 8);
    if (mode == 0) mode = 0644;
    chmod(tmp, mode);
    if (rename(tmp, dst) != 0) { unlink(tmp); return -5; }
    return 0;
}

int main(int argc, char** argv) {
    int do_install = 0;
    int force = 0;
    int i;
    for (i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--install") == 0) do_install = 1;
        else if (strcmp(argv[i], "--force") == 0) force = 1;
    }

    char usb_dir[256];
    if (!find_usb_update_dir(usb_dir, sizeof(usb_dir))) {
        write_status("Insert FAT32 USB with aacp-update/", "No update package found");
        printf("usb-update: no aacp-update/manifest.json found\n");
        return 1;
    }

    char mf_path[320];
    snprintf(mf_path, sizeof(mf_path), "%s/manifest.json", usb_dir);
    Manifest m;
    int rc = load_manifest(mf_path, &m);
    if (rc != 0) {
        char msg[128];
        snprintf(msg, sizeof(msg), "Invalid manifest.json (err %d)", rc);
        write_status("USB update error", msg);
        printf("usb-update: %s\n", msg);
        return 3;
    }

    char running = read_running_slot();
    char cur_ver[96];
    read_slot_version(running, cur_ver, sizeof(cur_ver));

    if (!force && cur_ver[0] && strcmp(cur_ver, m.version) == 0) {
        char l1[128];
        snprintf(l1, sizeof(l1), "USB: %s", m.version);
        write_status(l1, "Already installed on this slot");
        printf("usb-update: already running %s\n", m.version);
        return 2;
    }

    char hdr[128], sub[128];
    snprintf(hdr, sizeof(hdr), "USB: %s", m.version);
    if (!do_install) {
        snprintf(sub, sizeof(sub), "Ready (%d files) -> slot %c", m.count, (running == 'a') ? 'B' : 'A');
        write_status(hdr, sub);
        printf("usb-update: %s (%s)\n", hdr, sub);
        return 0;
    }

    /* Phase 1: verify all files before touching NBT storage */
    for (i = 0; i < m.count; ++i) {
        const FileEntry* e = &m.files[i];
        int pct = ((i + 1) * 100) / m.count;
        snprintf(sub, sizeof(sub), "Verifying %d/%d (%d%%)...", i + 1, m.count, pct);
        write_status(hdr, sub);

        if (!is_safe_entry(e)) {
            snprintf(sub, sizeof(sub), "Blocked unsafe path: %.60s", e->source);
            write_status("USB update aborted", sub);
            printf("usb-update: %s\n", sub);
            return 4;
        }
        char src[360];
        snprintf(src, sizeof(src), "%s/%s", usb_dir, e->source);
        int vrc = verify_file(src, e->size, e->sha256);
        if (vrc != 0) {
            snprintf(sub, sizeof(sub), "SHA-256 failed: %.60s", e->source);
            write_status("USB update aborted", sub);
            printf("usb-update: verify failed (%d) for %s\n", vrc, src);
            return 5;
        }
    }

    /* Phase 2: install into the inactive slot */
    char target_slot = (running == 'a') ? 'b' : 'a';
    char slot_path[256];
    snprintf(slot_path, sizeof(slot_path), "%s/slot-%c", rt_dir(), target_slot);
    if (mkdir_p(slot_path) != 0 || mkdir_p(plugin_dir()) != 0) {
        write_status("USB update failed", "Cannot create target slot directory");
        return 6;
    }

    /* Mark unproven before writing so a power loss mid-copy never boots a half-written slot */
    char mark[320];
    snprintf(mark, sizeof(mark), "%s/proven", slot_path);   unlink(mark);
    snprintf(mark, sizeof(mark), "%s/failed", slot_path);   unlink(mark);
    snprintf(mark, sizeof(mark), "%s/unproven", slot_path);
    int fd = open(mark, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) close(fd);

    for (i = 0; i < m.count; ++i) {
        const FileEntry* e = &m.files[i];
        int pct = ((i + 1) * 100) / m.count;
        snprintf(sub, sizeof(sub), "Installing %d/%d (%d%%)...", i + 1, m.count, pct);
        write_status(hdr, sub);

        char src[360], dst[360];
        snprintf(src, sizeof(src), "%s/%s", usb_dir, e->source);
        resolve_target(e->target, slot_path, dst, sizeof(dst));
        if (!dst[0] || copy_atomic(src, dst, e->mode) != 0) {
            snprintf(sub, sizeof(sub), "Copy failed: %.60s", e->source);
            write_status("USB update failed", sub);
            printf("usb-update: copy failed for %s -> %s\n", src, dst);
            return 7;
        }
    }

    /* Write version file, clear unproven so loader runs its 2-minute check on next boot, switch slot */
    snprintf(mark, sizeof(mark), "%s/version", slot_path);
    FILE* vf = fopen(mark, "w");
    if (vf) { fprintf(vf, "%s\n", m.version); fclose(vf); }

    snprintf(mark, sizeof(mark), "%s/unproven", slot_path);
    unlink(mark);

    snprintf(mark, sizeof(mark), "%s/slot", rt_dir());
    FILE* sf = fopen(mark, "w");
    if (!sf) {
        write_status("USB update failed", "Cannot update active slot file");
        return 8;
    }
    fprintf(sf, "%c\n", target_slot);
    fclose(sf);

    sync();
    snprintf(sub, sizeof(sub), "Installed to slot %c. Rebooting...", (target_slot == 'a') ? 'A' : 'B');
    write_status(hdr, sub);
    printf("usb-update: installed %s into slot-%c\n", m.version, target_slot);
    return 0;
}
