/* nv_read.h - reading memory that is not cached, as fast as it goes (nv_screen.hpp). x86 with SSE2.
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 */
#ifndef NBT_REMOTE_NV_READ_H
#define NBT_REMOTE_NV_READ_H
#include <string.h>

#ifdef __SSE__
#define NV_READ_XMM , "xmm0", "xmm1", "xmm2", "xmm3"
#define NV_READ_XMM2 , "xmm4", "xmm5"
#else   /* the compiler does not know them then, and does not use them (the car's build) */
#define NV_READ_XMM
#define NV_READ_XMM2
#endif

/* how many blocks of 64 bytes are the same from the start, n at the most: 16 bytes at a time, not 4 */
static inline unsigned long nv_same64(const void* a, const void* b, unsigned long n)
{
    const char* p = (const char*)a;
    const char* q = (const char*)b;
    unsigned long i;
    for (i = 0; i < n; ++i, p += 64, q += 64) {
        int same;
        __asm__ __volatile__("movdqu (%1), %%xmm0\n\tmovdqu 16(%1), %%xmm1\n\tmovdqu 32(%1), %%xmm2\n\tmovdqu 48(%1), %%xmm3\n\t"
                             "movdqu (%2), %%xmm4\n\tmovdqu 16(%2), %%xmm5\n\tpcmpeqd %%xmm4, %%xmm0\n\tpcmpeqd %%xmm5, %%xmm1\n\t"
                             "movdqu 32(%2), %%xmm4\n\tmovdqu 48(%2), %%xmm5\n\tpcmpeqd %%xmm4, %%xmm2\n\tpcmpeqd %%xmm5, %%xmm3\n\t"
                             "pand %%xmm1, %%xmm0\n\tpand %%xmm3, %%xmm2\n\tpand %%xmm2, %%xmm0\n\tpmovmskb %%xmm0, %0"
                             : "=r"(same) : "r"(p), "r"(q) : "memory" NV_READ_XMM NV_READ_XMM2);
        if (same != 0xFFFF) break;
    }
    return i;
}

/* Each read of such memory goes over the bus by itself, whatever its size: 16 bytes, not 4. from: to 16 bytes, n: to 64 */
static inline void nv_read16(void* to, const void* from, unsigned long n)
{
    for (n /= 64; n; --n) {
        __asm__ __volatile__("movdqa (%1), %%xmm0\n\tmovdqa 16(%1), %%xmm1\n\tmovdqa 32(%1), %%xmm2\n\tmovdqa 48(%1), %%xmm3\n\t"
                             "movdqu %%xmm0, (%0)\n\tmovdqu %%xmm1, 16(%0)\n\tmovdqu %%xmm2, 32(%0)\n\tmovdqu %%xmm3, 48(%0)"
                             : : "r"(to), "r"(from) : "memory" NV_READ_XMM);
        to = (char*)to + 64;
        from = (const char*)from + 64;
    }
}
/* the same from any address and of any length: what a USB transfer brought (usbd_alloc's memory is not cached either) */
static inline void nv_copy(void* to, const void* from, unsigned long n)
{
    unsigned long head = -(unsigned long)from & 15, body;
    if (head > n) head = n;
    body = (n - head) & ~63UL;
    memcpy(to, from, head);
    nv_read16((char*)to + head, (const char*)from + head, body);
    memcpy((char*)to + head + body, (const char*)from + head + body, n - head - body);
}
/* what the caches have of it goes: the next read is from the memory */
static inline void nv_forget(const void* at, unsigned long n)
{
    const char* p = (const char*)at;
    const char* const end = p + n;
    for (; p < end; p += 64) __asm__ __volatile__("clflush (%0)" : : "r"(p) : "memory");
    __asm__ __volatile__("mfence" : : : "memory");
}

#endif
