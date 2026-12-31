/* SPDX-License-Identifier: GPL-3.0-only OR MIT
 * Copyright (C) 2026 Rainer Tok
 *
 * nbt_sli.h: the speed limit sign and the alert badge of the phone's navigation app (Waze, Google Maps), read off the
 * phone's picture for nbt_cluster (Rainer Tok's, discussion 56, 2026-12-14; Advanced: "Phone map speed limit (may
 * differ from car's sign)", decoder.speedlimit). It knows nothing of the car's own sign recognition: both can show.
 *
 * YUV 4:2:0, the chroma at half size. The sign: the European red ring round a white disc, found from red runs down a
 * column, re-centered horizontally and vertically to measure both outer (rx, ry) and inner white-disc (irx, iry)
 * ellipses, and checked at 16 angles; ink is masked inside the inner white ellipse, segmented into 1, 2 or 3 aligned
 * digit boxes, and matched by zero-mean cosine similarity against the 8-font 8 x 12 templates in
 * nbt_screen_nav_digits.h (only limits that exist: 5 to 140 km/h). The alert: Waze's amber camera / police / hazard
 * badge in the top left (never speeding). nbt_decoder's picture reader hands each picture to sli_analyze_yuv_aspect
 * and the result to sli_track, which requires two agreeing reads before showing a new limit and writes
 * /fs/ram3/nbt-aa-speedlimit ("limit=N\nalert=0|1\n", no file without either); nbt_cluster shows it for 12 s, only
 * while a route is guided. The includer defines say(fmt, ...) before it (sli_track logs with it). */
#ifndef NBT_SLI_H
#define NBT_SLI_H
#include <fcntl.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "nbt_screen_nav_digits.h"

#define SLI_OUT_FILE "/fs/ram3/nbt-aa-speedlimit"
#define SLI_TMP_FILE "/fs/ram3/nbt-aa-speedlimit.new"

/* 16-angle unit circle scaled by 1024 */
static const int kSliCos16[16] = {
    1024, 946, 724, 392, 0, -392, -724, -946, -1024, -946, -724, -392, 0, 392, 724, 946
};
static const int kSliSin16[16] = {
    0, 392, 724, 946, 1024, 946, 724, 392, 0, -392, -724, -946, -1024, -946, -724, -392
};

static int sli_is_valid_speed(int v)
{   /* 140 stays: Poland's and Bulgaria's motorways */
    static const int kValid[] = { 5, 10, 15, 20, 25, 30, 35, 40, 45, 50, 60, 70, 80, 90, 100, 110, 120, 130, 140 };
    for (size_t i = 0; i < sizeof(kValid) / sizeof(kValid[0]); ++i)
        if (kValid[i] == v)
            return 1;
    return 0;
}

static int sli_is_red(int y, int u, int v)
{
    /* Google Maps thin 2-px red rings get 4:2:0 chroma-blended with the white pill background (v ~ 145..160) */
    return y >= 28 && y <= 222 && v >= 144 && u <= 130 && (v - u) >= 26;
}

static int sli_is_white(int y, int u, int v)
{
    const int du = u - 128, dv = v - 128;
    return y >= 116 && du >= -30 && du <= 30 && dv >= -30 && dv <= 30;
}

static int sli_is_dark(int y, int u, int v)
{
    const int du = u - 128, dv = v - 128;
    return y <= 92 && du >= -32 && du <= 32 && dv >= -32 && dv <= 32;
}

/* Clamped bilinear sample of Y plane at 1/16th pixel precision */
static int sli_sample_y(const uint8_t* yp, int ystride, int w, int h, int qx, int qy)
{
    const int max_qx = (w - 2) << 4, max_qy = (h - 2) << 4;
    if (qx < 0) qx = 0;
    else if (qx > max_qx) qx = max_qx;
    if (qy < 0) qy = 0;
    else if (qy > max_qy) qy = max_qy;
    const int ix = qx >> 4, iy = qy >> 4;
    const int fx = qx & 15, fy = qy & 15;
    const int p00 = yp[iy * ystride + ix];
    const int p10 = yp[iy * ystride + ix + 1];
    const int p01 = yp[(iy + 1) * ystride + ix];
    const int p11 = yp[(iy + 1) * ystride + ix + 1];
    const int top = p00 * (16 - fx) + p10 * fx;
    const int bot = p01 * (16 - fx) + p11 * fx;
    return (top * (16 - fy) + bot * fy + 128) >> 8;
}

/* Sample a tight ink box [x0..x1] x [y0..y1] into an 8 x 12 zero-mean float grid (3 x 3 cell-center subsamples)
 * centered in a width of pad_bw pixels; samples outside [x0 - 0.5, x1 + 0.5] are background (0 ink) so neighboring digits
 * do not bleed into a padded '1'. When invert != 0 (night-mode dark disc + bright white digits, e.g. 2GIS), ink is
 * bright-on-dark ((yv - bg_ref) / (fg_ref - bg_ref)). Returns the L2 norm of the zero-mean grid. */
static float sli_sample_grid(const uint8_t* yp, int ystride, int w, int h, int x0, int y0, int x1, int y1,
                             int bg_ref, int fg_ref, int invert, float pad_bw, float out96[96])
{
    const int bh = y1 - y0 + 1;
    const float bx0 = 0.5f * (float)(x0 + x1) - 0.5f * pad_bw;
    const float by0 = (float)y0 - 0.5f;
    const float x_lo = (float)x0 - 0.5f, x_hi = (float)x1 + 0.5f;
    const int span = invert ? (fg_ref - bg_ref) : (bg_ref - fg_ref);
    const float inv_span = 1.0f / (float)(span > 0 ? span : 1);
    float mean = 0.0f;

    for (int cy = 0; cy < 12; ++cy) {
        for (int cx = 0; cx < 8; ++cx) {
            float acc = 0.0f;
            for (int sy = 0; sy < 3; ++sy) {
                const float fy = by0 + (float)((cy * 3 + sy) * 2 + 1) * (float)bh / 72.0f;
                const int qy = (int)(fy * 16.0f + 0.5f);
                for (int sx = 0; sx < 3; ++sx) {
                    const float fx = bx0 + (float)((cx * 3 + sx) * 2 + 1) * pad_bw / 48.0f;
                    int yv;
                    if (fx < x_lo || fx > x_hi) {
                        yv = bg_ref;
                    } else {
                        const int qx = (int)(fx * 16.0f + 0.5f);
                        yv = sli_sample_y(yp, ystride, w, h, qx, qy);
                    }
                    float ink = (float)(invert ? (yv - bg_ref) : (bg_ref - yv)) * inv_span;
                    if (ink < 0.0f) ink = 0.0f;
                    else if (ink > 1.0f) ink = 1.0f;
                    acc += ink;
                }
            }
            const float cell = acc * (1.0f / 9.0f);
            out96[cy * 8 + cx] = cell;
            mean += cell;
        }
    }
    mean *= (1.0f / 96.0f);
    float ss = 0.0f;
    for (int i = 0; i < 96; ++i) {
        out96[i] -= mean;
        ss += out96[i] * out96[i];
    }
    return sqrtf(ss);
}

/* Classify a tight digit box (x0..x1, y0..y1) into '0'..'9', returning confidence score (0 = rejected).
 * Uses the 8-font zero-mean templates from nbt_screen_nav_digits.h: tight box for 0,2..9 (invariant to Waze's
 * condensed ~0.41-aspect CarPlay font as well as wider fonts) and 0.6*h padded box for '1'. */
