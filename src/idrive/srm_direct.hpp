// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu
/* SRM hook direct attach (avenue 2): start the plugin in HmiMain3D without the plugin manager's coding-gated start.
 *
 * Included at the end of aa_entry_plugin.cpp (after pluginAppInfo). libnbt_aa_hook.so dlopens the slot's
 * libNbtAndroidAutoMain.so and calls nbt_aa_direct_attach(slotDir). The hook has already made the loader's RAM
 * link/info, so slotFind() and the slot programs work as with the loader.
 *
 * The hook (mode 2) answers the two dynamically resolved derived coding features in CHmiVariantServer::getVariant,
 * so HmiMain3D itself creates its A4A/Remoting proc units and parses Plugins/NbtAndroidAuto into a real
 * ManagedPluginApp (config/parameters bundles, Etch connector settings, listener). HmiMain3D does not start that
 * app while the raw REMOTE_HMI / A4A_REMOTE_APPS coding bits are off, so this code finds the live CAppManager and
 * its ManagedPluginApp by Itanium RTTI, dynamically resolves ManagedPluginApp::createConnector and the relevant
 * struct field offsets from HmiMain3D's own code (falling back to known defaults), creates the pluginAppConnector,
 * replaces the config bundle's "pluginAppConnector" pointer Variant, calls create(dispatcher, name, config,
 * parameters) and calls the returned PluginApp's activate() (the two steps HmiMain3D's ManagedPluginApp state
 * machine would do).
 *
 * Any failed precondition is logged and leaves HmiMain3D alone.
 */
#ifndef NBT_AA_SRM_DIRECT_HPP
#define NBT_AA_SRM_DIRECT_HPP

#include <stdarg.h>
#include <stdint.h>

#ifndef NBT_AA_SRM_DIRECT_HOST_TEST
extern "C" void *srm_bundle_index(void *bundle, const void *key)
    asm("_ZN3bmw6BundleixERKNS_11BasicStringIcEE");
extern "C" void srm_basicstring_ctor(void *self, const char *text)
    asm("_ZN3bmw11BasicStringIcEC1EPKc");
extern "C" void srm_basicstring_dtor(void *self)
    asm("_ZN3bmw11BasicStringIcED1Ev");

static void srmLog(const char *fmt, ...)
{
    char b[240];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof(b), fmt, ap);
    va_end(ap);
    plog(b, 0);
}
#endif

static uint32_t srmRd32(unsigned long a)
{
    uint32_t v;
    memcpy(&v, (const void *)a, 4);
    return v;
}

static int32_t srmRds32(unsigned long a)
{
    int32_t v;
    memcpy(&v, (const void *)a, 4);
    return v;
}

static int srmIsIdentByte(unsigned char c)
{
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_';
}

/* Find whole-identifier NUL-terminated RTTI string in read-only maps (main image < 0x10000000 first) and return
 * its primary vtable. Rejects matches preceded by [A-Za-z0-9_] so e.g. "16ManagedPluginApp" never matches
 * "P16ManagedPluginApp". */
static unsigned long srmVtableByRtti(const OeMap *m, int n, const char *name)
{
    size_t L = strlen(name) + 1;
    int pass, i;
    for (pass = 0; pass < 2; ++pass) {
        for (i = 0; i < n; ++i) {
            const unsigned char *b, *e, *p;
            int mainImg;
            if (m[i].w || m[i].start >= 0xc0000000ULL) continue;
            mainImg = (m[i].start < 0x10000000ULL);
            if ((pass == 0) != mainImg) continue;
            b = (const unsigned char *)(unsigned long)m[i].start;
            e = (const unsigned char *)(unsigned long)m[i].end;
            p = b;
            while (p + L <= e) {
                const unsigned char *hit = (const unsigned char *)memchr(p, (unsigned char)name[0], (size_t)(e - L - p + 1));
                if (!hit) break;
                if (memcmp(hit, name, L) == 0 && (hit == b || !srmIsIdentByte(hit[-1]))) {
                    unsigned long vt = oeVtableByRtti(m, n, (unsigned long)hit);
                    if (vt) return vt;
                }
                p = hit + 1;
            }
        }
    }
    return 0;
}

/* Dynamically resolved HmiMain3D ManagedPluginApp & CAppManager layout (with verified fallback defaults). */
struct SrmLayout {
    int resolved;
    unsigned long createConnectorFn;
    unsigned long vtHelper;
    unsigned mpaOffState;
    unsigned mpaOffConfig;
    unsigned mpaOffParams;
    unsigned mpaOffApp;
    unsigned mpaOffAutoStart;
    unsigned mpaOffProv;
    unsigned mpaOffName;
    unsigned cappOffDisp;
    unsigned cappOffProv;
    unsigned dynBits;
};

static void srmLayoutDefaults(SrmLayout *lay)
{
    memset(lay, 0, sizeof(*lay));
    lay->mpaOffState = 0x04;
    lay->mpaOffConfig = 0x2c;
    lay->mpaOffParams = 0x44;
    lay->mpaOffApp = 0x64;
    lay->mpaOffAutoStart = 0x6c;
    lay->mpaOffProv = 0x80;
    lay->mpaOffName = 0x8c;
    lay->cappOffDisp = 0x24;
    lay->cappOffProv = 0x28;
}

static int srmLooksLikeCreateConnector(const OeMap *m, int n, unsigned long fn, unsigned *provOffOut)
{
    const unsigned char *p;
    unsigned i;
    int hasArg = 0, hasCall20 = 0;
    unsigned provOff = 0;
    if (!fn || !oeInMaps(m, n, fn, 1) || !oeInMaps(m, n, fn + 0x48, 1)) return 0;
    p = (const unsigned char *)fn;
    if (p[0] != 0x55 || p[1] != 0x89 || p[2] != 0xe5) return 0;
    for (i = 3; i + 3 <= 0x48; ++i) {
        if (p[i] == 0x8b && (p[i + 1] == 0x55 || p[i + 1] == 0x45 || p[i + 1] == 0x5d) && p[i + 2] == 0x08)
            hasArg = 1;
        if (i + 6 <= 0x48 && p[i] == 0x8b && (p[i + 1] == 0x8a || p[i + 1] == 0x88 || p[i + 1] == 0x8b)) {
            uint32_t off = srmRd32(fn + i + 2);
            if (off >= 0x20 && off <= 0xc0) provOff = off;
        }
        if (p[i] == 0xff && (p[i + 1] == 0x50 || p[i + 1] == 0x52) && p[i + 2] == 0x20)
            hasCall20 = 1;
    }
    if (hasArg && hasCall20) {
        if (provOff && provOffOut) *provOffOut = provOff;
        return 1;
    }
    return 0;
}

