/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu. GNU GPL version 3 with the additional permission in NOTICE.md (GPLv3 parts). */
/* nbt_sn_readback.h: pure helpers for reading Waze's turn card and speed-limit sign back from the car's
 * hardware-decoded NVVA video surface (NVVAVideoSurfaceGetBits) instead of re-decoding key frames on the CPU.
 *
 * Shared by nbt_decoder.c, cp_screen.c and test_sn_readback_host.c.
 */
#ifndef NBT_SN_READBACK_H
#define NBT_SN_READBACK_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define SN_READBACK_FLAG "/var/opt/hmi/data/rw/NbtAndroidAutoRT/decoder.snreadback"
#define SN_READBACK_FAIL_FILE "/fs/ram3/nbt-aa-native/decoder.snreadfail"

enum {
    SN_RB_MODE_NV12 = 0,     /* NVVAVideoSurfaceGetBits mode 0: Y in plane 0, interleaved UV in plane 1 */
    SN_RB_MODE_YV12 = 1,     /* NVVAVideoSurfaceGetBits mode 1: Y in plane 0, V in plane 1, U in plane 2 */
    SN_RB_FAIL_LIMIT = 3,    /* consecutive GetBits failures before falling back to key frames */
    SN_RB_MAX_AGE_MS = 2000, /* drop a queued snapshot older than this when the reader wakes up */
    SN_RB_SLI_MS = 2000,     /* full-frame speed-limit readback interval when decoder.speedlimit is on */
    SN_RB_SIG_STEP = 8,      /* 8x8 px grid over top-half card regions (hits every ~15x22 px digit multiple times) */
    SN_RB_SIG_MAX = 8192,    /* up to 1280x512 top-half at 8x8 step (~5120 bytes) */
    SN_RB_SIG_TOL = 4,       /* per-sample luma tolerance for H.264 quantization jitter */
    SN_RB_SIG_REFRESH_MS = 4000 /* force a full sn_read() at least this often even on static cards */
};

enum sn_rb_state {
    SN_RB_OFF = 0,    /* switch file absent: stay on key-frame CPU decode */
    SN_RB_ON = 1,     /* switch present, symbol resolved, not failed: read from surface */
    SN_RB_NO_SYM = 2, /* switch present, symbol missing: write fail file and fall back */
    SN_RB_FAILED = 3  /* switch present, GetBits failed SN_RB_FAIL_LIMIT times: fell back */
};

/* nbt_decoder's readback mode decision from the switch file, dlsym result, and session failure state. */
static inline enum sn_rb_state sn_rb_decide(int flag_exists, int has_symbol, int failed)
{
    if (!flag_exists)
        return SN_RB_OFF;
    if (!has_symbol)
        return SN_RB_NO_SYM;
    return failed ? SN_RB_FAILED : SN_RB_ON;
}

/* Whether nbt_decoder needs g_nv_lock and surface readback active right now: ONLY when CarPlay hardware decoding is
 * running, decoder.snreadback is enabled and healthy, AND the Waze turn-card / speed-limit reader is actually on. */
static inline int sn_rb_want_active(int flag_exists, int has_symbol, int failed, int reader_on, int carplay,
                                    int hw_active)
{
    return carplay && hw_active && reader_on && sn_rb_decide(flag_exists, has_symbol, failed) == SN_RB_ON;
}

/* Whether the current readback tick needs the full surface (Y + chroma for sli_analyze_yuv) vs only the top half of
 * luma (300 KB via nvvaMemfetch2D for sn_read). Runs full-frame immediately when confirming a newly seen limit
 * (sli_confirming), on the first tick (last_sli_ms == 0), or every sli_period_ms. */
static inline int sn_rb_want_full_frame(int sign_on, int sli_confirming, long long now_ms, long long last_sli_ms,
                                        long long sli_period_ms)
{
    if (!sign_on)
        return 0;
    if (sli_confirming || last_sli_ms <= 0)
        return 1;
    return now_ms - last_sli_ms >= sli_period_ms;
}

/* nbt_carplay (cp_screen.c): whether to ask the iPhone for a key frame every second for the screen-nav reader.
 * Suppressed only when readback is enabled (decoder.snreadback) and has not fallen back (no decoder.snreadfail). */
static inline int sn_cp_need_reader_keyframe(int screennav, int cluster_nav_off, int hw, int hwfail, int snreadback,
                                             int snreadfail)
{
    return screennav && !cluster_nav_off && hw && !hwfail && (!snreadback || snreadfail);
}

/* Single-slot snapshot hand-off between the decode thread and the screen-nav reader thread.
 * Caller holds the lock protecting the slot. */
typedef int (*sn_frame_ref_fn)(void* dst, const void* src);
typedef void (*sn_frame_move_fn)(void* dst, void* src);
typedef void (*sn_frame_unref_fn)(void* frame);