static int sli_classify_digit(const uint8_t* yp, int ystride, int w, int h, int x0, int y0, int x1, int y1,
                              int bg_ref, int fg_ref, int invert, int x_aspect_q8, int pos, int nchars, int prev_digit,
                              int* out_digit)
{
    const int bw = x1 - x0 + 1, bh = y1 - y0 + 1;
    if (bw < 1 || bh < 5 || x0 < 0 || y0 < 0 || x1 + 1 >= w || y1 + 1 >= h)
        return 0;
    const int vis_aspect_q8 = (bw * x_aspect_q8) / bh;
    const int n_tpl = (int)(sizeof(sn_digit) / sizeof(sn_digit[0]));

    float scores[10];
    for (int d = 0; d < 10; ++d)
        scores[d] = -9.0f;

    /* 1. Tight-box cosine similarity for 0, 2..9 (aspect-invariant across condensed Waze and wide fonts) */
    if (vis_aspect_q8 >= 68) {
        float gt[96];
        const float gtn = sli_sample_grid(yp, ystride, w, h, x0, y0, x1, y1, bg_ref, fg_ref, invert, (float)bw, gt);
        if (gtn > 1e-5f) {
            for (int i = 0; i < n_tpl; ++i) {
                const int d = i % 10;
                if (d == 1)
                    continue;
                float dot = 0.0f, tt = 0.0f;
                for (int j = 0; j < 96; ++j) {
                    const float tv = (float)sn_digit[i][j];
                    dot += gt[j] * tv;
                    tt += tv * tv;
                }
                const float sc = dot / (gtn * sqrtf(tt));
                if (sc > scores[d])
                    scores[d] = sc;
            }
        }
    }

    /* 2. Padded-box cosine similarity for '1' (sn_digit[*][1] templates are padded to 0.6 * h wide) */
    if (vis_aspect_q8 <= 165) {
        const float min_bw = (float)(bh * 6 * 256) / (float)(10 * x_aspect_q8);
        const float pad_bw = (float)bw > min_bw ? (float)bw : min_bw;
        float gp[96];
        const float gpn = sli_sample_grid(yp, ystride, w, h, x0, y0, x1, y1, bg_ref, fg_ref, invert, pad_bw, gp);
        if (gpn > 1e-5f) {
            for (int i = 1; i < n_tpl; i += 10) {
                float dot = 0.0f, tt = 0.0f;
                for (int j = 0; j < 96; ++j) {
                    const float tv = (float)sn_digit[i][j];
                    dot += gp[j] * tv;
                    tt += tv * tv;
                }
                const float sc = dot / (gpn * sqrtf(tt));
                if (sc > scores[1])
                    scores[1] = sc;
            }
            /* Beakless vertical-bar '1' (cols 3..4 solid, zero mean: +0.75 on cols 3..4, -0.25 elsewhere, norm = 4.24264) */
            if (vis_aspect_q8 <= 90) {
                float dot = 0.0f;
                for (int r = 0; r < 12; ++r)
                    for (int c = 0; c < 8; ++c)
                        dot += gp[r * 8 + c] * ((c == 3 || c == 4) ? 0.75f : -0.25f);
                const float sc = dot / (gpn * 4.2426407f);
                if (sc > scores[1])
                    scores[1] = sc;
            }
        }
    }

    /* Global best across all 0..9 (prevents coercing a clearly different digit into an allowed grammar slot) */
    float glob_best = -9.0f, glob_second = -9.0f;
    for (int d = 0; d < 10; ++d) {
        if (scores[d] > glob_best) {
            glob_second = glob_best;
            glob_best = scores[d];
        } else if (scores[d] > glob_second) {
            glob_second = scores[d];
        }
    }

    int best_d = -1;
    float best_sc = -9.0f, second_sc = -9.0f;
    for (int d = 0; d <= 9; ++d) {
        if (nchars == 1 && d != 5)
            continue;
        if (nchars >= 2 && pos == 0 && d == 0)
            continue;
        if (nchars == 3 && pos == 0 && d != 1)
            continue;
        if (nchars == 3 && pos == 1 && d > 4)
            continue;
        if (nchars == 3 && pos == 2 && d != 0)
            continue;
        if (nchars == 2 && pos == 1) {
            if (prev_digit >= 5) {
                if (d != 0) continue;   /* 50, 60, 70, 80, 90 always end in 0 */
            } else {
                if (d != 0 && d != 5) continue;   /* 10..45 end in 0 or 5 */
            }
        }
        if (scores[d] > best_sc) {
            second_sc = best_sc;
            best_sc = scores[d];
            best_d = d;
        } else if (scores[d] > second_sc) {
            second_sc = scores[d];
        }
    }

    if (best_d < 0)
        return 0;
    if (nchars == 1) {
        /* Single-digit 5 km/h sign: require high score and clear separation against all other digits */
        if (best_sc < 0.65f || best_sc - glob_second < 0.10f)
            return 0;
    } else {
        if (best_sc < 0.55f || glob_best - best_sc > 0.12f)
            return 0;
        if (second_sc > -8.0f && best_sc - second_sc < 0.04f)
            return 0;
    }
    *out_digit = best_d;
    return (int)(best_sc * 300.0f);
}

/* Verify a candidate sign centered at (cx, cy) with outer radii (rx, ry) and inner white-disc radii (irx, iry),
 * and read its 1-3 digit speed limit */