/* Resolve ManagedPluginApp::createConnector and ManagedPluginApp/CAppManager field offsets dynamically from
 * HmiMain3D's own RTTI, vtables and code. Keeps verified defaults for any item that does not match. */
static void srmResolveLayout(const OeMap *maps, int n, unsigned long vtCapp, unsigned long vtMpa, SrmLayout *lay)
{
    unsigned long s, site;
    if (lay->resolved) return;
    srmLayoutDefaults(lay);

    /* bit 0: CSpecialAppsHelper vtable (provider class) */
    lay->vtHelper = srmVtableByRtti(maps, n, "18CSpecialAppsHelper");
    if (lay->vtHelper) lay->dynBits |= (1u << 0);

    /* bit 1 (+ optional bit 7 mpaOffProv): ManagedPluginApp::createConnector(void *mpa) right after vtMpa[2] */
    if (vtMpa && oeInMaps(maps, n, vtMpa + 8, 0)) {
        unsigned long fn0 = srmRd32(vtMpa + 8);
        if (fn0 && oeInMaps(maps, n, fn0, 1)) {
            unsigned off;
            for (off = 0x10; off <= 0xc0; ++off) {
                unsigned provOff = 0;
                if (srmLooksLikeCreateConnector(maps, n, fn0 + off, &provOff)) {
                    lay->createConnectorFn = fn0 + off;
                    lay->dynBits |= (1u << 1);
                    if (provOff) { lay->mpaOffProv = provOff; lay->dynBits |= (1u << 7); }
                    break;
                }
            }
        }
    }

    /* Fallback for createConnectorFn + cross-check for mpaOffConfig via "pluginAppConnector" */
    s = oeFindStr(maps, n, "pluginAppConnector");
    if (s) {
        int pass, i;
        uint32_t want = (uint32_t)s;
        for (pass = 0; pass < 2 && !lay->createConnectorFn; ++pass) {
            for (i = 0; i < n && !lay->createConnectorFn; ++i) {
                const unsigned char *b, *e, *p;
                if (!maps[i].x || maps[i].start >= 0xc0000000ULL) continue;
                if ((pass == 0) != (maps[i].start < 0x10000000ULL)) continue;
                b = (const unsigned char *)(unsigned long)maps[i].start;
                e = (const unsigned char *)(unsigned long)maps[i].end;
                p = b;
                while (p + 5 <= e) {
                    const unsigned char *hit = (const unsigned char *)memchr(p, 0x68, (size_t)(e - 5 - p + 1));
                    if (!hit) break;
                    if (srmRd32((unsigned long)(hit + 1)) == want) {
                        const unsigned char *ws = (hit >= b + 0x40) ? (hit - 0x40) : b;
                        const unsigned char *q;
                        for (q = ws; q + 9 <= hit; ++q) {
                            if (q[0] == 0x53 && q[1] == 0xe8 && q[6] == 0x89 && q[7] == 0x43) {
                                unsigned long tgt = (unsigned long)(q + 6) + (long)srmRds32((unsigned long)(q + 2));
                                unsigned provOff = 0;
                                if (srmLooksLikeCreateConnector(maps, n, tgt, &provOff)) {
                                    lay->createConnectorFn = tgt;
                                    lay->dynBits |= (1u << 1);
                                    if (provOff && !(lay->dynBits & (1u << 7))) {
                                        lay->mpaOffProv = provOff;
                                        lay->dynBits |= (1u << 7);
                                    }
                                    break;
                                }
                            }
                        }
                        if (!(lay->dynBits & (1u << 4)) && hit + 0x28 <= e) {
                            for (q = hit + 5; q + 4 <= hit + 0x28; ++q) {
                                if (q[0] == 0x8d && q[1] == 0x43 && q[2] >= 0x10 && q[2] <= 0x80 &&
                                    q[3] == 0x50 && q[4] == 0xe8) {
                                    lay->mpaOffConfig = q[2];
                                    lay->dynBits |= (1u << 4);
                                    break;
                                }
                            }
                        }
                    }
                    p = hit + 1;
                }
            }
        }
    }

    /* bits 2, 3, 4, 5: mpaOffApp, mpaOffName, mpaOffConfig, mpaOffParams from ManagedPluginApp create() call site
     * right before "Error: Unable to create instance of: ":
     *   lea offParams(%ebx),%edx; push %edx; lea offConfig(%ebx),%edx; push %edx;
     *   pushl offName(%ebx); push %esi; call *0xc(%eax); mov %eax, offApp(%ebx) */
    s = oeFindStr(maps, n, "Error: Unable to create instance of: ");
    site = s ? oeFindPushSite(maps, n, s) : 0;
    if (site && oeInMaps(maps, n, site - 0xc0, 1)) {
        const unsigned char *ws = (const unsigned char *)(site - 0xc0);
        const unsigned char *we = (const unsigned char *)site;
        const unsigned char *q;
        for (q = ws; q + 6 <= we; ++q) {
            if (q[0] == 0xff && q[1] == 0x50 && q[2] == 0x0c && q[3] == 0x89 && q[4] == 0x43 &&
                q[5] >= 0x20 && q[5] <= 0xb0) {
                lay->mpaOffApp = q[5];
                lay->dynBits |= (1u << 2);
                /* inspect arguments pushed immediately before `push %esi; call *0xc(%eax)` */
                if (q >= ws + 15 && q[-1] == 0x56) {
                    const unsigned char *r = q - 1;
                    if (r >= ws + 6 && r[-6] == 0xff && r[-5] == 0xb3) {
                        uint32_t nm = srmRd32((unsigned long)(r - 4));
                        if (nm >= 0x20 && nm <= 0xc0) { lay->mpaOffName = nm; lay->dynBits |= (1u << 3); }
                        r -= 6;
                    } else if (r >= ws + 3 && r[-3] == 0xff && r[-2] == 0x73) {
                        if (r[-1] >= 0x20 && r[-1] <= 0x7c) { lay->mpaOffName = r[-1]; lay->dynBits |= (1u << 3); }
                        r -= 3;
                    }
                    if (r >= ws + 4 && r[-4] == 0x8d && r[-3] == 0x53 && r[-1] == 0x52 &&
                        r[-2] >= 0x10 && r[-2] <= 0x80) {
                        lay->mpaOffConfig = r[-2];
                        lay->dynBits |= (1u << 4);
                        r -= 4;
                    }
                    if (r >= ws + 4 && r[-4] == 0x8d && r[-3] == 0x53 && r[-1] == 0x52 &&
                        r[-2] >= 0x10 && r[-2] <= 0x80) {
                        lay->mpaOffParams = r[-2];
                        lay->dynBits |= (1u << 5);
                    }
                }
                break;
            }
        }
    }

    /* bits 6, 7: mpaOffAutoStart (+ mpaOffProv) from caller of parseAutoStart ("autoStart") */
    s = oeFindStr(maps, n, "autoStart");
    site = s ? oeFindPushSite(maps, n, s) : 0;
    if (site && oeInMaps(maps, n, site - 0x40, 1)) {
        unsigned long fn = 0, p;
        for (p = site; p + 0x40 > site && p > 3; --p) {
            const unsigned char *c = (const unsigned char *)p;
            if (c[0] == 0x55 && c[1] == 0x89 && c[2] == 0xe5) { fn = p; break; }
        }
        if (fn) {
            unsigned long lo = (fn > 0x2000) ? (fn - 0x2000) : fn;
            unsigned long hi = fn + 0x4000;
            unsigned long a;
            for (a = lo; a + 12 < hi; ++a) {
                const unsigned char *c;
                if (!oeInMaps(maps, n, a, 1) || !oeInMaps(maps, n, a + 12, 1)) { a += 0x100; continue; }
                c = (const unsigned char *)a;
                if (c[0] == 0xe8 && (a + 5 + (long)srmRds32(a + 1)) == fn) {
                    if (c[5] == 0x88 && (c[6] == 0x43 || c[6] == 0x46 || c[6] == 0x47) &&
                        c[7] >= 0x20 && c[7] <= 0xb0) {
                        lay->mpaOffAutoStart = c[7];
                        lay->dynBits |= (1u << 6);
                        if (c[8] == 0x8b && (c[9] == 0x83 || c[9] == 0x86 || c[9] == 0x87)) {
                            uint32_t po = srmRd32(a + 10);
                            if (po >= 0x20 && po <= 0xc0 && !(lay->dynBits & (1u << 7))) {
                                lay->mpaOffProv = po;
                                lay->dynBits |= (1u << 7);
                            }
                        }
                        break;
                    }
                }
            }
        }
    }

    /* bit 8: cappOffDisp from CAppManager::dtor (vtCapp[0]): `push off(%ebx); call ...; mov off(%ebx), %eax` */
    if (vtCapp && oeInMaps(maps, n, vtCapp, 0)) {
        unsigned long dtor = srmRd32(vtCapp);
        if (dtor && oeInMaps(maps, n, dtor, 1) && oeInMaps(maps, n, dtor + 0x40, 1)) {
            const unsigned char *p = (const unsigned char *)dtor;
            unsigned off;
            for (off = 3; off + 11 <= 0x40; ++off) {
                if (p[off] == 0xff && p[off + 1] == 0x73 && p[off + 3] == 0xe8 &&
                    p[off + 8] == 0x8b && p[off + 9] == 0x43 && p[off + 2] == p[off + 10] &&
                    p[off + 2] >= 0x04 && p[off + 2] <= 0x80) {
                    lay->cappOffDisp = p[off + 2];
                    lay->dynBits |= (1u << 8);
                    break;
                }
            }
        }
    }

    /* bit 9 (+ fallback for mpaOffName): cappOffProv from CAppManager::loadPlugin ("Loading of plugin failed: ") */
    s = oeFindStr(maps, n, "Loading of plugin failed: ");
    site = s ? oeFindPushSite(maps, n, s) : 0;
    if (site && oeInMaps(maps, n, site - 0x80, 1)) {
        const unsigned char *ws = (const unsigned char *)(site - 0x80);
        const unsigned char *we = (const unsigned char *)site;
        const unsigned char *q;
        for (q = ws; q + 16 <= we; ++q) {
            if (q[0] == 0xff && q[1] == 0x75 && q[2] == 0x10 &&
                q[3] == 0xff && q[4] == 0x75 && q[5] == 0x0c &&
                q[6] == 0x0f && q[7] == 0xb6 && q[8] == 0x46 &&
                q[10] == 0x50 && q[11] == 0xff && q[12] == 0x76 &&
                q[14] == 0x53 && q[15] == 0xe8 &&
                q[13] >= 0x04 && q[13] <= 0x80) {
                lay->cappOffProv = q[13];
                lay->dynBits |= (1u << 9);
            }
            if (!(lay->dynBits & (1u << 3)) && q[0] == 0x8d && q[1] == 0x83) {
                uint32_t nm = srmRd32((unsigned long)(q + 2));
                if (nm >= 0x20 && nm <= 0xc0) {
                    lay->mpaOffName = nm;
                    lay->dynBits |= (1u << 3);
                }
            }
        }
    }

    /* bit 10: mpaOffState from ManagedPluginApp state check (`cmpl $0, offApp(%ebx)` ... `cmpl $3, offState(%ebx)`) */
    if (lay->createConnectorFn && oeInMaps(maps, n, lay->createConnectorFn + 0x480, 1)) {
        const unsigned char *base = (const unsigned char *)lay->createConnectorFn;
        unsigned off;
        for (off = 0x40; off + 0x90 <= 0x480; ++off) {
            if (base[off] == 0x83 && base[off + 1] == 0x7b &&
                base[off + 2] == (unsigned char)lay->mpaOffApp && base[off + 3] == 0x00) {
                unsigned k;
                for (k = off + 4; k + 4 <= off + 0x90; ++k) {
                    if (base[k] == 0x83 && base[k + 1] == 0x7b &&
                        base[k + 2] >= 0x04 && base[k + 2] <= 0x40 && base[k + 3] == 0x03) {
                        lay->mpaOffState = base[k + 2];
                        lay->dynBits |= (1u << 10);
                        break;
                    }
                }
                if (lay->dynBits & (1u << 10)) break;
            }
        }
    }

    lay->resolved = 1;
#ifndef NBT_AA_SRM_DIRECT_HOST_TEST
    srmLog("srm direct: layout dyn=0x%x connFn=%08lx mpa(st=%x cfg=%x prm=%x app=%x auto=%x prov=%x nm=%x) capp(disp=%x prov=%x)",
           lay->dynBits, lay->createConnectorFn, lay->mpaOffState, lay->mpaOffConfig, lay->mpaOffParams,
           lay->mpaOffApp, lay->mpaOffAutoStart, lay->mpaOffProv, lay->mpaOffName,
           lay->cappOffDisp, lay->cappOffProv);
#endif
}

