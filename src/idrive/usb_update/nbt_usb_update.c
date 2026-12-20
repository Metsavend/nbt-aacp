/* nbt_usb_update: verify and install an NBT-AACP update from a FAT32 USB stick into the inactive A/B slot.
 *
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * Supports BOTH:
 *   1. An unzipped folder: /fs/usb{0,1,2}/aacp-update/manifest.json
 *   2. A .zip archive directly on the stick: /fs/usb{0,1,2}/*.zip or /fs/usb{0,1,2}/aacp-update/*.zip
 *      containing payload/manifest.json, aacp-update/manifest.json, or manifest.json (stored or deflate).
 *
 * Usage:
 *   nbt_usb_update --check     scan USB stick, write status, exit:
 *                              0 = valid update ready (different version from running slot)
 *                              1 = no update package found on USB
 *                              2 = package version is already running
 *                              3 = manifest invalid
 *   nbt_usb_update --install   verify every file's size + SHA-256 before touching disk, install into the
 *                              inactive slot (keeping all user settings), switch slot, sync, exit 0.
 */
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

#define RT_DIR "/var/opt/hmi/data/rw/NbtAndroidAutoRT"
#define PLUGIN_DIR "/var/opt/hmi/data/rw/Plugins/NbtAndroidAuto"
#define SLOT_INFO_FILE "/fs/ram3/nbt-aa-slot-info"
#define DEFAULT_STATUS_FILE "/fs/ram3/nbt-usb-update.status"
#define MAX_FILES 96
#define MAX_ZIP_ENTRIES 256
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

/* ---- Minimal streaming ZIP reader (stored + raw deflate via zlib) -------------------------------- */

typedef struct {
    char name[200];
    uint16_t method;
    uint32_t comp_size;
    uint32_t uncomp_size;
    uint32_t local_off;
} ZipEntry;

typedef struct {
    FILE* f;
    int count;
    char prefix[64]; /* e.g. "payload/" or "aacp-update/" or "" */
    ZipEntry entries[MAX_ZIP_ENTRIES];
} ZipArchive;

static uint16_t rd16(const uint8_t* p) { return (uint16_t)(p[0] | ((uint16_t)p[1] << 8)); }
static uint32_t rd32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void zip_close(ZipArchive* za) {
    if (za->f) { fclose(za->f); za->f = NULL; }
    za->count = 0;
}

static int zip_open(const char* path, ZipArchive* za) {
    memset(za, 0, sizeof(*za));
    za->f = fopen(path, "rb");
    if (!za->f) return -1;
    if (fseek(za->f, 0, SEEK_END) != 0) { zip_close(za); return -2; }
    long fsize = ftell(za->f);
    if (fsize < 22) { zip_close(za); return -3; }

    long tail_len = (fsize > 65560L) ? 65560L : fsize;
    uint8_t* tail = (uint8_t*)malloc((size_t)tail_len);
    if (!tail) { zip_close(za); return -4; }
    fseek(za->f, fsize - tail_len, SEEK_SET);
    if ((long)fread(tail, 1, (size_t)tail_len, za->f) != tail_len) {
        free(tail); zip_close(za); return -5;
    }

    long eocd = -1;
    {
        long i;
        for (i = tail_len - 22; i >= 0; --i) {
            if (rd32(tail + i) == 0x06054b50u) { eocd = i; break; }
        }
    }
    if (eocd < 0) { free(tail); zip_close(za); return -6; }

    uint16_t total_entries = rd16(tail + eocd + 10);
    uint32_t cd_size = rd32(tail + eocd + 12);
    uint32_t cd_off  = rd32(tail + eocd + 16);
    free(tail);

    if (cd_off + cd_size > (uint32_t)fsize || cd_size > 2 * 1024 * 1024) {
        zip_close(za);
        return -7;
    }
    uint8_t* cd = (uint8_t*)malloc(cd_size);
    if (!cd) { zip_close(za); return -8; }
    fseek(za->f, (long)cd_off, SEEK_SET);
    if (fread(cd, 1, cd_size, za->f) != cd_size) { free(cd); zip_close(za); return -9; }

    uint32_t pos = 0;
    uint16_t idx;
    for (idx = 0; idx < total_entries && pos + 46 <= cd_size && za->count < MAX_ZIP_ENTRIES; ++idx) {
        if (rd32(cd + pos) != 0x02014b50u) break;
        uint16_t method = rd16(cd + pos + 10);
        uint32_t csz    = rd32(cd + pos + 20);
        uint32_t usz    = rd32(cd + pos + 24);
        uint16_t nlen   = rd16(cd + pos + 28);
        uint16_t xlen   = rd16(cd + pos + 30);
        uint16_t clen   = rd16(cd + pos + 32);
        uint32_t loff   = rd32(cd + pos + 42);
        if (pos + 46u + nlen + xlen + clen > cd_size) break;
        if (nlen > 0 && nlen < sizeof(za->entries[0].name)) {
            ZipEntry* e = &za->entries[za->count];
            memcpy(e->name, cd + pos + 46, nlen);
            e->name[nlen] = '\0';
            e->method = method;
            e->comp_size = csz;
            e->uncomp_size = usz;
            e->local_off = loff;
            ++za->count;
        }
        pos += 46u + nlen + xlen + clen;
    }
    free(cd);

    /* Locate manifest.json and capture its directory prefix ("payload/", "aacp-update/", or "") */
    {
        int i;
        for (i = 0; i < za->count; ++i) {
            const char* nm = za->entries[i].name;
            size_t len = strlen(nm);
            if (strcmp(nm, "manifest.json") == 0) {
                za->prefix[0] = '\0';
                return 0;
            }
            if (len > 14 && strcmp(nm + len - 14, "/manifest.json") == 0) {
                size_t plen = len - 13; /* keep trailing '/' */
                if (plen < sizeof(za->prefix)) {
                    memcpy(za->prefix, nm, plen);
                    za->prefix[plen] = '\0';
                    return 0;
                }
            }
        }
    }
    zip_close(za);
    return -10;
}

