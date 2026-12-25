/* nbt_carplay host test: what the USB multiplexor sends (cp_lockdown.c) against a pretend iPhone whose read ends only
 * with a packet that is not full. Every length of data, on a full-speed (64) and a high-speed (512) link: no frame of
 * whole packets, and the bytes arrive in order with the right sequence numbers.
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 */
#include "cp_lockdown.c"

struct cp_options g_opt;
volatile int g_stop;
void cp_reached(int step) { (void)step; }
int usb_gone(void) { return 0; }

static unsigned char g_got[16000];
static unsigned g_gotn, g_whole, g_wrong;

int usb_xfer(struct usb_pipe* p, void* data, unsigned n, unsigned ms, unsigned* actual)
{
    const unsigned char* f = data;
    (void)ms;
    *actual = n;
    if (n % p->packet == 0)
        ++g_whole;
    if (get32(f + 4) != n || get32(f + 16 + 4) != g_gotn)
        ++g_wrong;
    memcpy(g_got + g_gotn, f + 36, n - 36);
    g_gotn += n - 36;
    return 0;
}

int main(void)
{
    static struct usb u;
    static struct tcpc c;
    unsigned char b[2000];
    unsigned i, n, k, bad = 0;
    for (i = 0; i < sizeof(b); ++i)
        b[i] = (unsigned char)(i * 7);
    g_mux.u = &u;
    for (k = 64; k <= 512; k *= 8) {
        u.mux_out.packet = k;
        g_whole = g_wrong = 0;
        for (n = 0; n <= sizeof(b); ++n) {
            g_gotn = c.tseq = 0;
            if (tcp_send(&c, TCP_ACK, b, n) || g_gotn != n || c.tseq != n || memcmp(g_got, b, n))
                ++g_wrong;
        }
        printf("%u-byte packets: %u frames without an end, %u wrong\n", k, g_whole, g_wrong);
        bad += g_whole + g_wrong;
    }
    printf("%s\n", bad ? "MUX TEST FAILED" : "MUX TEST OK");
    return bad != 0;
}
