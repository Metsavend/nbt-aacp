/* nbt_carplay host test: the authentication chip's certificate is read when the iPhone asks for it (cp_acp.c).
 * SPDX-License-Identifier: GPL-3.0-only
 *
 *   gcc -std=gnu99 -Wall -Wextra -Isrc/carplay src/carplay/test_acp_host.c -lpthread -o test_acp
 *   ./test_acp        (exit 0 = every check passed)
 *
 * A fake chip behind open / read / write. While "BMW's iPod driver" uses it, each of our register reads gets the
 * register BMW just read (its version, 0x00) instead of ours: what slog.txt showed at 00:06:24 in JayJay #165's log
 * (car 2026-12-15), where nbt_carplay started while io-fs-media read the chip and sent the iPhone a wrong certificate
 * (aa04). The driver is gone once usb_open has ended it, before the iPhone's aa00.
 * Signing: BMW's driver signs again when the iPhone opens Bluetooth iAP, and its challenge can land after our start
 * (step10.zip, car 2026-12-15): the chip then signs BMW's challenge. A fake signature stands in for RSA (cp_crypto.c
 * checks the real one).
 */
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int fake_open(const char* path, int flags, ...);
static ssize_t fake_read(int fd, void* buf, size_t n);
static ssize_t fake_write(int fd, const void* buf, size_t n);
static int fake_close(int fd);
#define open fake_open
#define read fake_read
#define write fake_write
#define close fake_close
#include "cp_acp.c"
#undef open
#undef read
#undef write
#undef close

static unsigned char g_chip_cert[908];
static unsigned g_ptr;        /* the chip's register pointer */
static int g_bmw;             /* BMW's iPod driver reads the chip between our pointer write and our read */
static unsigned g_cert_reads; /* our pointer writes to registers 0x30 and up: certificate reads */
static unsigned char g_chal[128], g_sig[128];
static unsigned g_chaln, g_signs, g_bmw_signs;   /* signings started; the next g_bmw_signs of them sign BMW's challenge */
static int g_check_wrong;                         /* the certificate check never fits this chip */

static void fake_sign(unsigned char* sig, const unsigned char* c, unsigned n)
{
    unsigned i;
    for (i = 0; i < 128; ++i)
        sig[i] = (unsigned char)(c[i % n] ^ (i * 13));
}

int acp_signature_fits(const unsigned char* cert, unsigned certn, const unsigned char* dg, unsigned dn,
                       const unsigned char* sig, unsigned sn)
{
    unsigned char want[128];
    (void)cert;
    (void)certn;
    fake_sign(want, dg, dn);
    return !g_check_wrong && sn == 128 && !memcmp(want, sig, 128);
}

static int fake_open(const char* path, int flags, ...)
{
    (void)path;
    (void)flags;
    return 3;
}

static int fake_close(int fd)
{
    (void)fd;
    return 0;
}

static ssize_t fake_write(int fd, const void* buf, size_t n)
{
    (void)fd;
    const unsigned char* b = buf;
    g_ptr = b[0];
    if (n > 1 && g_ptr == 0x21)
        memcpy(g_chal, b + 1, g_chaln = (unsigned)n - 1);
    if (n > 1 && g_ptr == 0x10 && b[1] == 1) {
        ++g_signs;
        if (g_bmw_signs && g_bmw_signs--)
            memset(g_chal, 0xbb, g_chaln);
        fake_sign(g_sig, g_chal, g_chaln);
    }
    if (g_ptr >= 0x30)
        ++g_cert_reads;
    if (g_bmw)
        g_ptr = 0x00;
    return (ssize_t)n;
}

static ssize_t fake_read(int fd, void* buf, size_t n)
{
    static const unsigned char version[4] = {0x03, 0x00, 0x02, 0x00};
    unsigned char* out = buf;
    (void)fd;
    memset(out, 0, n);
    if (g_ptr == 0x00)
        memcpy(out, version, n < 4 ? n : 4);
    else if (g_ptr == 0x10)
        out[0] = 0x10;   /* signature ready */
    else if (g_ptr == 0x11)
        put16(out, 128);
    else if (g_ptr == 0x12)
        memcpy(out, g_sig, n);
    else if (g_ptr == 0x30)
        put16(out, sizeof(g_chip_cert));
    else if (g_ptr >= 0x31 && (g_ptr - 0x31) * 128 < sizeof(g_chip_cert))
        memcpy(out, g_chip_cert + (g_ptr - 0x31) * 128, n);
    return (ssize_t)n;
}

void say(const char* fmt, ...)
{
    va_list a;
    va_start(a, fmt);
    vprintf(fmt, a);
    va_end(a);
    putchar('\n');
}

long long ms_now(void)
{
    return 0;
}

void put16(unsigned char* p, unsigned v)
{
    p[0] = (unsigned char)(v >> 8);
    p[1] = (unsigned char)v;
}

unsigned get16(const unsigned char* p)
{
    return (unsigned)p[0] << 8 | p[1];
}

static int g_fail;

static void check(int ok, const char* what)
{
    printf("%s: %s\n", ok ? "ok" : "FAIL", what);
    g_fail += !ok;
}

int main(void)
{
    const unsigned char* cert = 0;
    unsigned i, n = 0, reads;
    for (i = 0; i < sizeof(g_chip_cert); ++i)
        g_chip_cert[i] = (unsigned char)(i * 7 + 3);

    g_bmw = 1;   /* nbt_carplay starts while BMW's driver authenticates the iPhone in configuration 2 */
    check(acp_open() == 0, "the chip answers at the start");
    check(g_cert_reads == 0, "no certificate register read at the start");
    g_bmw = 0;   /* usb_open ended BMW's driver; the iPhone sends aa00 */
    check(acp_cert(&cert, &n) == 0 && n == sizeof(g_chip_cert) && !memcmp(cert, g_chip_cert, n),
          "the certificate sent is the chip's");
    reads = g_cert_reads;
    check(acp_cert(&cert, &n) == 0 && g_cert_reads == reads && !memcmp(cert, g_chip_cert, n),
          "read once, then kept (AirPlay's auth-setup gets the same)");

    unsigned char ours[20], want[128], sig[128];
    unsigned sn = 0;
    memset(ours, 0x5a, sizeof(ours));
    fake_sign(want, ours, sizeof(ours));
    g_signs = 0;
    check(acp_sign(ours, sizeof(ours), sig, &sn) == 0 && sn == 128 && !memcmp(sig, want, 128) && g_signs == 1,
          "a signature that fits: signed once");
    g_signs = 0;
    g_bmw_signs = 1;
    check(acp_sign(ours, sizeof(ours), sig, &sn) == 0 && !memcmp(sig, want, 128) && g_signs == 2,
          "BMW's challenge signed instead of ours: signed again, ours sent");
    g_signs = 0;
    g_check_wrong = 1;
    check(acp_sign(ours, sizeof(ours), sig, &sn) == 0 && !memcmp(sig, want, 128) && g_signs == 2,
          "the check never fits: the same signature twice, sent");
    g_signs = 0;
    check(acp_sign(ours, sizeof(ours), sig, &sn) == 0 && !memcmp(sig, want, 128) && g_signs == 1,
          "then the check is left off: signed once");
    printf("%s\n", g_fail ? "FAILED" : "all passed");
    return g_fail != 0;
}
