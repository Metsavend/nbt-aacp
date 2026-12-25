/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu. GNU GPL version 3 with the additional permission in NOTICE.md (GPLv3 parts). */
/* Host test for nbt_sn_readback.h: switch/fallback decisions, snapshot-slot ref/unref hand-off,
 * luma compaction, NV12 chroma de-interleave, and stats/failure counters.
 *   gcc -Wall -Wextra -std=gnu99 -o test_sn_readback_host test_sn_readback_host.c && ./test_sn_readback_host
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "nbt_sn_readback.h"

static int g_bad, g_n;
static void check(int ok, const char* what)
{
    ++g_n;
    if (!ok) {
        ++g_bad;
        printf("FAIL %s\n", what);
    }
}

/* ---- Stub reference-counted surface pool (models g_hw.in_use / av_frame_ref / av_frame_unref) ---- */

struct fake_surface {
    int id;
    int refcount;
};

struct fake_frame {
    struct fake_surface* surf;
};

static int g_ref_fail;

static int fake_ref(void* dst_p, const void* src_p)
{
    struct fake_frame* dst = (struct fake_frame*)dst_p;
    const struct fake_frame* src = (const struct fake_frame*)src_p;
    if (g_ref_fail)
        return -1;
    dst->surf = src->surf;
    if (dst->surf)
        ++dst->surf->refcount;
    return 0;
}

static void fake_move(void* dst_p, void* src_p)
{
    struct fake_frame* dst = (struct fake_frame*)dst_p;
    struct fake_frame* src = (struct fake_frame*)src_p;
    dst->surf = src->surf;
    src->surf = 0;
}

static void fake_unref(void* frame_p)
{
    struct fake_frame* f = (struct fake_frame*)frame_p;
    if (f->surf) {
        --f->surf->refcount;
        f->surf = 0;
    }
}