static const ZipEntry* zip_find(const ZipArchive* za, const char* rel) {
    char full[256];
    int i;
    snprintf(full, sizeof(full), "%s%s", za->prefix, rel);
    for (i = 0; i < za->count; ++i) {
        if (strcmp(za->entries[i].name, full) == 0) return &za->entries[i];
    }
    return NULL;
}

typedef int (*ZipSinkFn)(const uint8_t* data, size_t len, void* ctx);

static int zip_stream_entry(const ZipArchive* za, const ZipEntry* e, ZipSinkFn sink, void* ctx) {
    uint8_t lhdr[30];
    if (fseek(za->f, (long)e->local_off, SEEK_SET) != 0) return -1;
    if (fread(lhdr, 1, 30, za->f) != 30 || rd32(lhdr) != 0x04034b50u) return -2;
    uint16_t nlen = rd16(lhdr + 26);
    uint16_t xlen = rd16(lhdr + 28);
    if (fseek(za->f, (long)nlen + (long)xlen, SEEK_CUR) != 0) return -3;

    if (e->method == 0) {
        uint8_t buf[16384];
        uint32_t left = e->comp_size;
        while (left > 0) {
            size_t want = (left > sizeof(buf)) ? sizeof(buf) : left;
            if (fread(buf, 1, want, za->f) != want) return -4;
            if (sink(buf, want, ctx) != 0) return -5;
            left -= (uint32_t)want;
        }
        return 0;
    }
    if (e->method == 8) {
        z_stream zs;
        uint8_t inb[16384], outb[16384];
        uint32_t left = e->comp_size;
        int zrc;
        memset(&zs, 0, sizeof(zs));
        if (inflateInit2(&zs, -MAX_WBITS) != Z_OK) return -6;
        for (;;) {
            if (zs.avail_in == 0 && left > 0) {
                size_t want = (left > sizeof(inb)) ? sizeof(inb) : left;
                if (fread(inb, 1, want, za->f) != want) { inflateEnd(&zs); return -7; }
                left -= (uint32_t)want;
                zs.next_in = inb;
                zs.avail_in = (uInt)want;
            }
            zs.next_out = outb;
            zs.avail_out = sizeof(outb);
            zrc = inflate(&zs, Z_NO_FLUSH);
            size_t have = sizeof(outb) - zs.avail_out;
            if (have > 0 && sink(outb, have, ctx) != 0) { inflateEnd(&zs); return -8; }
            if (zrc == Z_STREAM_END) break;
            if (zrc != Z_OK) { inflateEnd(&zs); return -9; }
        }
        inflateEnd(&zs);
        return 0;
    }
    return -10;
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

static int parse_manifest_buf(const char* buf, size_t n, Manifest* m) {
    memset(m, 0, sizeof(*m));
    const char* files_pos = strstr(buf, "\"files\"");
    if (!files_pos) return -2;

    if (!extract_str_in_range(buf, files_pos, "version", m->version, sizeof(m->version)) ||
        !extract_str_in_range(buf, files_pos, "layout", m->layout, sizeof(m->layout))) {
        if (!m->version[0]) extract_str_in_range(buf, buf + n, "version", m->version, sizeof(m->version));
        if (!m->layout[0])  extract_str_in_range(buf, buf + n, "layout", m->layout, sizeof(m->layout));
    }
    if (!m->version[0] || strcmp(m->layout, "slots") != 0) return -3;

    const char* p = strchr(files_pos, '[');
    if (!p) return -4;
    ++p;
    while (*p && m->count < MAX_FILES) {
        p = skip_ws(p);
        if (*p == ']') break;
        if (*p == ',') { ++p; continue; }
        if (*p != '{') break;
        const char* obj_start = p;
        const char* obj_end = find_obj_end(obj_start);
        if (!obj_end) return -5;
        FileEntry* e = &m->files[m->count];
        memset(e, 0, sizeof(*e));
        if (!extract_str_in_range(obj_start, obj_end, "source", e->source, sizeof(e->source)) ||
            !extract_str_in_range(obj_start, obj_end, "target", e->target, sizeof(e->target)) ||
            !extract_str_in_range(obj_start, obj_end, "mode",   e->mode,   sizeof(e->mode))   ||
            !extract_str_in_range(obj_start, obj_end, "sha256", e->sha256, sizeof(e->sha256)) ||
            !extract_ulong_in_range(obj_start, obj_end, "size", &e->size)) {
            return -6;
        }
        {
            int k;
            for (k = 0; e->sha256[k]; ++k) e->sha256[k] = (char)tolower((unsigned char)e->sha256[k]);
        }
        if (strlen(e->sha256) != 64) return -7;
        ++m->count;
        p = obj_end + 1;
    }
    return (m->count > 0) ? 0 : -8;
}

typedef struct { char* buf; size_t len; size_t cap; } MemSink;

static int mem_sink(const uint8_t* data, size_t len, void* ctx) {
    MemSink* ms = (MemSink*)ctx;
    if (ms->len + len >= ms->cap) return -1;
    memcpy(ms->buf + ms->len, data, len);
    ms->len += len;
    ms->buf[ms->len] = '\0';
    return 0;
}

static int load_manifest_file(const char* path, Manifest* m) {
    FILE* f = fopen(path, "rb");
    if (!f) return -1;
    char* buf = (char*)malloc(MAX_MANIFEST_BYTES + 1);
    if (!buf) { fclose(f); return -1; }
    size_t n = fread(buf, 1, MAX_MANIFEST_BYTES, f);
    fclose(f);
    buf[n] = '\0';
    int rc = parse_manifest_buf(buf, n, m);
    free(buf);
    return rc;
}

static int load_manifest_zip(const ZipArchive* za, Manifest* m) {
    const ZipEntry* e = zip_find(za, "manifest.json");
    if (!e) return -1;
    char* buf = (char*)malloc(MAX_MANIFEST_BYTES + 1);
    if (!buf) return -1;
    MemSink ms = { buf, 0, MAX_MANIFEST_BYTES };
    int s = zip_stream_entry(za, e, mem_sink, &ms);
    int rc = (s == 0) ? parse_manifest_buf(buf, ms.len, m) : -2;
    free(buf);
    return rc;
}

/* ---- Slot & USB discovery (folder OR .zip) ------------------------------------------------------- */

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

static int ends_with_ci(const char* s, const char* suf) {
    size_t sl = strlen(s), fl = strlen(suf);
    size_t i;
    if (sl < fl) return 0;
    for (i = 0; i < fl; ++i) {
        if (tolower((unsigned char)s[sl - fl + i]) != tolower((unsigned char)suf[i])) return 0;
    }
    return 1;
}

static int scan_dir_for_zip(const char* dir_path, char* out_zip, size_t out_sz, ZipArchive* za) {
    DIR* d = opendir(dir_path);
    struct dirent* de;
    if (!d) return 0;
    while ((de = readdir(d)) != NULL) {
        if (de->d_name[0] == '.') continue;
        if (!ends_with_ci(de->d_name, ".zip")) continue;
        char cand[320];
        snprintf(cand, sizeof(cand), "%s/%s", dir_path, de->d_name);
        if (zip_open(cand, za) == 0) {
            snprintf(out_zip, out_sz, "%s", cand);
            closedir(d);
            return 1;
        }
    }
    closedir(d);
    return 0;
}

/* Returns: 1 = folder found (out_path = dir), 2 = zip found (out_path = zip, za open), 0 = none */
static int find_usb_source(char* out_path, size_t out_sz, ZipArchive* za) {
    const char* override_dir = getenv("NBT_USB_UPDATE_DIR");
    if (override_dir && override_dir[0]) {
        char mf[320];
        snprintf(mf, sizeof(mf), "%s/manifest.json", override_dir);
        if (access(mf, R_OK) == 0) { snprintf(out_path, out_sz, "%s", override_dir); return 1; }
        if (ends_with_ci(override_dir, ".zip") && zip_open(override_dir, za) == 0) {
            snprintf(out_path, out_sz, "%s", override_dir);
            return 2;
        }
        if (scan_dir_for_zip(override_dir, out_path, out_sz, za)) return 2;
        return 0;
    }
    static const char* const kRoots[] = { "/fs/usb0", "/fs/usb1", "/fs/usb2" };
    unsigned i;
    /* 1. Prefer unzipped aacp-update/manifest.json */
    for (i = 0; i < sizeof(kRoots) / sizeof(kRoots[0]); ++i) {
        char dir[256], mf[320];
        snprintf(dir, sizeof(dir), "%s/aacp-update", kRoots[i]);
        snprintf(mf, sizeof(mf), "%s/manifest.json", dir);
        if (access(mf, R_OK) == 0) { snprintf(out_path, out_sz, "%s", dir); return 1; }
    }
    /* 2. Scan aacp-update/*.zip and USB root /*.zip */
    for (i = 0; i < sizeof(kRoots) / sizeof(kRoots[0]); ++i) {
        char sub[256];
        snprintf(sub, sizeof(sub), "%s/aacp-update", kRoots[i]);
        if (scan_dir_for_zip(sub, out_path, out_sz, za)) return 2;
        if (scan_dir_for_zip(kRoots[i], out_path, out_sz, za)) return 2;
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

typedef struct { Sha256Ctx sha; unsigned long total; } VerifySink;

static int verify_sink(const uint8_t* data, size_t len, void* ctx) {
    VerifySink* vs = (VerifySink*)ctx;
    sha256_update(&vs->sha, data, len);
    vs->total += (unsigned long)len;
    return 0;
}

static int verify_file_disk(const char* full_path, unsigned long expected_size, const char* expected_sha256) {
    FILE* f = fopen(full_path, "rb");
    if (!f) return -1;
    VerifySink vs;
    sha256_init(&vs.sha);
    vs.total = 0;
    uint8_t buf[16384];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) verify_sink(buf, n, &vs);
    int err = ferror(f);
    fclose(f);
    if (err || vs.total != expected_size) return -2;
    char actual[65];
    sha256_final_hex(&vs.sha, actual);
    return (strcmp(actual, expected_sha256) == 0) ? 0 : -3;
}

static int verify_file_zip(const ZipArchive* za, const char* rel, unsigned long expected_size, const char* expected_sha256) {
    const ZipEntry* e = zip_find(za, rel);
    if (!e) return -1;
    VerifySink vs;
    sha256_init(&vs.sha);
    vs.total = 0;
    if (zip_stream_entry(za, e, verify_sink, &vs) != 0) return -2;
    if (vs.total != expected_size) return -3;
    char actual[65];
    sha256_final_hex(&vs.sha, actual);
    return (strcmp(actual, expected_sha256) == 0) ? 0 : -4;
}

static int file_sink(const uint8_t* data, size_t len, void* ctx) {
    FILE* out = (FILE*)ctx;
    return (fwrite(data, 1, len, out) == len) ? 0 : -1;
}

static int copy_atomic_disk(const char* src, const char* dst, const char* mode_str) {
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

static int copy_atomic_zip(const ZipArchive* za, const char* rel, const char* dst, const char* mode_str) {
    const ZipEntry* e = zip_find(za, rel);
    if (!e || mkdir_parent(dst) != 0) return -1;
    char tmp[360];
    snprintf(tmp, sizeof(tmp), "%s.usb.tmp", dst);
    FILE* out = fopen(tmp, "wb");
    if (!out) return -2;
    int s = zip_stream_entry(za, e, file_sink, out);
    if (fclose(out) != 0 || s != 0) { unlink(tmp); return -3; }
    mode_t mode = (mode_t)strtoul(mode_str, NULL, 8);
    if (mode == 0) mode = 0644;
    chmod(tmp, mode);
    if (rename(tmp, dst) != 0) { unlink(tmp); return -4; }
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

    char src_path[256];
    ZipArchive za;
    memset(&za, 0, sizeof(za));
    int kind = find_usb_source(src_path, sizeof(src_path), &za);
    if (kind == 0) {
        write_status("Insert FAT32 USB with .zip or aacp-update/", "No update package found");
        printf("usb-update: no update package found on USB\n");
        return 1;
    }

    Manifest m;
    int rc;
    if (kind == 1) {
        char mf_path[320];
        snprintf(mf_path, sizeof(mf_path), "%s/manifest.json", src_path);
        rc = load_manifest_file(mf_path, &m);
    } else {
        rc = load_manifest_zip(&za, &m);
    }
    if (rc != 0) {
        char msg[128];
        snprintf(msg, sizeof(msg), "Invalid manifest.json (err %d)", rc);
        write_status("USB update error", msg);
        printf("usb-update: %s\n", msg);
        zip_close(&za);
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
        zip_close(&za);
        return 2;
    }

    char hdr[128], sub[128];
    snprintf(hdr, sizeof(hdr), "%s: %s", (kind == 2) ? "USB ZIP" : "USB", m.version);
    if (!do_install) {
        snprintf(sub, sizeof(sub), "Ready (%d files) -> slot %c", m.count, (running == 'a') ? 'B' : 'A');
        write_status(hdr, sub);
        printf("usb-update: %s (%s) from %s\n", hdr, sub, src_path);
        zip_close(&za);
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
            zip_close(&za);
            return 4;
        }
        int vrc;
        if (kind == 1) {
            char src[360];
            snprintf(src, sizeof(src), "%s/%s", src_path, e->source);
            vrc = verify_file_disk(src, e->size, e->sha256);
        } else {
            vrc = verify_file_zip(&za, e->source, e->size, e->sha256);
        }
        if (vrc != 0) {
            snprintf(sub, sizeof(sub), "SHA-256 failed: %.60s", e->source);
            write_status("USB update aborted", sub);
            printf("usb-update: verify failed (%d) for %s\n", vrc, e->source);
            zip_close(&za);
            return 5;
        }
    }

    /* Phase 2: install into the inactive slot */
    char target_slot = (running == 'a') ? 'b' : 'a';
    char slot_path[256];
    snprintf(slot_path, sizeof(slot_path), "%s/slot-%c", rt_dir(), target_slot);
    if (mkdir_p(slot_path) != 0 || mkdir_p(plugin_dir()) != 0) {
        write_status("USB update failed", "Cannot create target slot directory");
        zip_close(&za);
        return 6;
    }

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

        char dst[360];
        resolve_target(e->target, slot_path, dst, sizeof(dst));
        int crc;
        if (!dst[0]) crc = -1;
        else if (kind == 1) {
            char src[360];
            snprintf(src, sizeof(src), "%s/%s", src_path, e->source);
            crc = copy_atomic_disk(src, dst, e->mode);
        } else {
            crc = copy_atomic_zip(&za, e->source, dst, e->mode);
        }
        if (crc != 0) {
            snprintf(sub, sizeof(sub), "Copy failed: %.60s", e->source);
            write_status("USB update failed", sub);
            printf("usb-update: copy failed (%d) for %s -> %s\n", crc, e->source, dst);
            zip_close(&za);
            return 7;
        }
    }

    zip_close(&za);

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