#ifndef NBT_AA_SRM_DIRECT_HOST_TEST

/* NUL-terminated printable string at addr inside a readable map, or 0 */
static char *srmStrAt(const OeMap *m, int n, unsigned long a, int max)
{
    int i;
    if (!a) return 0;
    for (i = 0; i < max; ++i) {
        unsigned char c;
        if (!oeInMaps(m, n, a + (unsigned long)i, 0)) return 0;
        c = *(const unsigned char *)(a + (unsigned long)i);
        if (!c) return i ? (char *)a : 0;
        if (c < 0x20 || c > 0x7e) return 0;
    }
    return 0;
}

/* live objects whose first word is the class vtable (writable maps, whole 0x100-byte object area in one map) */
static int srmObjects(const OeMap *m, int n, unsigned long vt, unsigned long *out, int max)
{
    int i, count = 0;
    unsigned long stackvar = (unsigned long)&out;   /* skip our thread stack (holds the vtable values) */
    if (!vt) return 0;
    for (i = 0; i < n && count < max; ++i) {
        unsigned long a, end;
        if (!m[i].w) continue;
        if (stackvar >= m[i].start && stackvar < m[i].end) continue;
        if (m[i].start >= 0xc0000000ULL) continue;
        if (m[i].end - m[i].start < 0x100) continue;
        a = (unsigned long)((m[i].start + 3) & ~3ULL);
        end = (unsigned long)m[i].end - 0x100;
        for (; a + 4 <= end && count < max; a += 4)
            if (*(const unsigned int *)a == (unsigned int)vt) out[count++] = a;
    }
    return count;
}