static int sli_read_circle(const uint8_t* yp, int ystride, const uint8_t* up, const uint8_t* vp, int uvstride,
                           int w, int h, int cx, int cy, int rx, int ry, int irx, int iry, int x_aspect_q8,
                           int* out_conf)
{
    if (cx - rx < 2 || cx + rx >= w - 2 || cy - ry < 2 || cy + ry >= h - 1 ||
        rx > 64 || ry > 64 || irx < 7 || iry < 7 || irx >= rx || iry >= ry)
        return 0;

    /* 1. Verify concentric red ring across 16 angles (r * 0.78..1.00) and non-red outer surround (r * 1.24) */
    int red_hits = 0, outer_red = 0;
    for (int a = 0; a < 16; ++a) {
        int hit = 0;
        for (int rf = 78; rf <= 100 && !hit; rf += 4) {
            const int px = cx + (kSliCos16[a] * rx * rf) / (1024 * 100);
            const int py = cy + (kSliSin16[a] * ry * rf) / (1024 * 100);
            const int yv = yp[py * ystride + px];
            const int uv = up[(py >> 1) * uvstride + (px >> 1)];
            const int vv = vp[(py >> 1) * uvstride + (px >> 1)];
            if (sli_is_red(yv, uv, vv))
                hit = 1;
        }
        red_hits += hit;
        const int ox = cx + (kSliCos16[a] * rx * 124) / (1024 * 100);
        const int oy = cy + (kSliSin16[a] * ry * 124) / (1024 * 100);
        if (ox >= 0 && ox < w && oy >= 0 && oy < h) {
            const int yv = yp[oy * ystride + ox];
            const int uv = up[(oy >> 1) * uvstride + (ox >> 1)];
            const int vv = vp[(oy >> 1) * uvstride + (ox >> 1)];
            if (sli_is_red(yv, uv, vv))
                ++outer_red;
        }
    }
    if (red_hits < 11 || outer_red > 5)
        return 0;

    /* 2. Inspect actual inner disc (<= 0.85 * (irx, iry)): supports both standard white disc + dark digits
     * and night-mode dark disc + bright white digits (e.g. 2GIS CarPlay dark theme). */
    uint16_t hist[256], dark_hist[256];
    memset(hist, 0, sizeof(hist));
    memset(dark_hist, 0, sizeof(dark_hist));
    int total_px = 0, white_px = 0, dark_px = 0, red_in = 0, min_y = 255, max_y = 0;
    for (int y = cy - iry; y <= cy + iry; ++y) {
        const int dy_n = ((y - cy) * 100) / iry;
        for (int x = cx - irx; x <= cx + irx; ++x) {
            const int dx_n = ((x - cx) * 100) / irx;
            if (dx_n * dx_n + dy_n * dy_n > 7225)   /* 85^2 */
                continue;
            ++total_px;
            const int yv = yp[y * ystride + x];
            const int uv = up[(y >> 1) * uvstride + (x >> 1)];
            const int vv = vp[(y >> 1) * uvstride + (x >> 1)];
            if (yv < min_y) min_y = yv;
            if (yv > max_y) max_y = yv;
            if (sli_is_white(yv, uv, vv)) {
                ++white_px;
                ++hist[yv];
            } else if (sli_is_red(yv, uv, vv)) {
                ++red_in;
            } else if (sli_is_dark(yv, uv, vv)) {
                ++dark_px;
                ++dark_hist[yv];
            }
        }
    }
    if (total_px < 25 || red_in * 100 > total_px * 8)
        return 0;

    int dark_mode = 0, bg_ref = 200, fg_ref = min_y, thresh = 128, rim_y_floor = 64;
    if (white_px * 100 >= total_px * 30) {
        const int target = (white_px * 85) / 100;
        int acc = 0;
        for (int v = 0; v < 256; ++v) {
            acc += hist[v];
            if (acc >= target) { bg_ref = v; break; }
        }
        if (bg_ref - min_y < 50)
            return 0;
        fg_ref = min_y;
        thresh = (bg_ref + min_y) / 2;
        rim_y_floor = min_y + (bg_ref - min_y) / 5;
    } else if (dark_px * 100 >= total_px * 30 && white_px * 100 >= total_px * 5) {
        /* Night-mode dark disc with bright white digits (e.g. 2GIS CarPlay) */
        const int target = (dark_px * 15) / 100;
        int acc = 0;
        bg_ref = 20;
        for (int v = 0; v < 256; ++v) {
            acc += dark_hist[v];
            if (acc >= target) { bg_ref = v; break; }
        }
        if (max_y - bg_ref < 55)
            return 0;
        dark_mode = 1;
        fg_ref = max_y;
        thresh = (bg_ref + max_y) / 2;
    } else {
        return 0;
    }

    /* 3. Mask digit ink strictly inside the measured inner ellipse (irx, iry) */
    const int ix0 = cx - irx, ix1 = cx + irx;
    const int dy0 = cy - iry, dy1 = cy + iry;
    const int span_w = ix1 - ix0 + 1, band_h = dy1 - dy0 + 1;
    if (span_w > 128 || band_h > 128 || band_h < 6)
        return 0;

    uint8_t mask[130][130];
    int col_hits[130];
    memset(mask, 0, sizeof(mask));
    memset(col_hits, 0, sizeof(col_hits));

    for (int y = dy0; y <= dy1; ++y) {
        const int dy_n = ((y - cy) * 100) / iry;
        for (int x = ix0; x <= ix1; ++x) {
            const int dx_n = ((x - cx) * 100) / irx;
            const int r2 = dx_n * dx_n + dy_n * dy_n;
            if (r2 > 9216)   /* 96^2: stay inside inner disc */
                continue;
            const int yv = yp[y * ystride + x];
            if (!dark_mode) {
                if (yv >= thresh)
                    continue;
                /* Near the inner boundary, ignore residual red-ring pixels while keeping deep black digit ink */
                if (r2 > 5184) {   /* 72^2 */
                    const int uv = up[(y >> 1) * uvstride + (x >> 1)];
                    const int vv = vp[(y >> 1) * uvstride + (x >> 1)];
                    if (sli_is_red(yv, uv, vv) && yv > rim_y_floor)
                        continue;
                }
            } else {
                if (yv <= thresh)
                    continue;
                const int uv = up[(y >> 1) * uvstride + (x >> 1)];
                const int vv = vp[(y >> 1) * uvstride + (x >> 1)];
                if (!sli_is_white(yv, uv, vv))
                    continue;
            }
            mask[y - dy0][x - ix0] = 1;
            ++col_hits[x - ix0];
        }
    }

    /* 4. Segment horizontal columns into digit boxes, merge '1' serif beak, and split touching pairs */
    int bx0[8], bx1[8], by0[8], by1[8], nbox = 0;
    int in_box = 0;
    for (int i = 0; i <= span_w; ++i) {
        if (col_hits[i] > 0 && !in_box) {
            if (nbox < 8)
                bx0[nbox] = ix0 + i;
            in_box = 1;
        } else if (col_hits[i] == 0 && in_box) {
            in_box = 0;
            if (nbox >= 8)
                break;
            bx1[nbox] = ix0 + i - 1;
            int t0 = dy1, t1 = dy0;
            for (int y = dy0; y <= dy1; ++y)
                for (int xx = bx0[nbox]; xx <= bx1[nbox]; ++xx)
                    if (mask[y - dy0][xx - ix0]) {
                        if (y < t0) t0 = y;
                        if (y > t1) t1 = y;
                    }
            if (t1 >= t0) {
                by0[nbox] = t0;
                by1[nbox] = t1;
                ++nbox;
            }
        }
    }

    const int min_box_h = (iry * 45) / 100 > 5 ? (iry * 45) / 100 : 5;
    int mbox = 0;
    for (int i = 0; i < nbox; ++i) {
        const int hi = by1[i] - by0[i] + 1;
        if (i + 1 < nbox && bx0[i + 1] - bx1[i] <= 2) {
            const int comb_w = bx1[i + 1] - bx0[i] + 1;
            const int hnext = by1[i + 1] - by0[i + 1] + 1;
            const int max_h = hi > hnext ? hi : hnext;
            if (max_h >= 5 && (comb_w * x_aspect_q8) / max_h <= 122) {
                bx0[i + 1] = bx0[i];
                if (by0[i] < by0[i + 1]) by0[i + 1] = by0[i];
                if (by1[i] > by1[i + 1]) by1[i + 1] = by1[i];
                continue;
            }
        }
        if (hi < min_box_h)
            continue;
        bx0[mbox] = bx0[i];
        bx1[mbox] = bx1[i];
        by0[mbox] = by0[i];
        by1[mbox] = by1[i];
        ++mbox;
    }
    nbox = mbox;

    /* Split only genuinely touching digit pairs (must exceed aspect threshold AND have a clear ink valley so single
     * wide digits like '9' or '0' are never split in half) */
    for (int i = 0; i < nbox && nbox < 3; ++i) {
        const int bwi = bx1[i] - bx0[i] + 1, bhi = by1[i] - by0[i] + 1;
        if (bhi < 5 || bwi < 6)
            continue;
        const int asp = (bwi * x_aspect_q8) / bhi;
        int want_split = 0, max_valley_pct = 0;
        if (nbox == 1) {
            if (asp >= 275) {
                want_split = 1;
                max_valley_pct = 40;
            } else if (asp >= 215) {
                /* Condensed touching pair (e.g. Waze 2-digit ~0.85..1.00 aspect): require a deep valley */
                want_split = 1;
                max_valley_pct = 28;
            }
        } else if (nbox == 2) {
            const int other_i = 1 - i;
            const int other_w = bx1[other_i] - bx0[other_i] + 1;
            if (asp >= 245) {
                want_split = 1;
                max_valley_pct = 35;
            } else if (asp >= 205 && bwi * 100 >= other_w * 145) {
                want_split = 1;
                max_valley_pct = 25;
            }
        }
        if (!want_split)
            continue;
        int s0 = bx0[i] + (bwi * 25) / 100;
        int s1 = bx0[i] + (bwi * 75) / 100;
        if (s0 <= bx0[i] + 1) s0 = bx0[i] + 2;
        if (s1 >= bx1[i] - 1) s1 = bx1[i] - 2;
        if (s0 > s1)
            continue;
        int best_x = (s0 + s1) / 2, min_h = 999;
        for (int xx = s0; xx <= s1; ++xx) {
            const int hc = col_hits[xx - ix0];
            if (hc < min_h) {
                min_h = hc;
                best_x = xx;
            }
        }
        int peak_l = 0, peak_r = 0;
        for (int xx = bx0[i]; xx < best_x; ++xx)
            if (col_hits[xx - ix0] > peak_l) peak_l = col_hits[xx - ix0];
        for (int xx = best_x + 1; xx <= bx1[i]; ++xx)
            if (col_hits[xx - ix0] > peak_r) peak_r = col_hits[xx - ix0];
        if (min_h * 100 <= bhi * max_valley_pct && min_h < peak_l && min_h < peak_r) {
            for (int k = nbox; k > i + 1; --k) {
                bx0[k] = bx0[k - 1];
                bx1[k] = bx1[k - 1];
                by0[k] = by0[k - 1];
                by1[k] = by1[k - 1];
            }
            bx0[i + 1] = best_x + 1;
            bx1[i + 1] = bx1[i];
            by0[i + 1] = by0[i];
            by1[i + 1] = by1[i];
            bx1[i] = best_x;
            ++nbox;
        }
    }

    if (nbox < 1 || nbox > 3)
        return 0;

    for (int i = 0; i < nbox; ++i) {
        int t0 = dy1, t1 = dy0;
        for (int y = dy0; y <= dy1; ++y)
            for (int xx = bx0[i]; xx <= bx1[i]; ++xx)
                if (mask[y - dy0][xx - ix0]) {
                    if (y < t0) t0 = y;
                    if (y > t1) t1 = y;
                }
        if (t1 >= t0) {
            by0[i] = t0;
            by1[i] = t1;
        }
    }

    /* 5. Geometry consistency: centered single '5', or aligned equal-height digits for 2-3 digit signs */
    if (nbox == 1) {
        const int h0 = by1[0] - by0[0] + 1;
        const int box_cx = (bx0[0] + bx1[0]) / 2;
        if (h0 * 100 < iry * 60 || abs(box_cx - cx) > irx / 3 + 1)
            return 0;
    } else {
        int hmin = 999, hmax = 0, y0_min = 9999, y0_max = -9999, y1_min = 9999, y1_max = -9999;
        for (int i = 0; i < nbox; ++i) {
            const int hi = by1[i] - by0[i] + 1;
            if (hi < hmin) hmin = hi;
            if (hi > hmax) hmax = hi;
            if (by0[i] < y0_min) y0_min = by0[i];
            if (by0[i] > y0_max) y0_max = by0[i];
            if (by1[i] < y1_min) y1_min = by1[i];
            if (by1[i] > y1_max) y1_max = by1[i];
        }
        const int align_tol = (hmax * 20) / 100 > 2 ? (hmax * 20) / 100 : 2;
        if (hmin * 100 < hmax * 78 || y0_max - y0_min > align_tol || y1_max - y1_min > align_tol)
            return 0;
    }

    int value = 0, score_sum = 0, prev_d = 0;
    for (int i = 0; i < nbox; ++i) {
        int d = 0;
        const int sc = sli_classify_digit(yp, ystride, w, h, bx0[i], by0[i], bx1[i], by1[i],
                                          bg_ref, fg_ref, dark_mode, x_aspect_q8, i, nbox, prev_d, &d);
        if (sc <= 0)
            return 0;
        value = value * 10 + d;
        prev_d = d;
        score_sum += sc;
    }
    if (!sli_is_valid_speed(value))
        return 0;
    *out_conf = (score_sum / nbox) + red_hits * 2;
    return value;
}

