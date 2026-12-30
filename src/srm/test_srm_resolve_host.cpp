// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu
// Host verification harness for the dynamic RTTI/table/code resolvers in src/srm/aa_hook.c and
// src/idrive/srm_direct.hpp. Maps one or more 32-bit x86 HmiMain3D ELF binaries at their real virtual addresses
// and runs the exact resolver functions compiled from both files.
//
// Build & run in Linux/WSL (x86_64 PIE so 0x08048000..0x0a000000 is free):
//   g++ -O2 -Wall -Wextra -fPIE -pie src/srm/test_srm_resolve_host.cpp -o /tmp/test_srm_resolve
//   /tmp/test_srm_resolve /path/to/HmiMain3D [...]

#include <elf.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

/* 1. Include exact resolver code from src/srm/aa_hook.c */
#define NBT_AA_HOOK_HOST_TEST 1
extern "C" {
#include "aa_hook.c"
}

/* 2. Minimal OeMap / oe* helpers matching src/idrive/aa_entry_plugin.cpp for srm_direct.hpp */
struct OeMap { unsigned long long start, end; int x, w; };

static int oeInMaps(const OeMap *m, int n, unsigned long a, int needX)
{
    int i;
    for (i = 0; i < n; ++i)
        if (a >= m[i].start && a < m[i].end) return needX ? m[i].x : 1;
    return 0;
}

static unsigned long oeFindStr(const OeMap *m, int n, const char *s)
{
    size_t L = strlen(s) + 1;
    int pass, i;
    for (pass = 0; pass < 2; ++pass) {
        for (i = 0; i < n; ++i) {
            const unsigned char *b, *e, *p;
            if (m[i].w || m[i].start >= 0xc0000000ULL) continue;
            if ((pass == 0) != (m[i].start < 0x10000000ULL)) continue;
            b = (const unsigned char *)(unsigned long)m[i].start;
            e = (const unsigned char *)(unsigned long)m[i].end;
            p = b;
            while (p + L <= e) {
                const unsigned char *hit = (const unsigned char *)memchr(p, (unsigned char)s[0], (size_t)(e - L - p + 1));
                if (!hit) break;
                if (memcmp(hit, s, L) == 0) return (unsigned long)hit;
                p = hit + 1;
            }
        }
    }
    return 0;
}

static unsigned long oeFindPushSite(const OeMap *m, int n, unsigned long s)
{
    uint32_t want = (uint32_t)s;
    int pass, i;
    for (pass = 0; pass < 2; ++pass) {
        for (i = 0; i < n; ++i) {
            const unsigned char *b, *e, *p;
            if (!m[i].x || m[i].start >= 0xc0000000ULL) continue;
            if ((pass == 0) != (m[i].start < 0x10000000ULL)) continue;
            b = (const unsigned char *)(unsigned long)m[i].start;
            e = (const unsigned char *)(unsigned long)m[i].end;
            p = b;
            while (p + 5 <= e) {
                const unsigned char *hit = (const unsigned char *)memchr(p, 0x68, (size_t)(e - 5 - p + 1));
                if (!hit) break;
                if (rd32((unsigned long)(hit + 1)) == want) return (unsigned long)hit;
                p = hit + 1;
            }
        }
    }
    return 0;
}

static unsigned long oeVtableByRtti(const OeMap *m, int n, unsigned long nameAddr)
{
    uint32_t want = (uint32_t)nameAddr;
    int pass, i, j;
    for (pass = 0; pass < 2; ++pass) {
        for (i = 0; i < n; ++i) {
            unsigned long a, e;
            if (m[i].w || m[i].start >= 0xc0000000ULL) continue;
            if ((pass == 0) != (m[i].start < 0x10000000ULL)) continue;
            a = (unsigned long)((m[i].start + 3ULL) & ~3ULL);
            e = (unsigned long)(m[i].end & ~3ULL);
            for (; a + 4 <= e; a += 4) {
                unsigned long ti;
                if (rd32(a) != want || a < (unsigned long)m[i].start + 4) continue;
                ti = a - 4;
                for (j = 0; j < n; ++j) {
                    unsigned long va, ve;
                    if (m[j].w || m[j].start >= 0xc0000000ULL) continue;
                    if ((pass == 0) != (m[j].start < 0x10000000ULL)) continue;
                    va = (unsigned long)((m[j].start + 3ULL) & ~3ULL);
                    ve = (unsigned long)(m[j].end & ~3ULL);
                    for (; va + 4 <= ve; va += 4) {
                        if (rd32(va) == (uint32_t)ti && va >= (unsigned long)m[j].start + 4 && rds32(va - 4) == 0)
                            return va + 4;
                    }
                }
            }
        }
    }
    return 0;
}