/* Variant box holding a pointer: same layout as HmiMain3D's pointer Variant (type code 0x3e, payload at +4). */
struct SrmBox { void **vt; void *ptr; };
static void srmBoxD1(void *) {}
static void srmBoxDelete(void *self) { free(self); }
static int srmBoxType(void *) { return 0x3e; }
static void *srmBoxClone(void *self) { SrmBox *b = (SrmBox *)malloc(8); if (b) { *(void **)b = *(void **)self; b->ptr = ((SrmBox *)self)->ptr; } return b; }
static void *const srmBoxVtable[4] = {
    (void *)&srmBoxD1, (void *)&srmBoxDelete, (void *)&srmBoxType, (void *)&srmBoxClone
};

static unsigned long srmCappCount(const OeMap *maps, int n, unsigned long capp)
{
    if (!capp || !oeInMaps(maps, n, capp + 8, 0)) return 0xffffffffUL;
    return *(const unsigned int *)(capp + 8);
}

/* The manifest parser asks the provider (CAppManager+cappOffProv, CSpecialAppsHelper) whether the plugin is allowed
 * (provider vtable +8); that method queries coding A4A_REMOTE_APPS / derived id. For our own manifest scan we
 * temporarily point the provider object's vptr at a copy of its vtable whose +8 slot returns 1, then restore it.
 * No coding query is changed and the provider object's fields are untouched. */
static unsigned long g_srmProv, g_srmProvVt, g_srmFakeVt[16];

static int srmAllowStub(void *self, void *mpa)
{
    (void)self; (void)mpa;
    return 1;
}

static unsigned long srmFindProvInCapp(const OeMap *maps, int n, unsigned long capp, const SrmLayout *lay)
{
    unsigned long prov = 0;
    if (capp && oeInMaps(maps, n, capp + lay->cappOffProv, 0)) {
        unsigned long p = *(const unsigned int *)(capp + lay->cappOffProv);
        if (p && oeInMaps(maps, n, p, 0)) {
            if (!lay->vtHelper || *(const unsigned int *)p == (unsigned int)lay->vtHelper)
                prov = p;
        }
    }
    if (!prov && capp && lay->vtHelper) {
        unsigned off;
        for (off = 4; off <= 0x60; off += 4) {
            unsigned long p;
            if (!oeInMaps(maps, n, capp + off, 0)) break;
            p = *(const unsigned int *)(capp + off);
            if (p && oeInMaps(maps, n, p, 0) && *(const unsigned int *)p == (unsigned int)lay->vtHelper) {
                prov = p;
                break;
            }
        }
    }
    return prov;
}