struct sn_hw_slot {
    void* pending;          /* preallocated frame container owned by the slot */
    int has_pending;        /* 1 when pending holds an active reference */
    void* surface;          /* NVVAVideoSurface* for pending */
    int pic_w, pic_h;       /* picture dimensions */
    long long posted_at;    /* timestamp (ms) when posted */
    unsigned replaced;      /* snapshots overwritten before the reader took them */
    unsigned dropped_stale; /* snapshots dropped on take because older than max_age_ms */
};

/* Put a new hardware-decoded frame into the slot; latest wins (any untaken previous frame is unref'd).
 * Returns 0 on success, -1 if ref_fn failed (slot is left empty). */
static inline int sn_hw_slot_put(struct sn_hw_slot* slot, const void* src_frame, void* surface, int pic_w, int pic_h,
                                 long long now_ms, sn_frame_ref_fn ref_fn, sn_frame_unref_fn unref_fn)
{
    if (!slot || !slot->pending || !src_frame || !surface || !ref_fn || !unref_fn)
        return -1;
    if (slot->has_pending) {
        unref_fn(slot->pending);
        slot->has_pending = 0;
        slot->surface = 0;
        ++slot->replaced;
    }
    if (ref_fn(slot->pending, src_frame) != 0)
        return -1;
    slot->has_pending = 1;
    slot->surface = surface;
    slot->pic_w = pic_w;
    slot->pic_h = pic_h;
    slot->posted_at = now_ms;
    return 0;
}

/* Take the queued snapshot into dst_frame (transfers ownership via move_fn).
 * Returns 1 if taken, 0 if empty, -1 if dropped as stale (age > max_age_ms, unref'd). */
static inline int sn_hw_slot_take(struct sn_hw_slot* slot, void* dst_frame, void** out_surface, int* out_w, int* out_h,
                                  long long now_ms, long long max_age_ms, sn_frame_move_fn move_fn,
                                  sn_frame_unref_fn unref_fn)
{
    if (!slot || !slot->has_pending)
        return 0;
    if (max_age_ms > 0 && now_ms - slot->posted_at > max_age_ms) {
        unref_fn(slot->pending);
        slot->has_pending = 0;
        slot->surface = 0;
        ++slot->dropped_stale;
        return -1;
    }
    move_fn(dst_frame, slot->pending);
    if (out_surface)
        *out_surface = slot->surface;
    if (out_w)
        *out_w = slot->pic_w;
    if (out_h)
        *out_h = slot->pic_h;
    slot->has_pending = 0;
    slot->surface = 0;
    return 1;
}

/* Release any queued snapshot without reading it (reconfigure, session reset, shutdown). */
static inline void sn_hw_slot_clear(struct sn_hw_slot* slot, sn_frame_unref_fn unref_fn)
{
    if (!slot || !slot->has_pending)
        return;
    unref_fn(slot->pending);
    slot->has_pending = 0;
    slot->surface = 0;
}

/* Compact luma rows in-place when the NVVA surface width exceeds the picture width. */
static inline void sn_compact_luma(uint8_t* y, int src_stride, int dst_w, int rows)
{
    if (src_stride <= dst_w || dst_w <= 0)
        return;
    for (int row = 1; row < rows; ++row)
        memmove(y + (size_t)row * (size_t)dst_w, y + (size_t)row * (size_t)src_stride, (size_t)dst_w);
}

/* De-interleave NV12 chroma (U0, V0, U1, V1, ..., row pitch uv_stride) into planar U and V (stride cw each),
 * matching the contiguous U-then-V layout expected by sli_analyze_yuv(). */
static inline void sn_nv12_deinterleave(const uint8_t* nv12_uv, int uv_stride, uint8_t* u_out, uint8_t* v_out, int cw,
                                        int ch)
{
    for (int row = 0; row < ch; ++row) {
        const uint8_t* src = nv12_uv + (size_t)row * (size_t)uv_stride;
        uint8_t* u = u_out + (size_t)row * (size_t)cw;
        uint8_t* v = v_out + (size_t)row * (size_t)cw;
        for (int x = 0; x < cw; ++x) {
            u[x] = src[2 * x];
            v[x] = src[2 * x + 1];
        }
    }
}

/* Compact YV12 planar U and V written by NVVAVideoSurfaceGetBits mode 1 into contiguous U-then-V
 * (each dst_cw x dst_ch, stride dst_cw) when surface geometry exceeds the shown picture geometry. */
static inline void sn_compact_uv_planar(uint8_t* uv, int src_cw, int src_ch, int dst_cw, int dst_ch)
{
    if (src_cw == dst_cw && src_ch == dst_ch)
        return;
    const size_t src_plane = (size_t)src_cw * (size_t)src_ch;
    const size_t dst_plane = (size_t)dst_cw * (size_t)dst_ch;
    for (int row = 1; row < dst_ch; ++row)
        memmove(uv + (size_t)row * (size_t)dst_cw, uv + (size_t)row * (size_t)src_cw, (size_t)dst_cw);
    for (int row = 0; row < dst_ch; ++row)
        memmove(uv + dst_plane + (size_t)row * (size_t)dst_cw, uv + src_plane + (size_t)row * (size_t)src_cw,
                (size_t)dst_cw);
}