#define NBT_AA_SRM_DIRECT_HOST_TEST 1
#include "../idrive/srm_direct.hpp"

struct MappedSeg {
    void *base;
    size_t len;
};

static int check_prologue(unsigned long fn)
{
    long len = 0;
    while (len < 6) {
        int l = insn_len((const unsigned char *)fn + len, 32 - (int)len);
        if (l <= 0) return 0;
        len += l;
        if (len > 24) return 0;
    }
    return (int)len;
}

static int test_binary(const char *path)
{
    int fd = open(path, O_RDONLY);
    struct stat st;
    unsigned char *buf = 0;
    Elf32_Ehdr eh;
    MappedSeg segs[16];
    Map hmaps[16];
    OeMap omaps[16];
    int nseg = 0, i, fails = 0;

    if (fd < 0 || fstat(fd, &st) != 0) {
        fprintf(stderr, "FAIL: cannot open %s: %s\n", path, strerror(errno));
        if (fd >= 0) close(fd);
        return 1;
    }
    buf = (unsigned char *)malloc((size_t)st.st_size);
    if (!buf || read(fd, buf, (size_t)st.st_size) != st.st_size) {
        fprintf(stderr, "FAIL: cannot read %s\n", path);
        free(buf);
        close(fd);
        return 1;
    }
    close(fd);

    memcpy(&eh, buf, sizeof(eh));
    if (memcmp(eh.e_ident, ELFMAG, SELFMAG) != 0 || eh.e_ident[EI_CLASS] != ELFCLASS32) {
        fprintf(stderr, "FAIL: %s is not a 32-bit ELF\n", path);
        free(buf);
        return 1;
    }

    for (i = 0; i < eh.e_phnum && nseg < 16; ++i) {
        Elf32_Phdr ph;
        unsigned long pstart, pend;
        void *p;
        memcpy(&ph, buf + eh.e_phoff + i * eh.e_phentsize, sizeof(ph));
        if (ph.p_type != PT_LOAD || ph.p_memsz == 0) continue;
        pstart = ph.p_vaddr & ~0xfffUL;
        pend = (ph.p_vaddr + ph.p_memsz + 0xfffUL) & ~0xfffUL;
        p = mmap((void *)pstart, pend - pstart, PROT_READ | PROT_WRITE,
                 MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);
        if (p != (void *)pstart) {
            fprintf(stderr, "FAIL: mmap %08lx..%08lx failed: %s\n", pstart, pend, strerror(errno));
            fails = 1;
            break;
        }
        if (ph.p_filesz > 0)
            memcpy((void *)(unsigned long)ph.p_vaddr, buf + ph.p_offset, ph.p_filesz);
        segs[nseg].base = p;
        segs[nseg].len = pend - pstart;
        hmaps[nseg].start = ph.p_vaddr;
        hmaps[nseg].end = ph.p_vaddr + ph.p_memsz;
        hmaps[nseg].x = (ph.p_flags & PF_X) ? 1 : 0;
        hmaps[nseg].w = (ph.p_flags & PF_W) ? 1 : 0;
        omaps[nseg].start = hmaps[nseg].start;
        omaps[nseg].end = hmaps[nseg].end;
        omaps[nseg].x = hmaps[nseg].x;
        omaps[nseg].w = hmaps[nseg].w;
        nseg++;
    }
    free(buf);

    if (!fails) {
        unsigned cids[N_CODING_IDS] = { 0 };
        unsigned long icf_rtti = 0, icf_scan = 0, vt_vs = 0, gv = 0;
        unsigned d1 = 0, d2 = 0, h_id = 0;
        unsigned long vtCapp = 0, vtMpa = 0, vtDisp = 0, vtRem = 0, vtAppMgr = 0;
        SrmLayout lay;
        int plen1 = 0, plen2 = 0;

        printf("\n=== %s ===\n", path);

        /* Mode 1 (coding) */
        if (!resolve_coding_ids(hmaps, nseg, cids)) {
            fprintf(stderr, "FAIL: resolve_coding_ids\n");
            fails++;
        } else {
            printf("  Mode 1 raw IDs: REMOTE_HMI=0x%x A4A=0x%x A4A_REMOTE_APPS=0x%x TERMINAL_UI=0x%x\n",
                   cids[0], cids[1], cids[2], cids[3]);
        }
        icf_rtti = find_is_coding_feature_rtti(hmaps, nseg);
        icf_scan = find_is_coding_feature_scan(hmaps, nseg, cids);
        plen1 = icf_rtti ? check_prologue(icf_rtti) : 0;
        printf("  Mode 1 isCodingFeature: rtti=0x%08lx scan=0x%08lx prologue_len=%d\n", icf_rtti, icf_scan, plen1);
        if (!icf_rtti || !icf_scan || icf_rtti != icf_scan || plen1 < 6) {
            fprintf(stderr, "FAIL: isCodingFeature mismatch or invalid prologue\n");
            fails++;
        }

        /* Mode 2 (direct) hook side */
        vt_vs = find_primary_vtable(hmaps, nseg, "17CHmiVariantServer");
        gv = vt_vs ? rd32(vt_vs + 8) : 0;
        plen2 = gv ? check_prologue(gv) : 0;
        h_id = find_derived_id_from_helper(hmaps, nseg);
        if (!resolve_derived_ids(hmaps, nseg, &d1, &d2) || !vt_vs || !gv || plen2 < 6 ||
            (!h_id && d1 != d2)) {   /* no helper: only where there is one id (NBT_C12341I) */
            fprintf(stderr, "FAIL: Mode 2 variant/derived resolution failed\n");
            fails++;
        } else {
            printf("  Mode 2 CHmiVariantServer: vt=0x%08lx getVariant=0x%08lx prologue_len=%d\n", vt_vs, gv, plen2);
            printf("  Mode 2 derived IDs: id1=0x%04x id2=0x%04x (helper=0x%04x)\n", d1, d2, h_id);
        }

        /* Mode 2 (direct) plugin side: srm_direct.hpp (note: N3bmw10DispatcherE lives in libCoreFramework.so,
         * not in the standalone HmiMain3D image, so it is resolved from loaded shared libraries at runtime). */
        vtCapp = srmVtableByRtti(omaps, nseg, "11CAppManager");
        vtMpa = srmVtableByRtti(omaps, nseg, "16ManagedPluginApp");
        vtDisp = srmVtableByRtti(omaps, nseg, "15CHmiAppProcUnit");
        vtRem = srmVtableByRtti(omaps, nseg, "17CRemotingProcUnit");
        vtAppMgr = srmVtableByRtti(omaps, nseg, "22CHmiApplicationManager");
        printf("  Direct RTTI vtables: CAppManager=0x%08lx ManagedPluginApp=0x%08lx AppProcUnit=0x%08lx Remoting=0x%08lx AppMgr=0x%08lx\n",
               vtCapp, vtMpa, vtDisp, vtRem, vtAppMgr);
        if (!vtCapp || !vtMpa || !vtDisp || !vtRem || !vtAppMgr) {
            fprintf(stderr, "FAIL: missing RTTI vtable\n");
            fails++;
        }

        memset(&lay, 0, sizeof(lay));
        srmResolveLayout(omaps, nseg, vtCapp, vtMpa, &lay);
        printf("  Direct layout: dyn=0x%03x createConnector=0x%08lx helperVt=0x%08lx\n",
               lay.dynBits, lay.createConnectorFn, lay.vtHelper);
        printf("    ManagedPluginApp offsets: state=0x%x config=0x%x params=0x%x app=0x%x autoStart=0x%x prov=0x%x name=0x%x\n",
               lay.mpaOffState, lay.mpaOffConfig, lay.mpaOffParams, lay.mpaOffApp,
               lay.mpaOffAutoStart, lay.mpaOffProv, lay.mpaOffName);
        printf("    CAppManager offsets:      disp=0x%x prov=0x%x\n",
               lay.cappOffDisp, lay.cappOffProv);
        if (lay.dynBits != 0x7ffu || !lay.createConnectorFn || !lay.vtHelper) {
            fprintf(stderr, "FAIL: expected all 11 dynamic layout bits (0x7ff), got 0x%x\n", lay.dynBits);
            fails++;
        }
    }

    for (i = 0; i < nseg; ++i) munmap(segs[i].base, segs[i].len);
    return fails;
}

int main(int argc, char **argv)
{
    int i, total_fails = 0;
    if (argc < 2) {
        fprintf(stderr, "usage: %s <HmiMain3D> [...]\n", argv[0]);
        return 2;
    }
    for (i = 1; i < argc; ++i)
        total_fails += test_binary(argv[i]);
    printf("\nSummary: %s (%d failures across %d binaries)\n",
           total_fails == 0 ? "ALL PASSED" : "FAILED", total_fails, argc - 1);
    return total_fails ? 1 : 0;
}