static void test_switches(void)
{
    /* nbt_decoder state decisions */
    check(sn_rb_decide(0, 0, 0) == SN_RB_OFF, "decoder: flag absent -> OFF (no symbol)");
    check(sn_rb_decide(0, 1, 0) == SN_RB_OFF, "decoder: flag absent -> OFF (with symbol)");
    check(sn_rb_decide(0, 1, 1) == SN_RB_OFF, "decoder: flag absent -> OFF (even if failed)");
    check(sn_rb_decide(1, 0, 0) == SN_RB_NO_SYM, "decoder: flag present, no symbol -> NO_SYM");
    check(sn_rb_decide(1, 1, 0) == SN_RB_ON, "decoder: flag present, symbol ok, not failed -> ON");
    check(sn_rb_decide(1, 1, 1) == SN_RB_FAILED, "decoder: flag present, failed -> FAILED");

    /* cp_screen 1 s reader key-frame decisions */
    /* the speed sign alone (the card is the AltScreen's): only with the sign on and Waze guiding */
    check(sn_cp_need_reader_keyframe(1, 0, 1, 1, 1, 0, 0, 0) == 1, "cp_screen: sign, Waze guides, readback off -> key frames");
    check(sn_cp_need_reader_keyframe(1, 0, 0, 1, 1, 0, 0, 0) == 0, "cp_screen: no speed sign -> no key frame");
    check(sn_cp_need_reader_keyframe(1, 0, 1, 0, 1, 0, 0, 0) == 0, "cp_screen: Waze not guiding -> no key frame");
    check(sn_cp_need_reader_keyframe(1, 0, 1, 1, 1, 0, 1, 0) == 0, "cp_screen: readback on, no fail -> no key frame");
    check(sn_cp_need_reader_keyframe(1, 0, 1, 1, 1, 0, 1, 1) == 1, "cp_screen: readback on, snreadfail -> key frames");
    check(sn_cp_need_reader_keyframe(0, 0, 1, 1, 1, 0, 0, 0) == 0, "cp_screen: screennav off -> no key frame");
    check(sn_cp_need_reader_keyframe(1, 1, 1, 1, 1, 0, 0, 0) == 0, "cp_screen: cluster-nav-off -> no key frame");
    check(sn_cp_need_reader_keyframe(1, 0, 1, 1, 0, 0, 0, 0) == 0, "cp_screen: sw decoder (no hw) -> no key frame");
    check(sn_cp_need_reader_keyframe(1, 0, 1, 1, 1, 1, 0, 0) == 0, "cp_screen: hwfail -> no key frame");
    check(sn_cp_need_reader_keyframe(1, 0, 1, 1, 1, 1, 1, 1) == 0, "cp_screen: hwfail + snreadfail -> no key frame");
    check(SN_SIGN_KEY_MS == 2000, "cp_screen: a key frame each 2 s for the sign");

    /* Gating of g_nv_lock / readback: CarPlay or Android Auto + hw + reader_on + snreadback + symbol + !failed */
    check(sn_rb_want_active(1, 1, 0, 1, 1, 1) == 1, "active: all conditions met (CarPlay) -> ON");
    check(sn_rb_want_active(0, 1, 0, 1, 1, 1) == 0, "active: flag absent -> OFF");
    check(sn_rb_want_active(1, 1, 0, 0, 1, 1) == 0, "active: screennav/speedlimit off -> OFF");
    check(sn_rb_want_active(1, 1, 0, 1, 0, 1) == 1, "active: Android Auto with speedlimit on -> ON");
    check(sn_rb_want_active(1, 1, 0, 0, 0, 1) == 0, "active: Android Auto with speedlimit off -> OFF");
    check(sn_rb_want_active(1, 1, 0, 1, 1, 0) == 0, "active: CPU decoder (not hw) -> OFF");
    check(sn_rb_want_active(1, 0, 0, 1, 1, 1) == 0, "active: symbol missing -> OFF");
    check(sn_rb_want_active(1, 1, 1, 1, 1, 1) == 0, "active: failed -> OFF");

    /* Decoupled speed-sign full-frame cadence */
    check(sn_rb_want_full_frame(0, 0, 5000, 0, SN_RB_SLI_MS) == 0, "full_frame: sign off -> luma-only");
    check(sn_rb_want_full_frame(0, 1, 5000, 0, SN_RB_SLI_MS) == 0, "full_frame: sign off even if confirming -> luma-only");
    check(sn_rb_want_full_frame(1, 0, 5000, 0, SN_RB_SLI_MS) == 1, "full_frame: sign on, first tick -> full");
    check(sn_rb_want_full_frame(1, 0, 5400, 5000, SN_RB_SLI_MS) == 0, "full_frame: 400 ms elapsed -> luma-only");
    check(sn_rb_want_full_frame(1, 1, 5400, 5000, SN_RB_SLI_MS) == 1, "full_frame: confirming new limit -> full at once");
    check(sn_rb_want_full_frame(1, 0, 5000 + SN_RB_SLI_MS - 1, 5000, SN_RB_SLI_MS) == 0,
          "full_frame: just under interval -> luma-only");
    check(sn_rb_want_full_frame(1, 0, 5000 + SN_RB_SLI_MS, 5000, SN_RB_SLI_MS) == 1,
          "full_frame: SN_RB_SLI_MS elapsed -> full");
}