static int srmProvSwapOn(const OeMap *maps, int n, unsigned long capp, const SrmLayout *lay)
{
    unsigned long prov, vt;
    int i;
    prov = srmFindProvInCapp(maps, n, capp, lay);
    if (!prov || !oeInMaps(maps, n, prov, 0) || !oeInMaps(maps, n, prov + 0x20, 0)) return 0;
    vt = *(const unsigned int *)prov;
    if (!vt || !oeInMaps(maps, n, vt, 0)) return 0;
    for (i = 0; i < 16; ++i) {
        if (!oeInMaps(maps, n, vt + (unsigned long)i * 4, 0)) return 0;
        g_srmFakeVt[i] = *(const unsigned int *)(vt + (unsigned long)i * 4);
    }
    g_srmFakeVt[2] = (unsigned long)&srmAllowStub;
    g_srmProv = prov;
    g_srmProvVt = vt;
    *(volatile unsigned int *)prov = (unsigned int)(unsigned long)g_srmFakeVt;
    return 1;
}

static void srmProvSwapOff(void)
{
    if (g_srmProv && g_srmProvVt)
        *(volatile unsigned int *)g_srmProv = (unsigned int)g_srmProvVt;
    g_srmProv = 0;
    g_srmProvVt = 0;
}

/* HmiMain3D's connector setup asks getHmiProcUnit(pthread_self()) for the calling thread's CHmiProcUnit and fails
 * on a thread without one. The hook worker is such a thread. Temporarily put its pthread_self() into the
 * CHmiAppProcUnit's CHmiProcUnit base subobject (+4) while the connector is built, then restore it. The object is
 * found by RTTI ("15CHmiAppProcUnit"): typeinfo name -> typeinfo -> its vtables -> the live subobject whose first
 * word is one of those vtables and whose +4 is a small thread id. */
static unsigned long g_srmPuObj, g_srmPuTid;

static int srmProcUnitBind(const OeMap *maps, int n)
{
    unsigned long name = 0, ti = 0, vts[8], self = (unsigned long)pthread_self();
    int nvt = 0, i, k, pass;
    static const char kPuName[] = "15CHmiAppProcUnit";
    size_t L = sizeof(kPuName);
    for (pass = 0; pass < 2 && !name; ++pass) {
        for (i = 0; i < n && !name; ++i) {
            const unsigned char *b, *e, *p;
            if (maps[i].w || maps[i].start >= 0xc0000000ULL) continue;
            if ((pass == 0) != (maps[i].start < 0x10000000ULL)) continue;
            b = (const unsigned char *)(unsigned long)maps[i].start;
            e = (const unsigned char *)(unsigned long)maps[i].end;
            p = b;
            while (p + L <= e) {
                const unsigned char *hit = (const unsigned char *)memchr(p, (unsigned char)kPuName[0], (size_t)(e - L - p + 1));
                if (!hit) break;
                if (memcmp(hit, kPuName, L) == 0 && (hit == b || !srmIsIdentByte(hit[-1]))) {
                    name = (unsigned long)hit;
                    break;
                }
                p = hit + 1;
            }
        }
    }
    if (!name) { srmLog("srm direct: CHmiAppProcUnit rtti name not found", 0); return 0; }
    for (pass = 0; pass < 2 && !ti; ++pass) {
        for (i = 0; i < n && !ti; ++i) {
            unsigned long a, e;
            if (maps[i].w || maps[i].start >= 0xc0000000ULL) continue;
            if ((pass == 0) != (maps[i].start < 0x10000000ULL)) continue;
            a = (unsigned long)((maps[i].start + 3) & ~3ULL);
            e = (unsigned long)(maps[i].end & ~3ULL);
            for (; a + 4 <= e; a += 4) {
                if (*(const unsigned int *)a == (unsigned int)name) {
                    unsigned long t = a - 4;
                    if (oeInMaps(maps, n, t, 0) && oeInMaps(maps, n, t + 8, 0)) { ti = t; break; }
                }
            }
        }
    }
    if (!ti) { srmLog("srm direct: CHmiAppProcUnit typeinfo not found", 0); return 0; }
    for (pass = 0; pass < 2 && nvt == 0; ++pass) {
        for (i = 0; i < n && nvt < 8; ++i) {
            unsigned long a, e;
            if (maps[i].w || maps[i].start >= 0xc0000000ULL) continue;
            if ((pass == 0) != (maps[i].start < 0x10000000ULL)) continue;
            a = (unsigned long)((maps[i].start + 3) & ~3ULL);
            e = (unsigned long)(maps[i].end & ~3ULL);
            for (; a + 4 <= e && nvt < 8; a += 4) {
                if (*(const unsigned int *)a == (unsigned int)ti) {
                    unsigned long v = a + 4;
                    int off;
                    if (!oeInMaps(maps, n, v, 0) || !oeInMaps(maps, n, v - 8, 0)) continue;
                    off = *(const int *)(v - 8);
                    if (off > 0 || off < -256) continue;
                    {
                        int dup = 0;
                        for (k = 0; k < nvt; ++k) if (vts[k] == v) dup = 1;
                        if (!dup) vts[nvt++] = v;
                    }
                }
            }
        }
    }
    if (!nvt) { srmLog("srm direct: CHmiAppProcUnit vtable not found", 0); return 0; }
    {
        unsigned long stackvar = (unsigned long)&k;
        for (i = 0; i < n; ++i) {
            unsigned long a, e;
            if (!maps[i].w || maps[i].start >= 0xc0000000ULL) continue;
            if (maps[i].end - maps[i].start < 8) continue;
            if (stackvar >= maps[i].start && stackvar < maps[i].end) continue;
            a = (unsigned long)((maps[i].start + 3) & ~3ULL);
            e = (unsigned long)maps[i].end - 8;
            for (; a + 8 <= e; a += 4) {
                unsigned int w = *(const unsigned int *)a;
                for (k = 0; k < nvt; ++k) {
                    if (w == (unsigned int)vts[k]) {
                        unsigned int tid = *(const unsigned int *)(a + 4);
                        if (tid > 0 && tid < 0x10000) {
                            g_srmPuObj = a;
                            g_srmPuTid = tid;
                        }
                    }
                }
            }
        }
    }
    if (!g_srmPuObj) { srmLog("srm direct: CHmiAppProcUnit object not found", 0); return 0; }
    *(volatile unsigned int *)(g_srmPuObj + 4) = (unsigned int)self;
    return 1;
}