/* Dense 8x8-px signature over the top-half luma turn-card regions (x = 70..1000 per mille, y = 0..500 per mille),
 * used to skip redundant sn_read() connected-component labeling when the card pixels have not changed. */
struct sn_card_sig {
    int valid, w, h, n;
    uint8_t px[SN_RB_SIG_MAX];
};

static inline void sn_card_sig_compute(const uint8_t* y, int w, int h, int stride, struct sn_card_sig* out)
{
    out->valid = 0;
    out->w = w;
    out->h = h;
    out->n = 0;
    if (!y || w < 32 || h < 16)
        return;
    const int x0 = (w * 70) / 1000;
    const int y1 = h / 2;
    int k = 0;
    for (int py = 0; py < y1; py += SN_RB_SIG_STEP) {
        const uint8_t* row = y + (size_t)py * (size_t)stride;
        for (int px = x0; px < w; px += SN_RB_SIG_STEP) {
            if (k >= SN_RB_SIG_MAX)
                return;
            out->px[k++] = row[px];
        }
    }
    out->n = k;
    out->valid = k > 0;
}

static inline int sn_card_sig_same(const struct sn_card_sig* a, const struct sn_card_sig* b, int tol)
{
    if (!a->valid || !b->valid || a->w != b->w || a->h != b->h || a->n != b->n)
        return 0;
    for (int i = 0; i < a->n; ++i) {
        int d = (int)a->px[i] - (int)b->px[i];
        if (d < 0)
            d = -d;
        if (d > tol)
            return 0;
    }
    return 1;
}

/* Write a 16-byte non-natural canary at the midpoint of four rows spanning both fields (even/odd) and top/bottom of
 * the top-half ROI before nvvaMemfetch2D (which returns void). */
static inline void sn_rb_canary_bytes(uint8_t out[16])
{
    static const uint8_t pat[16] = {0xa5, 0x5a, 0xc3, 0x3c, 0x96, 0x69, 0xf0, 0x0f,
                                    0x55, 0xaa, 0x33, 0xcc, 0x0f, 0xf0, 0x69, 0x96};
    memcpy(out, pat, 16);
}

static inline void sn_rb_canary_fill(uint8_t* y, int stride, int top_rows)
{
    if (!y || stride < 16 || top_rows < 2)
        return;
    uint8_t pat[16];
    sn_rb_canary_bytes(pat);
    const int x = (stride - 16) / 2;
    const int rows[4] = {0, 1, (top_rows - 2) & ~1, top_rows - 1};
    for (int i = 0; i < 4; ++i)
        memcpy(y + (size_t)rows[i] * (size_t)stride + (size_t)x, pat, 16);
}

/* Verify that nvvaMemfetch2D overwrote all four canary slots (both top and bottom fields). Returns 1 if written,
 * 0 if any slot still matches the sentinel (silent DMA failure or single-field failure). */
static inline int sn_rb_canary_written(const uint8_t* y, int stride, int top_rows)
{
    if (!y || stride < 16 || top_rows < 2)
        return 0;
    uint8_t pat[16];
    sn_rb_canary_bytes(pat);
    const int x = (stride - 16) / 2;
    const int rows[4] = {0, 1, (top_rows - 2) & ~1, top_rows - 1};
    for (int i = 0; i < 4; ++i) {
        if (memcmp(y + (size_t)rows[i] * (size_t)stride + (size_t)x, pat, 16) == 0)
            return 0;
    }
    return 1;
}

/* Readback statistics (per 60 s log window) and consecutive-failure counter. */
struct sn_rb_stats {
    int ok, fast_ok, fail, fail_streak, skipped_static;
    long long sum_us, max_us;
};

/* Record one readback outcome (fast = 1 for luma-only ROI, 0 for full-frame). Returns 1 on fail_limit. */
static inline int sn_rb_stats_record_kind(struct sn_rb_stats* st, int success, int fast, long long us, int fail_limit)
{
    if (success) {
        ++st->ok;
        if (fast)
            ++st->fast_ok;
        st->fail_streak = 0;
        st->sum_us += us;
        if (us > st->max_us)
            st->max_us = us;
        return 0;
    }
    ++st->fail;
    ++st->fail_streak;
    return fail_limit > 0 && st->fail_streak >= fail_limit;
}

static inline int sn_rb_stats_record(struct sn_rb_stats* st, int success, long long us, int fail_limit)
{
    return sn_rb_stats_record_kind(st, success, 0, us, fail_limit);
}

static inline long long sn_rb_stats_avg_us(const struct sn_rb_stats* st)
{
    return st->ok > 0 ? st->sum_us / st->ok : 0;
}

static inline void sn_rb_stats_reset_window(struct sn_rb_stats* st)
{
    st->ok = 0;
    st->fast_ok = 0;
    st->fail = 0;
    st->skipped_static = 0;
    st->sum_us = 0;
    st->max_us = 0;
}

#endif
