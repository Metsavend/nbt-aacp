/* Host test: kcompat.h against the kernel's definitions where rtw88 depends on their exact result.
 * SPDX-License-Identifier: GPL-2.0 OR BSD-3-Clause (as rtw88)
 * Copyright (C) 2026 ghreyy59
 *
 * Build and run on a PC (Linux, gcc), with the kernel's flags as the build uses them (scripts/build_qnx.py):
 *   gcc -std=gnu99 -Wall -Wextra -funsigned-char -fno-strict-aliasing -Isrc/wifi/rtw88 \
 *       src/wifi/rtw88/test_kcompat_host.c -o /tmp/test_kcompat && /tmp/test_kcompat
 */
#include <time.h>
#include <unistd.h>
#include "kcompat.h"

static int fails, checks;

static void check(int ok, const char* what, unsigned long long got, unsigned long long want)
{
    ++checks;
    if (!ok) {
        ++fails;
        printf("FAIL %s: %llx, want %llx\n", what, got, want);
    }
}

/* lib/bcd.c */
static unsigned kernel_bcd2bin(unsigned char val)
{
    return (val & 0x0f) + (val >> 4) * 10;
}

/* what kcompat.h takes from rtw88_glue.c */
void rtw88_udelay(unsigned us)
{
    usleep(us);
}

long long rtw88_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

/* a register read over USB: op_us long, ready from the ready-th on */
static unsigned reads, ready, op_us;

static unsigned rd(void)
{
    usleep(op_us);
    return ++reads >= ready;
}

/* include/linux/iopoll.h, poll_timeout_us_atomic(), with delay_before_op false: reads made, and its result */
static int kernel_poll_atomic(unsigned delay_us, unsigned timeout_us)
{
    long long left_ns = (long long)timeout_us * 1000;
    for (;;) {
        const int expired = timeout_us && left_ns < 0;
        if (rd())
            return 0;
        if (expired)
            return -ETIMEDOUT;
        if (delay_us) {
            usleep(delay_us);
            if (timeout_us)
                left_ns -= delay_us * 1000LL;
        }
        if (timeout_us)
            left_ns--;
    }
}

int main(void)
{
    /* phy.c:1219: bcd_to_dec_pwr_by_rate(val, i) = bcd2bin(val >> (i * 8)), each byte of a table word in BCD */
    static const u32 words[] = {0x00000000, 0x12345678, 0x30282624, 0x40383634, 0x99999999, 0xffffffff, 0x01020304};
    /* fw.c:430 (the H2C mailbox: 100 us, 3000 us) and mac.c:145 (power sequence: 50 us) with reads of 1 ms (USB) */
    static const unsigned polls[][4] = {{100, 3000, 20, 1000}, {100, 3000, 1000, 1000}, {50, 50000, 5, 200}};
    unsigned w, i;
    for (w = 0; w < sizeof(words) / sizeof(words[0]); ++w)
        for (i = 0; i < 4; ++i) {
            const u32 val = words[w];
            const unsigned got = bcd2bin(val >> (i * 8)), want = kernel_bcd2bin((unsigned char)(val >> (i * 8)));
            check(got == want, "bcd2bin(val >> 8 * i)", got, want);
        }

    /* include/linux/types.h: bool is _Bool, any value not 0 is 1 (tx.c:385: bool stbc = si->stbc_en, which is 2) */
    {
        struct { u8 stbc_en : 2; } si = {2};
        const bool stbc = si.stbc_en, b8 = BIT(8);
        check(stbc == 1, "bool of 2", stbc, 1);
        check(b8 == 1, "bool of BIT(8)", b8, 1);
    }

    /* read_poll_timeout_atomic: as many reads as the kernel's, and its result */
    for (i = 0; i < sizeof(polls) / sizeof(polls[0]); ++i) {
        unsigned v, want_reads;
        int got, want;
        ready = polls[i][2], op_us = polls[i][3];
        reads = 0;
        want = kernel_poll_atomic(polls[i][0], polls[i][1]);
        want_reads = reads;
        reads = 0;
        got = read_poll_timeout_atomic(rd, v, v, polls[i][0], polls[i][1], false);
        check(got == want, "read_poll_timeout_atomic result", (unsigned)got, (unsigned)want);
        check(reads == want_reads, "read_poll_timeout_atomic reads", reads, want_reads);
    }
    printf("%s: %d checks, %d failed\n", fails ? "FAILED" : "ALL PASSED", checks, fails);
    return fails != 0;
}