/* Waze's report card ("Still there" / "Not there"): its vivid blue button (Y 109, U 200, V 60) is a clean
 * horizontal rectangle in the left half (past the CarPlay/AA dock), with consistent left/right edges across >= 10
 * sampled rows (20 px) and bounded on the right — avoiding false positives on blue map roads/water/2GIS parking polygons. */
static int sli_detect_card(const uint8_t* yp, int ystride, const uint8_t* up, const uint8_t* vp, int uvstride, int w, int h)
{
    const int min_x = (w * 13) / 100;
    const int max_x = w / 2;
    const int min_w = w / 5;
    int rows = 0, ref_x0 = -1, ref_x1 = -1;
    for (int y = h * 3 / 10; y < h - 4; y += 2) {
        int run = 0, best = 0, bx0 = 0, bx1 = 0, cur_x0 = min_x;
        for (int x = min_x; x < max_x; x += 2) {
            const int yv = yp[y * ystride + x], uv = up[(y >> 1) * uvstride + (x >> 1)], vv = vp[(y >> 1) * uvstride + (x >> 1)];
            if (yv >= 60 && yv <= 165 && uv >= 184 && vv <= 88) {
                if (run == 0) cur_x0 = x;
                run += 2;
                if (run > best) { best = run; bx0 = cur_x0; bx1 = x; }
            } else
                run = 0;
        }
        if (best >= min_w && bx1 < max_x - 6) {
            if (ref_x0 < 0) { ref_x0 = bx0; ref_x1 = bx1; rows = 1; }
            else if (abs(bx0 - ref_x0) <= 10 && abs(bx1 - ref_x1) <= 10) ++rows;
        }
    }
    return rows >= 10;   /* every other row: 20 rows */
}

/* Check for a vivid Waze camera / hazard orange-amber circular alert badge in the top-left alert banner area.
 * Starts past the CarPlay / Android Auto left dock/status sidebar (x >= 13% of width) and requires a compact
 * dense 54x54 px badge cluster (>= 68 hits inside one 18x18 3px-stepped window) so small 20 px 2GIS map POI pins
 * (e.g. orange Home icon) and thin orange traffic lines never sum together into a false camera alert. */
static int sli_detect_alert(const uint8_t* yp, int ystride, const uint8_t* up, const uint8_t* vp, int uvstride,
                            int w, int h, int sign_cx, int sign_cy, int sign_ry)
{
    const int min_x = (w * 13) / 100;
    const int max_x = (w * 42) / 100, max_y = h < 165 ? h - 8 : 165;
    enum { MAX_GW = 160, MAX_GH = 56, WIN = 18 };
    const int gw = (max_x - min_x + 2) / 3;
    const int gh = (max_y - 18 + 2) / 3;
    if (gw <= 0 || gh <= 0 || gw > MAX_GW || gh > MAX_GH)
        return 0;
    uint8_t hit[MAX_GH][MAX_GW];
    int total = 0;
    for (int gy = 0; gy < gh; ++gy) {
        const int y = 18 + gy * 3;
        for (int gx = 0; gx < gw; ++gx) {
            const int x = min_x + gx * 3;
            uint8_t on = 0;
            if (!(sign_ry > 0 && abs(x - sign_cx) <= sign_ry + 10 && abs(y - sign_cy) <= sign_ry + 10)) {
                const int yv = yp[y * ystride + x];
                const int uv = up[(y >> 1) * uvstride + (x >> 1)];
                const int vv = vp[(y >> 1) * uvstride + (x >> 1)];
                if (yv >= 120 && yv <= 220 && vv >= 162 && uv <= 88 && (vv - uv) >= 78) {
                    on = 1;
                    ++total;
                }
            }
            hit[gy][gx] = on;
        }
    }
    if (total < 68 || total > 280)
        return 0;
    int best = 0;
    const int wy_lim = gh > WIN ? gh - WIN : 0;
    const int wx_lim = gw > WIN ? gw - WIN : 0;
    for (int y0 = 0; y0 <= wy_lim; y0 += 2) {
        const int y1 = y0 + WIN < gh ? y0 + WIN : gh;
        for (int x0 = 0; x0 <= wx_lim; x0 += 2) {
            const int x1 = x0 + WIN < gw ? x0 + WIN : gw;
            int cnt = 0;
            for (int yy = y0; yy < y1; ++yy)
                for (int xx = x0; xx < x1; ++xx)
                    cnt += hit[yy][xx];
            if (cnt > best) best = cnt;
        }
    }
    return (best >= 68 && best <= 230) ? 1 : 0;
}