static void srmProcUnitUnbind(void)
{
    if (g_srmPuObj) {
        *(volatile unsigned int *)(g_srmPuObj + 4) = (unsigned int)g_srmPuTid;
        g_srmPuObj = 0;
        g_srmPuTid = 0;
    }
}

/* Is HmiMain3D's CRemotingProcUnit alive? PluginApp::start's connector activation dereferences it; without it the
 * activation would fault inside HmiMain3D. */
static int srmRemotingReady(const OeMap *maps, int n)
{
    unsigned long vt = srmVtableByRtti(maps, n, "17CRemotingProcUnit");
    unsigned long objs[1];
    if (!vt) return 0;
    return srmObjects(maps, n, vt, objs, 1) > 0;
}

/* Call HmiMain3D's own plugin directory scanner on the rw Plugins folder when the manifest was not scanned yet
 * (normally the hook's derived-feature answer makes HmiMain3D scan it itself). The scanner is located by its log
 * string. */
static int srmPluginScanner(const OeMap *maps, int n, unsigned long capp, const SrmLayout *lay)
{
    unsigned long s, fn, cnt0, cnt1;
    struct { void *p; } path;
    int swapped;
    cnt0 = srmCappCount(maps, n, capp);
    s = oeFindStr(maps, n, "Searching in Plugin directory: ");
    if (!s) { srmLog("srm direct: plugin scanner string not found", 0); return 0; }
    fn = oeFuncByPushRef(maps, n, s);
    if (!fn) { srmLog("srm direct: plugin scanner function not found", 0); return 0; }
    path.p = 0;
    srm_basicstring_ctor(&path, "/var/opt/hmi/data/rw/Plugins");
    swapped = srmProvSwapOn(maps, n, capp, lay);
    ((void (*)(void *, void *))fn)((void *)(unsigned long)capp, &path);
    if (swapped) srmProvSwapOff();
    if (path.p) srm_basicstring_dtor(&path);
    cnt1 = srmCappCount(maps, n, capp);
    srmLog("srm direct: plugin scan count %lu -> %lu", cnt0, cnt1);
    if (cnt1 == cnt0) {
        /* directory scanner did not add it: call the manifest loader directly */
        struct { void *p; } dir, file;
        unsigned long ls = oeFindStr(maps, n, "Loading of plugin failed: ");
        unsigned long lf = ls ? oeFuncByPushRef(maps, n, ls) : 0;
        if (lf) {
            dir.p = 0; file.p = 0;
            srm_basicstring_ctor(&dir, "/var/opt/hmi/data/rw/Plugins/NbtAndroidAuto");
            srm_basicstring_ctor(&file, "NbtAndroidAuto.manifest");
            swapped = srmProvSwapOn(maps, n, capp, lay);
            ((void (*)(void *, void *, void *))lf)((void *)(unsigned long)capp, &dir, &file);
            if (swapped) srmProvSwapOff();
            if (file.p) srm_basicstring_dtor(&file);
            if (dir.p) srm_basicstring_dtor(&dir);
            srmLog("srm direct: manifest load count %lu -> %lu", cnt1, srmCappCount(maps, n, capp));
        }
    }
    return 1;
}

struct SrmPollState {
    unsigned long vtCapp, vtMpa, vtDisp, vtMgr;
    unsigned long capp, disp, mpa;
    SrmLayout lay;
    int n, scanned, mpaSeen, waited, cappWait, mgrSeen;
};