static void test_snapshot_slot(void)
{
    struct fake_surface s1 = {1, 1}, s2 = {2, 1}, s3 = {3, 1};
    struct fake_frame f1 = {&s1}, f2 = {&s2}, f3 = {&s3};
    struct fake_frame slot_frame = {0}, taken = {0};
    struct sn_hw_slot slot;
    void* out_surf = 0;
    int out_w = 0, out_h = 0;

    memset(&slot, 0, sizeof(slot));
    slot.pending = &slot_frame;

    /* Empty take */
    check(sn_hw_slot_take(&slot, &taken, &out_surf, &out_w, &out_h, 1000, SN_RB_MAX_AGE_MS, fake_move, fake_unref) == 0,
          "slot: empty take returns 0");

    /* Put f1, then overwrite with f2 before reader takes: latest wins, f1 unref'd */
    check(sn_hw_slot_put(&slot, &f1, &s1, 1280, 480, 1000, fake_ref, fake_unref) == 0, "slot: put f1 ok");
    check(s1.refcount == 2, "slot: f1 refcount incremented while pending");
    check(sn_hw_slot_put(&slot, &f2, &s2, 1280, 480, 1500, fake_ref, fake_unref) == 0, "slot: put f2 replaces f1");
    check(s1.refcount == 1, "slot: f1 unref'd when replaced by f2");
    check(s2.refcount == 2, "slot: f2 refcount incremented");
    check(slot.replaced == 1, "slot: replaced counter incremented");

    /* Take f2 while fresh */
    check(sn_hw_slot_take(&slot, &taken, &out_surf, &out_w, &out_h, 1600, SN_RB_MAX_AGE_MS, fake_move, fake_unref) == 1,
          "slot: fresh take returns 1");
    check(out_surf == &s2 && taken.surf == &s2 && out_w == 1280 && out_h == 480, "slot: took f2 with right metadata");
    check(s2.refcount == 2, "slot: move preserves refcount");
    check(slot.has_pending == 0 && slot_frame.surf == 0, "slot: emptied after take");

    /* Release taken frame after readback */
    fake_unref(&taken);
    check(s2.refcount == 1, "slot: s2 released after unref");

    /* Stale snapshot dropped on take */
    check(sn_hw_slot_put(&slot, &f3, &s3, 800, 480, 2000, fake_ref, fake_unref) == 0, "slot: put f3 ok");
    check(s3.refcount == 2, "slot: f3 refcount incremented");
    check(sn_hw_slot_take(&slot, &taken, &out_surf, &out_w, &out_h, 4001, SN_RB_MAX_AGE_MS, fake_move, fake_unref) == -1,
          "slot: stale take (>2000 ms) returns -1");
    check(s3.refcount == 1, "slot: stale f3 unref'd on drop");
    check(slot.dropped_stale == 1 && slot.has_pending == 0, "slot: dropped_stale incremented and slot empty");

    /* Clear on reconfigure / reset */
    check(sn_hw_slot_put(&slot, &f1, &s1, 1280, 720, 5000, fake_ref, fake_unref) == 0, "slot: put f1 before clear");
    sn_hw_slot_clear(&slot, fake_unref);
    check(s1.refcount == 1 && !slot.has_pending && !slot.surface, "slot: clear releases pending frame");

    /* Ref failure leaves slot empty and does not leak old pending */
    check(sn_hw_slot_put(&slot, &f1, &s1, 1280, 480, 6000, fake_ref, fake_unref) == 0, "slot: put f1 before ref fail");
    g_ref_fail = 1;
    check(sn_hw_slot_put(&slot, &f2, &s2, 1280, 480, 6500, fake_ref, fake_unref) == -1, "slot: ref failure returns -1");
    g_ref_fail = 0;
    check(s1.refcount == 1 && s2.refcount == 1 && !slot.has_pending, "slot: ref failure unref'd old and left empty");
}