/* 2GIS CarPlay speed camera badge detector:
 * When approaching a speed camera, 2GIS draws a high-contrast monochrome camera glyph (camera body + lens + radar
 * waves) centered directly on the bottom rim of the circular speedometer located to the bottom-left of the speed
 * limit sign (sign_cx, sign_cy, sign_ry). Locked to the detected speed sign geometry so Waze/Maps never trigger it.
 * Also sets *out_is_2gis = 1 whenever the 2GIS top-right speedometer widget is confirmed, so Waze-specific orange/blue
 * alert detectors (sli_detect_alert / sli_detect_card) are suppressed in 2GIS (eliminating false alerts on 2GIS
 * orange Home/Work map pins, orange/red traffic jam roads, and blue parking zones). */
static int sli_detect_2gis_camera(const uint8_t* yp, int ystride, int w, int h,
                                  int sign_cx, int sign_cy, int sign_ry, int x_aspect_q8, int* out_is_2gis)
{
    if (out_is_2gis) *out_is_2gis = 0;
    if (sign_ry < 13 || sign_ry > 42 || sign_cx < (w * 35) / 100)
        return 0;
    const int rx = (sign_ry * 256) / x_aspect_q8;
    /* 2GIS speedometer center relative to speed limit sign: ~1.45*rx left, ~1.15*ry down, radius ~1.38*ry */
    const int mx = sign_cx - (rx * 145) / 100;
    const int my = sign_cy + (sign_ry * 115) / 100;
    const int mr = (sign_ry * 138) / 100;
    const int cam_y = my + mr;
    if (mx - mr < 6 || mx + mr >= w - 6 || my - mr < 4 || cam_y + (sign_ry / 2) >= h - 4)
        return 0;

    /* Verify a 2GIS speedometer disc exists at (mx, my): sample 8 perimeter points around radius 0.70*mr (avoiding
     * the center where 2-digit speeds sit); day mode is bright white (Y >= 185), night mode dark charcoal (Y <= 65). */
    int bright = 0, dark = 0;
    static const int off8[8][2] = {{-1, 0}, {1, 0}, {0, -1}, {-1, -1}, {1, -1}, {-1, 1}, {1, 1}, {0, 1}};
    for (int i = 0; i < 8; ++i) {
        const int sx = mx + (off8[i][0] * mr * 70) / 100;
        const int sy = my + (off8[i][1] * mr * 70) / 100;
        const int yv = yp[sy * ystride + sx];
        if (yv >= 185) ++bright;
        else if (yv <= 65) ++dark;
    }
    if (bright < 5 && dark < 5)
        return 0;
    const int is_dark_ui = (dark >= 5);

    /* Confirm the speedometer's circular boundary exists around radius mr-3..mr+5:
     * day mode needs >= 2 of 3 non-camera sides with a rim/drop-shadow (Y <= 232); night mode on a dark map has a
     * subtle charcoal border (Y >= 40) so >= 1 side suffices to confirm 2GIS and suppress Waze's orange pin alerts. */
    int rim_sides = 0;
    static const int rim3[3][2] = {{-1, 0}, {1, 0}, {0, -1}};
    for (int i = 0; i < 3; ++i) {
        int found = 0;
        for (int dr = -3; dr <= 5 && !found; ++dr) {
            const int sx = mx + rim3[i][0] * (mr + dr);
            const int sy = my + rim3[i][1] * (mr + dr);
            if (sx < 0 || sx >= w || sy < 0 || sy >= h) continue;
            const int yv = yp[sy * ystride + sx];
            if (is_dark_ui ? (yv >= 40) : (yv <= 232))
                found = 1;
        }
        rim_sides += found;
    }
    if (rim_sides < (is_dark_ui ? 1 : 2))
        return 0;
    if (out_is_2gis) *out_is_2gis = 1;

    /* Inspect the camera badge box on the bottom rim of the speedometer: (mx +- 0.38*rx, cam_y +- 0.48*ry).
     * Without a camera, the rim is clean (0-1% ink, 0-1 edges); with the 2GIS camera icon + lens + radar arcs,
     * contrast is strong (hi - lo >= 110), ink >= 6% (CarPlay Dashboard day/night icons are ~10-20%), and >= 4
     * vertical + >= 3 horizontal transitions across the icon band. */
    const int bw = (rx * 38) / 100 > 6 ? (rx * 38) / 100 : 6;
    const int bh = (sign_ry * 48) / 100 > 7 ? (sign_ry * 48) / 100 : 7;
    int ymin = 255, ymax = 0, ink = 0, total = 0;
    for (int y = cam_y - bh; y <= cam_y + bh; ++y) {
        for (int x = mx - bw; x <= mx + bw; ++x) {
            const int yv = yp[y * ystride + x];
            if (yv < ymin) ymin = yv;
            if (yv > ymax) ymax = yv;
            if (is_dark_ui ? (yv >= 145) : (yv <= 95))
                ++ink;
            ++total;
        }
    }
    if (ymax - ymin < 110 || total <= 0 || ink * 100 < total * 6 || ink * 100 > total * 68)
        return 0;
    const int mid = (ymin + ymax) / 2;
    int v_edges = 0, h_edges = 0;
    for (int dx = -4; dx <= 4; dx += 2) {
        int prev = yp[(cam_y - bh) * ystride + (mx + dx)] > mid;
        int e = 0;
        for (int y = cam_y - bh + 1; y <= cam_y + bh; ++y) {
            const int cur = yp[y * ystride + (mx + dx)] > mid;
            if (cur != prev) { ++e; prev = cur; }
        }
        if (e > v_edges) v_edges = e;
    }
    for (int dy = -(bh / 2); dy <= (bh / 2); dy += 2) {
        int prev = yp[(cam_y + dy) * ystride + (mx - bw)] > mid;
        int e = 0;
        for (int x = mx - bw + 1; x <= mx + bw; ++x) {
            const int cur = yp[(cam_y + dy) * ystride + x] > mid;
            if (cur != prev) { ++e; prev = cur; }
        }
        if (e > h_edges) h_edges = e;
    }
    return (v_edges >= 4 && h_edges >= 3) ? 1 : 0;
}

/* Waze's speeding pulse (CarPlay, car 2026-12-18): for 2..3 s after the limit drops under the speed, the sign grows over
 * the speed gauge as a filled red disc with the new limit in white, then shrinks back into the usual sign. Read here so
 * the new limit counts at once: a disc of red with white only for its digits, 36..200 px high, about as wide; frames
 * of the cross-fade (the old sign, the new one and the gauge see-through) are no pure red and white, and give 0.
 * Its digits go into a patch inverted to the usual sign's (dark on white) for sli_classify_digit. */
#define SLI_RED(X, Y) sli_is_red(yp[(Y) * ystride + (X)], up[((Y) >> 1) * uvstride + ((X) >> 1)], vp[((Y) >> 1) * uvstride + ((X) >> 1)])
#define SLI_WHITE(X, Y) sli_is_white(yp[(Y) * ystride + (X)], up[((Y) >> 1) * uvstride + ((X) >> 1)], vp[((Y) >> 1) * uvstride + ((X) >> 1)])
/* where the sign and the pulse are looked for, in percent of the picture: from sli_x0_pct of its width on, down to
 * sli_y1_pct of its height. Waze on CarPlay, the only one read since the AltScreen (sn_waze_guiding: its card in
 * nav.state), draws its sign in the top half: top right beside its speedometer on the map (x 1059, y 47 of 1280 x 480,
 * the owner's screenshot 2026-12-19), elsewhere on CarPlay's home screen (owner): the top half, all its width. The
 * whole picture was searched, and red with white digits low on the map read as a limit (car log 2026-12-19: 90 read
 * as 50 and 5 just after recalculations, the map moving) */