static int srmPollStep(OeMap *maps, SrmPollState *st, int *doScan, int *ready, int *already)
{
    int faulted = 0;
    struct sigaction sa, osa;
    *doScan = 0;
    *ready = 0;
    *already = 0;
    pthread_mutex_lock(&g_oeMu);
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = oeSegvGuard;
    sigaction(SIGSEGV, &sa, &osa);
    if (sigsetjmp(g_oeJump, 1) == 0) {
        int i, k, mc, cc;
        unsigned long objs[16], cas[8];
        st->n = oeMaps(maps, 512);
        if (st->n > 0) {
            if (!st->vtCapp) st->vtCapp = srmVtableByRtti(maps, st->n, "11CAppManager");
            if (!st->vtMpa) st->vtMpa = srmVtableByRtti(maps, st->n, "16ManagedPluginApp");
            if (!st->vtDisp) st->vtDisp = srmVtableByRtti(maps, st->n, "N3bmw10DispatcherE");
            if (!st->lay.resolved && st->vtCapp && st->vtMpa)
                srmResolveLayout(maps, st->n, st->vtCapp, st->vtMpa, &st->lay);
            if (!st->mpa && st->capp && st->lay.resolved && oeInMaps(maps, st->n, st->capp + 8, 0)) {
                unsigned long arr = *(const unsigned int *)(st->capp + 4);
                unsigned long cnt = *(const unsigned int *)(st->capp + 8);
                if (arr && cnt > 0 && cnt < 32 && oeInMaps(maps, st->n, arr, 0) &&
                    oeInMaps(maps, st->n, arr + cnt * 4 - 1, 0)) {
                    for (i = 0; i < (int)cnt && !st->mpa; ++i) {
                        unsigned long pl = *(const unsigned int *)(arr + (unsigned long)i * 4);
                        char *nm;
                        if (!pl || !oeInMaps(maps, st->n, pl, 0) ||
                            !oeInMaps(maps, st->n, pl + st->lay.mpaOffName, 0)) continue;
                        nm = srmStrAt(maps, st->n, *(const unsigned int *)(pl + st->lay.mpaOffName), 80);
                        if (nm && strstr(nm, "NbtAndroidAuto")) st->mpa = pl;
                    }
                }
            }
            if (!st->mpa && st->vtMpa) {
                mc = srmObjects(maps, st->n, st->vtMpa, objs, 16);
                for (i = 0; i < mc && !st->mpa; ++i) {
                    unsigned long o = objs[i];
                    for (k = 0; k <= 0xb0; k += 4) {
                        unsigned long p = *(const unsigned int *)(o + (unsigned long)k);
                        char *s = srmStrAt(maps, st->n, p, 80);
                        if (s && strstr(s, "NbtAndroidAuto")) {
                            st->mpa = o;
                            break;
                        }
                    }
                }
            }
            if (st->vtCapp && !st->capp && st->lay.resolved) {
                cc = srmObjects(maps, st->n, st->vtCapp, cas, 8);
                for (i = 0; i < cc && !st->capp; ++i) {
                    unsigned long ca = cas[i];
                    unsigned long d = *(const unsigned int *)(ca + st->lay.cappOffDisp);
                    if (d && oeInMaps(maps, st->n, d, 0) &&
                        (!st->vtDisp || *(const unsigned int *)d == (unsigned int)st->vtDisp)) {
                        st->capp = ca; st->disp = d; break;
                    }
                    if (st->vtDisp) {
                        unsigned off;
                        for (off = 4; off <= 0x60; off += 4) {
                            d = *(const unsigned int *)(ca + off);
                            if (d && oeInMaps(maps, st->n, d, 0) &&
                                *(const unsigned int *)d == (unsigned int)st->vtDisp) {
                                st->capp = ca; st->disp = d; break;
                            }
                        }
                    }
                }
            }
            if (st->capp && !st->mpa && !st->scanned) {
                if (++st->cappWait >= 20) {
                    st->scanned = 1;
                    *doScan = 1;
                }
            }
            if (st->mpa && st->capp) {
                if (!st->mpaSeen) { st->mpaSeen = 1; srmLog("srm direct: our ManagedPluginApp found", 0); }
                if (created || g_creating || (oeInMaps(maps, st->n, st->mpa + st->lay.mpaOffApp, 0) &&
                                              *(const unsigned int *)(st->mpa + st->lay.mpaOffApp))) {
                    *already = 1;
                } else if (!st->mgrSeen) {
                    if (!st->vtMgr) st->vtMgr = srmVtableByRtti(maps, st->n, "22CHmiApplicationManager");
                    if (!st->vtMgr || srmObjects(maps, st->n, st->vtMgr, objs, 1) >= 1) {
                        st->mgrSeen = 1;
                        srmLog(st->vtMgr ? "srm direct: application manager there" : "srm direct: application manager's class not found", 0);
                    }
                } else if (st->waited++ >= 20) {
                    *ready = 1;   /* ~5 s+ after the ManagedPluginApp appeared: take over ourselves */
                }
            }
        }
    } else {
        faulted = 1;
    }
    sigaction(SIGSEGV, &osa, 0);
    pthread_mutex_unlock(&g_oeMu);
    return faulted;
}

static int srmRemotingReadySafe(OeMap *maps, int *nOut)
{
    int remoting = 0;
    struct sigaction sa, osa;
    pthread_mutex_lock(&g_oeMu);
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = oeSegvGuard;
    sigaction(SIGSEGV, &sa, &osa);
    if (sigsetjmp(g_oeJump, 1) == 0) {
        *nOut = oeMaps(maps, 512);
        if (*nOut > 0) remoting = srmRemotingReady(maps, *nOut);
    }
    sigaction(SIGSEGV, &osa, 0);
    pthread_mutex_unlock(&g_oeMu);
    return remoting;
}

static int srmProcUnitBindSafe(const OeMap *maps, int n)
{
    int bound = 0;
    struct sigaction sa, osa;
    pthread_mutex_lock(&g_oeMu);
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = oeSegvGuard;
    sigaction(SIGSEGV, &sa, &osa);
    if (sigsetjmp(g_oeJump, 1) == 0) bound = srmProcUnitBind(maps, n);
    sigaction(SIGSEGV, &osa, 0);
    pthread_mutex_unlock(&g_oeMu);
    return bound;
}