static void test_chroma_and_luma(void)
{
    /* Synthetic 8x4 picture -> 4x2 chroma planes, NV12 source stride = 12 (with 4 bytes padding per row) */
    const uint8_t nv12[2 * 12] = {
        /* row 0: U0,V0, U1,V1, U2,V2, U3,V3, pad x4 */
        10, 200, 11, 201, 12, 202, 13, 203, 0xff, 0xff, 0xff, 0xff,
        /* row 1: U4,V4, U5,V5, U6,V6, U7,V7, pad x4 */
        20, 210, 21, 211, 22, 212, 23, 213, 0xee, 0xee, 0xee, 0xee
    };
    uint8_t uv[16];
    memset(uv, 0, sizeof(uv));
    sn_nv12_deinterleave(nv12, 12, uv, uv + 8, 4, 2);
    const uint8_t expect_u[8] = {10, 11, 12, 13, 20, 21, 22, 23};
    const uint8_t expect_v[8] = {200, 201, 202, 203, 210, 211, 212, 213};
    check(memcmp(uv, expect_u, 8) == 0, "chroma: U plane matches NV12 even bytes");
    check(memcmp(uv + 8, expect_v, 8) == 0, "chroma: V plane matches NV12 odd bytes");

    /* Luma compaction when surface stride (6) > picture width (4), 3 rows */
    uint8_t y[3 * 6] = {
        1, 2, 3, 4, 99, 99,
        5, 6, 7, 8, 99, 99,
        9, 10, 11, 12, 99, 99
    };
    sn_compact_luma(y, 6, 4, 3);
    const uint8_t expect_y[12] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
    check(memcmp(y, expect_y, 12) == 0, "luma: compact stride 6 -> 4");

    /* No-op when stride == width */
    uint8_t y2[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    sn_compact_luma(y2, 4, 4, 2);
    check(memcmp(y2, expect_y, 8) == 0, "luma: no-op when stride == width");

    /* Compact YV12 planar U/V when surface is 6x3 chroma and shown picture is 4x2 chroma */
    uint8_t uv_p[2 * 6 * 3];
    memset(uv_p, 0xaa, sizeof(uv_p));
    for (int r = 0; r < 2; ++r)
        for (int c = 0; c < 4; ++c) {
            uv_p[r * 6 + c] = (uint8_t)(10 + r * 4 + c);
            uv_p[18 + r * 6 + c] = (uint8_t)(100 + r * 4 + c);
        }
    sn_compact_uv_planar(uv_p, 6, 3, 4, 2);
    const uint8_t exp_pu[8] = {10, 11, 12, 13, 14, 15, 16, 17};
    const uint8_t exp_pv[8] = {100, 101, 102, 103, 104, 105, 106, 107};
    check(memcmp(uv_p, exp_pu, 8) == 0 && memcmp(uv_p + 8, exp_pv, 8) == 0, "uv_planar: compact 6x3 -> 4x2");

    /* Sparse card signature: detects top-half changes, tolerates <= 4 jitter, ignores bottom half */
    static uint8_t img_a[160 * 64], img_b[160 * 64];
    for (int i = 0; i < 160 * 64; ++i)
        img_a[i] = (uint8_t)((i * 7) & 0xff);
    memcpy(img_b, img_a, sizeof(img_a));
    struct sn_card_sig sa, sb;
    sn_card_sig_compute(img_a, 160, 64, 160, &sa);
    sn_card_sig_compute(img_b, 160, 64, 160, &sb);
    check(sa.valid && sn_card_sig_same(&sa, &sb, SN_RB_SIG_TOL), "sig: identical frames match");
    /* Modify bottom half completely: still matches */
    memset(img_b + 32 * 160, 0x11, 32 * 160);
    sn_card_sig_compute(img_b, 160, 64, 160, &sb);
    check(sn_card_sig_same(&sa, &sb, SN_RB_SIG_TOL), "sig: bottom-half change ignored");
    /* Small +/- 3 quantization jitter in top half: still matches */
    for (int i = 0; i < 32 * 160; ++i)
        img_b[i] = img_a[i] < 252 ? (uint8_t)(img_a[i] + 3) : (uint8_t)(img_a[i] - 3);
    sn_card_sig_compute(img_b, 160, 64, 160, &sb);
    check(sn_card_sig_same(&sa, &sb, SN_RB_SIG_TOL), "sig: +/-3 jitter tolerated");
    /* Real card change (> tol) on a small 12x16 digit-sized patch in the top half: mismatch */
    for (int y = 10; y < 26; ++y)
        for (int x = 50; x < 62; ++x)
            img_b[y * 160 + x] = (uint8_t)(img_a[y * 160 + x] ^ 0x40);
    sn_card_sig_compute(img_b, 160, 64, 160, &sb);
    check(!sn_card_sig_same(&sa, &sb, SN_RB_SIG_TOL), "sig: top-half digit-sized change detected");
}

static void test_stats(void)
{
    struct sn_rb_stats st;
    memset(&st, 0, sizeof(st));

    check(sn_rb_stats_avg_us(&st) == 0, "stats: avg is 0 when empty");
    check(sn_rb_stats_record(&st, 1, 3000, SN_RB_FAIL_LIMIT) == 0, "stats: ok 3000 us");
    check(sn_rb_stats_record(&st, 1, 5000, SN_RB_FAIL_LIMIT) == 0, "stats: ok 5000 us");
    check(st.ok == 2 && st.fail == 0 && st.fail_streak == 0 && sn_rb_stats_avg_us(&st) == 4000 && st.max_us == 5000,
          "stats: avg 4000, max 5000");

    /* Two failures then a success resets streak without tripping fallback */
    check(sn_rb_stats_record(&st, 0, 100, SN_RB_FAIL_LIMIT) == 0, "stats: fail 1/3 does not trip");
    check(sn_rb_stats_record(&st, 0, 100, SN_RB_FAIL_LIMIT) == 0, "stats: fail 2/3 does not trip");
    check(st.fail == 2 && st.fail_streak == 2, "stats: fail_streak is 2");
    check(sn_rb_stats_record(&st, 1, 4000, SN_RB_FAIL_LIMIT) == 0, "stats: ok resets streak");
    check(st.fail_streak == 0 && st.ok == 3 && sn_rb_stats_avg_us(&st) == 4000, "stats: streak reset to 0");

    /* Consecutive failures survive a 60 s window reset */
    check(sn_rb_stats_record(&st, 0, 50, SN_RB_FAIL_LIMIT) == 0, "stats: fail 1 before window reset");
    check(sn_rb_stats_record(&st, 0, 50, SN_RB_FAIL_LIMIT) == 0, "stats: fail 2 before window reset");
    sn_rb_stats_reset_window(&st);
    check(st.ok == 0 && st.fail == 0 && st.sum_us == 0 && st.max_us == 0 && st.fail_streak == 2,
          "stats: window reset preserves fail_streak");
    check(sn_rb_stats_record(&st, 0, 50, SN_RB_FAIL_LIMIT) == 1, "stats: 3rd consecutive fail trips fallback");
    check(sn_rb_stats_record_kind(&st, 1, 1, 18000, SN_RB_FAIL_LIMIT) == 0 && st.fast_ok == 1 && st.ok == 1,
          "stats: fast_ok tracked separately");
}

static void test_canary(void)
{
    uint8_t buf[64 * 16];
    memset(buf, 0x20, sizeof(buf));
    sn_rb_canary_fill(buf, 64, 16);
    check(sn_rb_canary_written(buf, 64, 16) == 0, "canary: untouched buffer detected as failed");

    /* Overwrite even rows only (top field only): bottom field still has canary -> fail */
    for (int r = 0; r < 16; r += 2)
        memset(buf + r * 64, 0x10, 64);
    check(sn_rb_canary_written(buf, 64, 16) == 0, "canary: top-field-only write detected as failed");

    /* Overwrite odd rows only (bottom field only): top field still has canary -> fail */
    sn_rb_canary_fill(buf, 64, 16);
    for (int r = 1; r < 16; r += 2)
        memset(buf + r * 64, 0x10, 64);
    check(sn_rb_canary_written(buf, 64, 16) == 0, "canary: bottom-field-only write detected as failed");

    /* Partial copy (first 2 rows only, last 2 rows untouched) -> fail */
    sn_rb_canary_fill(buf, 64, 16);
    memset(buf, 0x10, 2 * 64);
    check(sn_rb_canary_written(buf, 64, 16) == 0, "canary: partial-height write detected as failed");

    /* Full ROI overwritten with black (0x10) or white (0xeb) -> pass */
    sn_rb_canary_fill(buf, 64, 16);
    memset(buf, 0x10, sizeof(buf));
    check(sn_rb_canary_written(buf, 64, 16) == 1, "canary: all-black DMA write passes");

    sn_rb_canary_fill(buf, 64, 16);
    memset(buf, 0xeb, sizeof(buf));
    check(sn_rb_canary_written(buf, 64, 16) == 1, "canary: all-white DMA write passes");

    /* Degenerate arguments */
    check(sn_rb_canary_written(0, 64, 16) == 0, "canary: NULL buffer fails");
    check(sn_rb_canary_written(buf, 8, 16) == 0, "canary: stride < 16 fails");
    check(sn_rb_canary_written(buf, 64, 1) == 0, "canary: top_rows < 2 fails");
}

int main(void)
{
    test_switches();
    test_snapshot_slot();
    test_chroma_and_luma();
    test_stats();
    test_canary();
    printf("%d of %d checks failed\n", g_bad, g_n);
    return g_bad != 0;
}