static int sli_x0_pct = 0, sli_y1_pct = 50;

static int sli_read_pulse(const uint8_t* yp, int ystride, const uint8_t* up, const uint8_t* vp, int uvstride, int w, int h,
                          int x_aspect_q8, int* out_conf)
{
    /* the window the disc is filled in: from the red pixel found first (within 3 px of the disc's top, the scan's row
     * step, and up to 0.25 r off its middle there) 132 px to each side and 208 down, so a disc 200 high and as wide
     * fits (a window centred on that pixel, 105 down, cut every disc over about 105 high: drawn discs, host test) */
    enum { WX = 264, WY = 216, WUP = 8 };
    static uint8_t patch[WX * WY], seen[WX * WY];
    static int q[WX * WY];   /* positions up to 57 024: an int (a short wrapped past 32 767) */
    int done[32][4], ndone = 0;
    /* Keep Waze's filled-red overspeed pulse scan capped to the top half (<= 50%) so bottom-half red traffic
     * banners/pills (e.g. CarPlay AMap) cannot false-trigger it while standard red-ring signs scan down to 96%. */
    const int pulse_y1_pct = sli_y1_pct < 50 ? sli_y1_pct : 50;
    const int py1 = h * pulse_y1_pct / 100 < h - 40 ? h * pulse_y1_pct / 100 : h - 40, px0 = w * sli_x0_pct / 100 > 8 ? w * sli_x0_pct / 100 : 8;
    for (int y = 6; y < py1; y += 3)
        for (int x = px0; x < w - 8; x += 4) {
            if (!SLI_RED(x, y) || SLI_RED(x, y - 3))
                continue;
            int skip = 0, run = 0;   /* a disc's top: red at least 12 px down (map lines and pins are thinner) */
            while (run < 12 && y + run < h && SLI_RED(x, y + run))
                ++run;
            if (run < 12)
                continue;
            for (int k = 0; k < ndone && !skip; ++k)
                skip = x >= done[k][0] && x <= done[k][2] && y >= done[k][1] && y <= done[k][3];
            if (skip)
                continue;
            /* the disc: the red connected to this pixel (4-neighbours, its digits holes in it), in the window */
            const int wx0 = x - WX / 2 < 0 ? 0 : x - WX / 2, wy0 = y - WUP < 0 ? 0 : y - WUP;
            const int ww_ = wx0 + WX > w ? w - wx0 : WX, wh_ = wy0 + WY > h ? h - wy0 : WY;
            memset(seen, 0, sizeof(seen));
            int n = 0, head = 0, area = 0, bx0 = x, bx1 = x, by0 = y, by1 = y, open = 0;
            seen[(y - wy0) * WX + (x - wx0)] = 1;
            q[n++] = (y - wy0) * WX + (x - wx0);
            while (head < n) {
                const int pq = q[head++], qx = pq % WX, qy = pq / WX, ax = wx0 + qx, ay = wy0 + qy;
                ++area;
                if (ax < bx0) bx0 = ax;
                if (ax > bx1) bx1 = ax;
                if (ay < by0) by0 = ay;
                if (ay > by1) by1 = ay;
                static const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
                for (int d = 0; d < 4; ++d) {
                    const int nx = qx + dx[d], ny = qy + dy[d];
                    if (nx < 0 || ny < 0 || nx >= ww_ || ny >= wh_) {
                        open = 1;   /* at the window's edge: bigger than a disc, or off the picture */
                        continue;
                    }
                    if (seen[ny * WX + nx] || !SLI_RED(wx0 + nx, wy0 + ny))
                        continue;
                    seen[ny * WX + nx] = 1;
                    q[n++] = ny * WX + nx;
                }
            }
            if (ndone < 32) {
                done[ndone][0] = bx0;
                done[ndone][1] = by0;
                done[ndone][2] = bx1;
                done[ndone][3] = by1;
                ++ndone;
            }
            const int hh = by1 - by0 + 1, ww = bx1 - bx0 + 1, exp_w = hh * 256 / x_aspect_q8;
#ifdef SLI_TRACE
            fprintf(stderr, "pulse: red from %d,%d: box %d..%d x %d..%d area %d%s\n", x, y, bx0, bx1, by0, by1, area,
                    open ? " open" : "");
#endif
            /* a disc 36..200 high, as wide, red over most of it (its digits are holes: 0.45..0.85 of the circle's area) */
            if (open || hh < 36 || hh > 200 || abs(ww - exp_w) * 6 > exp_w ||
                area * 400 < ww * hh * 314 * 45 / 100 || area * 400 > ww * hh * 314 * 90 / 100)
                continue;
            const int cx = (bx0 + bx1) / 2, cy = (by0 + by1) / 2, r = hh / 2;
            /* pure: inside 0.9 r every pixel red or white (the cross-fade's mix is neither) */
            int red = 0, wh = 0, other = 0;
            for (int yy = cy - r * 9 / 10; yy <= cy + r * 9 / 10; yy += 2)
                for (int xx = cx - ww * 9 / 20; xx <= cx + ww * 9 / 20; xx += 2) {
                    const int ddx = (xx - cx) * 2 * r / ww, ddy = yy - cy;
                    if (ddx * ddx + ddy * ddy > r * r * 81 / 100)
                        continue;
                    if (SLI_RED(xx, yy)) ++red;
                    else if (SLI_WHITE(xx, yy)) ++wh;
                    else ++other;
                }
#ifdef SLI_TRACE
            fprintf(stderr, "pulse:   red %d white %d other %d\n", red, wh, other);
#endif
            /* 1 in 10 neither: a small disc's digits have antialiased edges, and 4:2:0 chroma mixes red into them (6 % at
             * 49 px high, drawn: host test); the cross-fade mixes far more */
            if (other * 10 > red + wh + other || red < wh * 2 || wh * 30 < red)
                continue;
            /* the digits: white inside the disc's red (|dx| < 0.72 r, |dy| < 0.6 r), inverted into the patch */
            const int px0 = bx0, py0 = by0, pw = ww, ph = hh;
            for (int yy = 0; yy < ph; ++yy)
                for (int xx = 0; xx < pw; ++xx)
                    patch[yy * pw + xx] = SLI_WHITE(px0 + xx, py0 + yy) && abs(py0 + yy - cy) * 10 < r * 6 &&
                                                  abs(px0 + xx - cx) * 100 * 2 < ww * 72
                                              ? 0 : 255;
            int dbx0[3], dbx1[3], dby0[3], dby1[3], nbox = 0, in = 0, start = 0;
            for (int xx = 0; xx <= pw && nbox <= 3; ++xx) {
                int on = 0;
                for (int yy = 0; xx < pw && yy < ph && !on; ++yy)
                    on = patch[yy * pw + xx] == 0;
                if (on && !in) {
                    start = xx;
                    in = 1;
                } else if (!on && in) {
                    in = 0;
                    if (nbox == 3) {
                        nbox = 4;
                        break;
                    }
                    dbx0[nbox] = start;
                    dbx1[nbox] = xx - 1;
                    dby0[nbox] = ph;
                    dby1[nbox] = -1;
                    for (int yy = 0; yy < ph; ++yy)
                        for (int k = start; k < xx; ++k)
                            if (!patch[yy * pw + k]) {
                                if (yy < dby0[nbox]) dby0[nbox] = yy;
                                if (yy > dby1[nbox]) dby1[nbox] = yy;
                            }
                    ++nbox;
                }
            }
#ifdef SLI_TRACE
            fprintf(stderr, "pulse:   %d digits\n", nbox);
#endif
            if (nbox < 1 || nbox > 3)
                continue;
            int value = 0, sum = 0, prev = 0;
            for (int k = 0; k < nbox && value >= 0; ++k) {
                int d = 0;
                if (dby1[k] - dby0[k] + 1 < r / 3) {
                    value = -1;
                    break;
                }
                const int sc = sli_classify_digit(patch, pw, pw, ph, dbx0[k], dby0[k], dbx1[k], dby1[k], 255, 0, 0,
                                                  x_aspect_q8, k, nbox, prev, &d);
#ifdef SLI_TRACE
                fprintf(stderr, "pulse:   digit %d box %d..%d x %d..%d of %dx%d -> %d (score %d)\n", k, dbx0[k], dbx1[k],
                        dby0[k], dby1[k], pw, ph, d, sc);
#endif
                if (sc <= 0) {
                    value = -1;
                    break;
                }
                value = value * 10 + d;
                prev = d;
                sum += sc;
            }
            if (value > 0 && sli_is_valid_speed(value)) {
                *out_conf = sum / nbox;
                return value;
            }
        }
    return 0;
}
#undef SLI_RED
#undef SLI_WHITE

