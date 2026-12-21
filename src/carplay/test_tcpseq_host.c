/* nbt_carplay host test: which part of a TCP segment over the USB multiplexor is new (tcp_new_part, cp_lockdown.h),
 * as tcp_poll uses it: in order, repeats, overlaps, a gap (data lost before it), and sequence numbers that wrap.
 * Build and run on a PC (Linux or macOS):
 *   gcc -std=gnu99 -Wall -Wextra -Isrc/carplay src/carplay/test_tcpseq_host.c -o test_tcpseq && ./test_tcpseq
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 */
#include <stdio.h>
#include <string.h>
#include "cp_lockdown.h"

static int g_fail;
#define CHECK(c)                                                                                                    \
    do {                                                                                                            \
        if (!(c)) {                                                                                                 \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                                                     \
            g_fail = 1;                                                                                             \
        }                                                                                                           \
    } while (0)

/* a stream of segments through tcp_new_part as tcp_poll takes them: the bytes that end up in order */
static unsigned g_tack;
static unsigned char g_got[4096];
static unsigned g_gotn, g_gaps, g_repeats;
static void segment(unsigned seq, const unsigned char* p, unsigned len)
{
    unsigned skip;
    const int take = tcp_new_part(seq, len, g_tack, &skip);
    if (take < 0)
        ++g_gaps;
    else if (!take)
        ++g_repeats;
    else {
        memcpy(g_got + g_gotn, p + skip, (unsigned)take);
        g_gotn += (unsigned)take;
        g_tack += (unsigned)take;
    }
}

int main(void)
{
    unsigned skip = 99, i;
    unsigned char data[1000];

    CHECK(tcp_new_part(100, 50, 100, &skip) == 50 && skip == 0);    /* the next byte */
    CHECK(tcp_new_part(50, 50, 100, &skip) == 0 && skip == 0);      /* all had already */
    CHECK(tcp_new_part(60, 30, 100, &skip) == 0);                   /* old, inside what came */
    CHECK(tcp_new_part(80, 50, 100, &skip) == 30 && skip == 20);    /* overlaps: only the new end */
    CHECK(tcp_new_part(101, 50, 100, &skip) == -1 && skip == 0);    /* one byte missing before it */
    CHECK(tcp_new_part(5000, 50, 100, &skip) == -1);                /* far after */
    CHECK(tcp_new_part(0xfffffff0u, 0x20, 0xfffffff8u, &skip) == 0x18 && skip == 8);   /* across the wrap */
    CHECK(tcp_new_part(0x10, 8, 0xfffffff8u, &skip) == -1);         /* after the wrap, with a gap */
    CHECK(tcp_new_part(0xfffffff8u, 8, 0x10, &skip) == 0);          /* before the wrap, had already */
    CHECK(tcp_new_part(0x80000000u, 1, 0, &skip) == -1);            /* half the space away: taken as after */

    /* a stream: in order, a repeat, an overlap, a gap that is never filled (the multiplexor has nobody who sends again) */
    for (i = 0; i < sizeof(data); ++i)
        data[i] = (unsigned char)(i * 7);
    g_tack = 0x7ffffff0u;   /* across the sign change of the difference */
    segment(0x7ffffff0u, data, 100);
    segment(0x7ffffff0u, data, 100);                  /* repeated */
    segment(0x7ffffff0u + 50, data + 50, 150);         /* overlaps the first by 50 */
    segment(0x7ffffff0u + 300, data + 300, 100);       /* 200..299 never came */
    segment(0x7ffffff0u + 200, data + 200, 100);       /* now it comes */
    segment(0x7ffffff0u + 300, data + 300, 100);       /* and this again */
    CHECK(g_gaps == 1 && g_repeats == 1);
    CHECK(g_gotn == 400 && !memcmp(g_got, data, 400));
    CHECK(g_tack == 0x7ffffff0u + 400);

    puts(g_fail ? "test_tcpseq_host: FAILED" : "test_tcpseq_host: all passed");
    return g_fail;
}