static void srmDirectAttach(const char *slotDir)
{
    static OeMap maps[512];
    SrmPollState st;
    int attempt;

    (void)slotDir;
    memset(&st, 0, sizeof(st));
    srmLayoutDefaults(&st.lay);
    if (created || g_creating) { srmLog("srm direct: plugin already created", 0); return; }
    slotFind();
    srmLog("srm direct: attach start, slot %c", g_slot ? g_slot : '?');

    /* polls every 250 ms for CAppManager/ManagedPluginApp (up to 45 s). Each scan holds g_oeMu (serializing
     * oeMaps's static buffer and SIGSEGV handler with OE takeover) and guards against concurrent unmaps. */
    for (attempt = 0; attempt < 180; ++attempt) {
        int doScan = 0, ready = 0, already = 0;
        if (created || g_creating) { srmLog("srm direct: plugin created/creating", 0); return; }
        if (srmPollStep(maps, &st, &doScan, &ready, &already)) { usleep(250000); continue; }
        if (already) { srmLog("srm direct: HMI started the plugin itself", 0); return; }
        if (doScan) {
            if (srmPluginScanner(maps, st.n, st.capp, &st.lay)) { usleep(250000); continue; }
        }
        if (ready) break;
        usleep(250000);
    }
    if (created || g_creating) { srmLog("srm direct: HMI started the plugin itself", 0); return; }
    if (!st.mpa || !st.capp || !st.disp) {
        srmLog("srm direct: objects not found (CAppManager/ManagedPluginApp) scanned=%d", st.scanned);
        return;
    }
    if (!srmRemotingReadySafe(maps, &st.n)) {
        srmLog("srm direct: CRemotingProcUnit not ready, plugin not started", 0);
        return;
    }
    /* Claim exclusive takeover right before touching autoStart/CHmiAppProcUnit/createConnector so we can never
     * race with HmiMain3D calling create() (especially while create() sleeps 20 s on an unproven slot). */
    pthread_mutex_lock(&g_createMu);
    if (created || g_creating) {
        pthread_mutex_unlock(&g_createMu);
        srmLog("srm direct: HMI started the plugin itself (create in progress)", 0);
        return;
    }
    g_srmAttaching = 1;
    pthread_mutex_unlock(&g_createMu);
    {
        unsigned long mpa = st.mpa, disp = st.disp;
        const SrmLayout *lay = &st.lay;
        int n = st.n;
        char *appName = oeInMaps(maps, n, mpa + lay->mpaOffName, 0)
                            ? srmStrAt(maps, n, *(const unsigned int *)(mpa + lay->mpaOffName), 100)
                            : 0;
        void *conn = 0;
        srmLog("srm direct: taking over start (HMI did not)", 0);
        /* do not let HmiMain3D's own state step start the same ManagedPluginApp later */
        if (oeInMaps(maps, n, mpa + lay->mpaOffAutoStart, 0))
            *(volatile unsigned char *)(mpa + lay->mpaOffAutoStart) = 0;
        /* Prefer calling HmiMain3D's own ManagedPluginApp::createConnector(mpa) so HmiMain3D reads its own
         * manifest connector fields; fall back to provider->vtable+0x20 if createConnector was not resolved. */
        if (lay->createConnectorFn && oeInMaps(maps, n, lay->createConnectorFn, 1)) {
            if (srmProcUnitBindSafe(maps, n)) {
                typedef void *(*MpaConnFn)(void *);
                conn = ((MpaConnFn)lay->createConnectorFn)((void *)(unsigned long)mpa);
                srmProcUnitUnbind();
            }
        } else {
            unsigned int prov = oeInMaps(maps, n, mpa + lay->mpaOffProv, 0)
                                    ? *(const unsigned int *)(mpa + lay->mpaOffProv) : 0;
            unsigned int pvt = (prov && oeInMaps(maps, n, prov, 0)) ? *(const unsigned int *)prov : 0;
            unsigned int pvtvt = (pvt && oeInMaps(maps, n, pvt + 0x20, 0)) ? *(const unsigned int *)(pvt + 0x20) : 0;
            if (pvt && pvtvt && oeInMaps(maps, n, pvtvt, 1) && srmProcUnitBindSafe(maps, n)) {
                typedef void *(*ConnFn)(void *, void *, void *, void *, int, void *);
                conn = ((ConnFn)pvtvt)((void *)(unsigned long)prov, (void *)(unsigned long)mpa,
                                       (void *)(unsigned long)*(const unsigned int *)(mpa + 0x88),
                                       (void *)(unsigned long)*(const unsigned int *)(mpa + 0x1c),
                                       (int)*(const unsigned char *)(mpa + 0x86),
                                       (void *)(unsigned long)(mpa + 0x18));
                srmProcUnitUnbind();
            }
        }
        srmLog("srm direct: connector created=%d (via %s)", conn ? 1 : 0,
               lay->createConnectorFn ? "ManagedPluginApp::createConnector" : "provider vt+0x20");
        if (!conn) {
            pthread_mutex_lock(&g_createMu);
            g_srmAttaching = 0;
            pthread_mutex_unlock(&g_createMu);
            return;
        }
        if (conn) {
            struct { unsigned long p; } key;
            bmw::Variant *v;
            SrmBox *box;
            key.p = 0;
            srm_basicstring_ctor(&key, "pluginAppConnector");
            v = (bmw::Variant *)srm_bundle_index((void *)(mpa + lay->mpaOffConfig), &key);
            box = (SrmBox *)malloc(sizeof(SrmBox));
            if (v && v->obj) {
                void *oldb = (void *)v->obj;
                void **ovt = *(void ***)oldb;
                if (ovt && ovt[1]) ((void (*)(void *))ovt[1])(oldb);
                v->obj = 0;
            }
            if (v && box) {
                box->vt = (void **)srmBoxVtable;
                box->ptr = conn;
                v->obj = reinterpret_cast<bmw::Variant::Box *>(box);
            } else if (box) {
                free(box);
                box = 0;
            }
            if (key.p) srm_basicstring_dtor(&key);
            if (!v || !box) {
                pthread_mutex_lock(&g_createMu);
                g_srmAttaching = 0;
                pthread_mutex_unlock(&g_createMu);
                srmLog("srm direct: config bundle insert failed", 0);
                return;
            }
            if (!appName || !*appName) appName = (char *)"NbtAndroidAuto";
            srmLog("srm direct: calling plugin create", 0);
            {
                bmw::IPluginApp *app = createImpl(*(bmw::IDispatcher *)(unsigned long)disp, appName,
                                                  *(const bmw::Bundle *)(unsigned long)(mpa + lay->mpaOffConfig),
                                                  *(const bmw::Bundle *)(unsigned long)(mpa + lay->mpaOffParams),
                                                  true);
                srmLog("srm direct: create returned=%d", app ? 1 : 0);
                if (app) {
                    /* Refresh maps: create() sleeps 20 s on an unproven slot before returning. */
                    pthread_mutex_lock(&g_oeMu);
                    n = oeMaps(maps, 512);
                    pthread_mutex_unlock(&g_oeMu);
                    /* The ManagedPluginApp state step stores the app at mpaOffApp, sets state 5 and calls the
                     * plugin app's virtual activate() (PluginApp vtable slot +0x10). */
                    if (oeInMaps(maps, n, mpa + lay->mpaOffApp, 0))
                        *(volatile unsigned int *)(mpa + lay->mpaOffApp) = (unsigned int)(unsigned long)app;
                    if (oeInMaps(maps, n, mpa + lay->mpaOffState, 0))
                        *(volatile unsigned int *)(mpa + lay->mpaOffState) = 5;
                    void **avt = *(void ***)app;
                    if (avt && avt[4] && oeInMaps(maps, n, (unsigned long)avt[4], 1)) {
                        ((void (*)(void *))avt[4])(app);
                        srmLog("srm direct: plugin activate called", 0);
                    } else {
                        srmLog("srm direct: plugin activate slot missing", 0);
                    }
                }
            }
        }
    }
}

extern "C" void nbt_aa_direct_attach(const char *slotDir)
{
    srmDirectAttach(slotDir);
}
#endif /* !NBT_AA_SRM_DIRECT_HOST_TEST */
#endif