/* Analyze a YUV 4:2:0 frame with explicit horizontal pixel aspect ratio x_aspect_q8 (256 = 1:1 square pixels,
 * as on all CarPlay resolutions including 1280x480 and 800x480 split800; 410 = 1.6x anamorphic Android Auto) */
/* 1: the last read's limit was Waze's pulse (the new limit, pulsing as it changes): sli_track shows the alert with it
 * when sli_overspeed_alert is enabled (no hud-hide-overspeed flag) */
static int sli_pulse_read;
static int sli_overspeed_alert = 1;

static int sli_analyze_yuv_aspect(const uint8_t* yp, int ystride, const uint8_t* up, const uint8_t* vp, int uvstride,
                                  int w, int h, int x_aspect_q8, int* out_alert)
{
    *out_alert = 0;
    sli_pulse_read = 0;
    if (w < 400 || h < 240)
        return 0;
    if (x_aspect_q8 <= 0)
        x_aspect_q8 = 256;
    const int act_h = h > 480 ? 480 : h;

    int best_speed = 0, best_conf = 0, best_cx = 0, best_cy = 0, best_ry = 0;
    int tried[32][4], ntried = 0;
    const int y_min = 24, y_max = act_h * sli_y1_pct / 100 < act_h - 8 ? act_h * sli_y1_pct / 100 : act_h - 8;
    const int x_min = w * sli_x0_pct / 100 > 12 ? w * sli_x0_pct / 100 : 12, x_max = w - 12;

    for (int y = y_min; y < y_max; y += 2) {
        for (int x = x_min; x < x_max; x += 3) {
            const int yv = yp[y * ystride + x];
            const int uv = up[(y >> 1) * uvstride + (x >> 1)];
            const int vv = vp[(y >> 1) * uvstride + (x >> 1)];
            if (!sli_is_red(yv, uv, vv))
                continue;
            if (y >= 6) {
                const int ya = y - 5;
                if (sli_is_red(yp[ya * ystride + x], up[(ya >> 1) * uvstride + (x >> 1)], vp[(ya >> 1) * uvstride + (x >> 1)]))
                    continue;
            }
            int y_top = y;
            while (y_top > 4 && sli_is_red(yp[(y_top - 1) * ystride + x],
                                           up[((y_top - 1) >> 1) * uvstride + (x >> 1)],
                                           vp[((y_top - 1) >> 1) * uvstride + (x >> 1)]))
                --y_top;
            int y_in = y_top;
            while (y_in < act_h - 10 && y_in - y_top <= 13 &&
                   sli_is_red(yp[y_in * ystride + x], up[(y_in >> 1) * uvstride + (x >> 1)], vp[(y_in >> 1) * uvstride + (x >> 1)]))
                ++y_in;
            const int rim = y_in - y_top;
            if (rim < 1 || rim > 12)
                continue;
            if (y_in + 3 >= act_h)
                continue;
            const int iy_in = yp[(y_in + 2) * ystride + x];
            const int iu_in = up[((y_in + 2) >> 1) * uvstride + (x >> 1)];
            const int iv_in = vp[((y_in + 2) >> 1) * uvstride + (x >> 1)];
            if (!sli_is_white(iy_in, iu_in, iv_in) && !sli_is_dark(iy_in, iu_in, iv_in))
                continue;
            int y_bot_in = -1;
            for (int yy = y_in + 10; yy < act_h - 1 && yy - y_top <= 92; ++yy) {
                if (sli_is_red(yp[yy * ystride + x], up[(yy >> 1) * uvstride + (x >> 1)], vp[(yy >> 1) * uvstride + (x >> 1)])) {
                    y_bot_in = yy;
                    break;
                }
            }
            if (y_bot_in < 0)
                continue;
            int y_bot = y_bot_in;
            while (y_bot + 1 < act_h && y_bot - y_bot_in <= 13 &&
                   sli_is_red(yp[(y_bot + 1) * ystride + x],
                              up[((y_bot + 1) >> 1) * uvstride + (x >> 1)],
                              vp[((y_bot + 1) >> 1) * uvstride + (x >> 1)]))
                ++y_bot;
            const int ry0 = (y_bot - y_top) / 2;
            if (ry0 < 11 || ry0 > 46)
                continue;
            const int cy0 = y_top + ry0;

            /* Measure horizontal outer (rx) and inner white-disc (irx) radii along cy0 */
            int xl = x, xr = x;
            const int max_rx = (ry0 * 256) / x_aspect_q8 + 14;
            while (xl > 4 && x - xl <= max_rx &&
                   !sli_is_red(yp[cy0 * ystride + xl], up[(cy0 >> 1) * uvstride + (xl >> 1)], vp[(cy0 >> 1) * uvstride + (xl >> 1)]))
                --xl;
            while (xr + 1 < w - 4 && xr - x <= max_rx &&
                   !sli_is_red(yp[cy0 * ystride + xr], up[(cy0 >> 1) * uvstride + (xr >> 1)], vp[(cy0 >> 1) * uvstride + (xr >> 1)]))
                ++xr;
            if (!sli_is_red(yp[cy0 * ystride + xl], up[(cy0 >> 1) * uvstride + (xl >> 1)], vp[(cy0 >> 1) * uvstride + (xl >> 1)]) ||
                !sli_is_red(yp[cy0 * ystride + xr], up[(cy0 >> 1) * uvstride + (xr >> 1)], vp[(cy0 >> 1) * uvstride + (xr >> 1)]))
                continue;
            const int xl_in = xl, xr_in = xr;
            while (xl > 4 && x - xl <= max_rx + 12 &&
                   sli_is_red(yp[cy0 * ystride + (xl - 1)], up[(cy0 >> 1) * uvstride + ((xl - 1) >> 1)], vp[(cy0 >> 1) * uvstride + ((xl - 1) >> 1)]))
                --xl;
            while (xr + 1 < w - 4 && xr - x <= max_rx + 12 &&
                   sli_is_red(yp[cy0 * ystride + (xr + 1)], up[(cy0 >> 1) * uvstride + ((xr + 1) >> 1)], vp[(cy0 >> 1) * uvstride + ((xr + 1) >> 1)]))
                ++xr;
            const int cx = (xl + xr) / 2;
            const int rx = (xr - xl) / 2;
            const int irx = (xr_in - xl_in) / 2;

            /* Re-center vertical outer (ry) and inner white-disc (iry) radii along cx so off-center chords do not
             * shrink the vertical digit band */
            int yt2 = cy0, yb2 = cy0;
            const int max_ry = (rx * x_aspect_q8) / 256 + 14;
            while (yt2 > 4 && cy0 - yt2 <= max_ry &&
                   !sli_is_red(yp[yt2 * ystride + cx], up[(yt2 >> 1) * uvstride + (cx >> 1)], vp[(yt2 >> 1) * uvstride + (cx >> 1)]))
                --yt2;
            while (yb2 + 1 < act_h - 4 && yb2 - cy0 <= max_ry &&
                   !sli_is_red(yp[yb2 * ystride + cx], up[(yb2 >> 1) * uvstride + (cx >> 1)], vp[(yb2 >> 1) * uvstride + (cx >> 1)]))
                ++yb2;
            if (!sli_is_red(yp[yt2 * ystride + cx], up[(yt2 >> 1) * uvstride + (cx >> 1)], vp[(yt2 >> 1) * uvstride + (cx >> 1)]) ||
                !sli_is_red(yp[yb2 * ystride + cx], up[(yb2 >> 1) * uvstride + (cx >> 1)], vp[(yb2 >> 1) * uvstride + (cx >> 1)]))
                continue;
            const int yt_in = yt2, yb_in = yb2;
            while (yt2 > 4 && cy0 - yt2 <= max_ry + 12 &&
                   sli_is_red(yp[(yt2 - 1) * ystride + cx], up[((yt2 - 1) >> 1) * uvstride + (cx >> 1)], vp[((yt2 - 1) >> 1) * uvstride + (cx >> 1)]))
                --yt2;
            while (yb2 + 1 < act_h - 4 && yb2 - cy0 <= max_ry + 12 &&
                   sli_is_red(yp[(yb2 + 1) * ystride + cx], up[((yb2 + 1) >> 1) * uvstride + (cx >> 1)], vp[((yb2 + 1) >> 1) * uvstride + (cx >> 1)]))
                ++yb2;
            const int cy = (yt2 + yb2) / 2;
            const int ry = (yb2 - yt2) / 2;
            const int iry = (yb_in - yt_in) / 2;

            const int exp_rx = (ry * 256) / x_aspect_q8;
            if (rx < 9 || ry < 11 || ry > 46 || irx < 7 || iry < 7 || abs(rx - exp_rx) > (exp_rx * 25) / 100 + 3)
                continue;

            int dup = 0;
            for (int k = 0; k < ntried; ++k) {
                if (abs(cx - tried[k][0]) <= 3 && abs(cy - tried[k][1]) <= 3 &&
                    abs(rx - tried[k][2]) <= 2 && abs(ry - tried[k][3]) <= 2) {
                    dup = 1;
                    break;
                }
            }
            if (dup)
                continue;
            if (ntried < 32) {
                tried[ntried][0] = cx;
                tried[ntried][1] = cy;
                tried[ntried][2] = rx;
                tried[ntried][3] = ry;
                ++ntried;
            }

            int conf = 0;
            const int sp = sli_read_circle(yp, ystride, up, vp, uvstride, w, act_h, cx, cy, rx, ry, irx, iry,
                                           x_aspect_q8, &conf);
            if (sp > 0 && conf > best_conf) {
                best_speed = sp;
                best_conf = conf;
                best_cx = cx;
                best_cy = cy;
                best_ry = ry;
            }
        }
    }
    if (!best_speed) {   /* none of the usual sign: Waze's speeding pulse */
        int conf = 0;
        best_speed = sli_read_pulse(yp, ystride, up, vp, uvstride, w, act_h, x_aspect_q8, &conf);
        sli_pulse_read = best_speed > 0;
    }
    static int sli_2gis_hold = 0;
    int is_2gis = 0;
    const int cam_2gis = (best_speed > 0 && !sli_pulse_read)
                             ? sli_detect_2gis_camera(yp, ystride, w, act_h, best_cx, best_cy, best_ry, x_aspect_q8, &is_2gis)
                             : 0;
    if (is_2gis)
        sli_2gis_hold = 120;  /* ~60 s bridge across side streets / transient speed-sign occlusion */
    else if (sli_2gis_hold > 0)
        --sli_2gis_hold;
    if (is_2gis || sli_2gis_hold > 0) {
        /* 2GIS UI active: rely strictly on the 2GIS speedometer camera badge; never fire Waze orange/blue map detectors */
        *out_alert = cam_2gis;
    } else {
        *out_alert = sli_detect_alert(yp, ystride, up, vp, uvstride, w, act_h, best_cx, best_cy, best_ry) ||
                     sli_detect_card(yp, ystride, up, vp, uvstride, w, act_h);
    }
    return best_speed;
}

static inline int sli_analyze_yuv(const uint8_t* yp, int ystride, const uint8_t* up, const uint8_t* vp, int uvstride,
                                  int w, int h, int* out_alert)
{
    return sli_analyze_yuv_aspect(yp, ystride, up, vp, uvstride, w, h, 256, out_alert);
}

static void sli_write_state(int limit, int alert)
{
    if (limit <= 0 && alert <= 0) {
        unlink(SLI_OUT_FILE);
        return;
    }
    char buf[96];
    const int n = snprintf(buf, sizeof(buf), "limit=%d\nalert=%d\n", limit, alert);
    if (n <= 0)
        return;
    const int fd = open(SLI_TMP_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        if (write(fd, buf, (size_t)n) == n) {
            close(fd);
            rename(SLI_TMP_FILE, SLI_OUT_FILE);
        } else {
            close(fd);
            unlink(SLI_TMP_FILE);
        }
    }
}

/* what nbt_cluster is given, from each read: a new limit counts once read twice in a row with no other limit between
 * (even when none is shown yet, so a single bad frame never latches for 9-12 s), and stays 9 s after it was last read
 * (a single read with none shown is forgotten after 9 s too: the reader looks every 150 ms while it waits for the second);
 * the alert as read, and for 4 s after a read of Waze's pulse (owner 2026-12-19: so the driver notices the new limit; the
 * hold bridges the reads, 500 ms apart, that catch the pulse between its beats). Written at every read (nbt_cluster
 * takes the file for 12 s), logged only on a change. sli_track's state is the reader thread's; zeroed when the sign is
 * turned off. */
static struct {
    int limit, alert, cand, hits;
    long long seen, pulse_until;
} g_sli;

static void sli_track(int speed, int alert, long long now)
{
    const int limit = g_sli.limit, was = g_sli.alert;
    if (speed > 0) {
        if (speed == g_sli.limit) {
            g_sli.seen = now;
            g_sli.cand = speed;
            g_sli.hits = 2;
        } else if (speed == g_sli.cand) {
            ++g_sli.hits;
            if (g_sli.hits >= 2) {
                g_sli.limit = speed;
                g_sli.seen = now;
            }
        } else {
            g_sli.cand = speed;
            g_sli.hits = 1;
            if (!g_sli.limit)
                g_sli.seen = now;
        }
    } else if (now - g_sli.seen > 9000)
        g_sli.limit = g_sli.cand = g_sli.hits = 0;
    if (speed > 0 && sli_pulse_read && sli_overspeed_alert)
        g_sli.pulse_until = now + 4000;
    else if (!sli_overspeed_alert)
        g_sli.pulse_until = 0;
    g_sli.alert = alert > 0 || now < g_sli.pulse_until;
    sli_write_state(g_sli.limit, g_sli.alert);
    if (g_sli.limit != limit || g_sli.alert != was)
        say("speed limit sign: %d km/h, alert %d", g_sli.limit, g_sli.alert);
}

#endif
