/* nbt_sli.h: Zero-lag background Waze / Google Maps Speed Limit & Alert detector for BMW HUD / cluster.
 *
 * Runs in a detached lower-priority (~1 Hz) background thread so the main H.264 decode, libnmsdk display,
 * and iDrive threads never stall.
 * - In hardware decode mode (--hw, VDPAU), tracks SPS/PPS and decodes reference frames in a background FFmpeg
 *   context with loop-filter disabled, analyzing ~1 frame/sec.
 * - In software decode mode (--sw), copies the top YUV420 planes directly at ~1.1 s intervals.
 * Detects European red-ring + white-disc speed limit signs (5..130 km/h) and Waze camera/police/hazard alert badges,
 * writing /fs/ram3/nbt-aa-speedlimit atomically for nbt_cluster.
 */
#ifndef NBT_SLI_H
#define NBT_SLI_H

#define SLI_OUT_FILE "/fs/ram3/nbt-aa-speedlimit"
#define SLI_TMP_FILE "/fs/ram3/nbt-aa-speedlimit.new"
#define SLI_OFF_FLAG RT_DIR "/hud-speed-off"
#define SLI_MAX_PKT (256 * 1024)
#define SLI_RING_SLOTS 96
#define SLI_RING_BYTES (1536 * 1024)
#define SLI_MAX_W 1280
#define SLI_MAX_H 544

static struct {
    pthread_mutex_t lock;
    pthread_cond_t cond;
    int thread_up;
    int au_has_idr;
    long long last_submit_ms;
    uint8_t sps[512];
    size_t sps_len;
    uint8_t pps[512];
    size_t pps_len;

    /* fast non-blocking H.264 stream ring for --hw mode + YUV mailbox for --sw mode */
    int ring_head, ring_tail, ring_count, ring_need_idr, flush_dec;
    size_t ring_write_off;
    size_t slot_off[SLI_RING_SLOTS];
    size_t slot_len[SLI_RING_SLOTS];
    uint8_t ring_buf[SLI_RING_BYTES];

    int job_type;   /* 2 = YUV420 frame ready */
    int yuv_w, yuv_h;
    uint8_t y_buf[SLI_MAX_W * SLI_MAX_H];
    uint8_t u_buf[(SLI_MAX_W / 2) * (SLI_MAX_H / 2)];
    uint8_t v_buf[(SLI_MAX_W / 2) * (SLI_MAX_H / 2)];
} g_sli = {
    PTHREAD_MUTEX_INITIALIZER, PTHREAD_COND_INITIALIZER, 0, 0, 0,
    {0}, 0, {0}, 0,
    0, 0, 0, 1, 0, 0, {0}, {0}, {0},
    0, 0, 0, {0}, {0}, {0}
};

/* 16-angle unit circle scaled by 1024 */
static const int kSliCos16[16] = {
    1024, 946, 724, 392, 0, -392, -724, -946, -1024, -946, -724, -392, 0, 392, 724, 946
};
static const int kSliSin16[16] = {
    0, 392, 724, 946, 1024, 946, 724, 392, 0, -392, -724, -946, -1024, -946, -724, -392
};

/* Normalized 8x12 anti-aliased ink templates (mean=85) for DIN road-sign [0] and modern bold sans-serif [1] digits 0..9 */
static const uint8_t kSliTpl[2][10][96] = {
    {
        { 0,0,156,156,156,156,0,0,0,156,156,156,156,156,156,0,156,156,0,0,0,0,156,156,156,156,0,0,0,0,156,156,156,156,0,0,0,0,156,156,156,156,0,0,0,0,156,156,156,156,0,0,0,0,156,156,156,156,0,0,0,0,156,156,156,156,0,0,0,0,156,156,156,156,0,0,0,0,156,156,0,156,156,156,156,156,156,0,0,0,156,156,156,156,0,0 },
        { 0,0,0,0,0,49,199,0,0,0,0,111,199,199,199,199,0,162,199,199,199,199,199,199,199,199,199,0,0,199,199,199,0,0,0,0,0,199,199,199,0,0,0,0,0,199,199,199,0,0,0,0,0,199,199,199,0,0,0,0,0,199,199,199,0,0,0,0,0,199,199,199,0,0,0,0,0,199,199,199,0,0,0,0,0,199,199,199,0,0,0,0,0,49,199,0 },
        { 0,0,224,224,224,224,0,0,0,224,224,224,224,224,224,0,0,224,0,0,0,0,224,0,0,97,0,0,0,0,224,0,0,0,0,0,0,0,224,0,0,0,0,0,0,224,224,0,0,0,0,0,224,224,0,0,0,0,0,224,224,0,0,0,0,0,224,224,0,0,0,0,0,126,224,69,0,0,0,0,0,224,224,224,224,224,224,0,0,224,224,224,224,224,224,0 },
        { 0,0,185,185,185,185,0,0,0,185,185,185,185,185,185,0,185,185,0,0,0,0,185,185,0,0,0,0,0,0,185,185,0,0,0,0,0,0,185,185,0,0,0,185,185,185,185,0,0,0,0,185,185,185,185,0,0,0,0,0,0,0,185,185,0,0,0,0,0,0,185,185,185,185,0,0,0,0,185,185,0,185,185,185,185,185,185,0,0,0,185,185,185,185,0,0 },
        { 0,0,0,0,0,255,0,0,0,0,0,0,255,255,0,0,0,0,0,32,255,255,0,0,0,0,0,255,255,255,0,0,0,0,99,255,0,255,0,0,0,0,255,0,0,255,0,0,0,255,255,0,0,255,0,0,0,255,255,255,255,255,255,0,0,255,255,255,255,255,255,0,0,0,0,0,0,255,0,0,0,0,0,0,0,255,0,0,0,0,0,0,0,255,0,0 },
        { 0,69,186,186,186,186,186,0,0,186,186,186,186,186,186,0,0,186,34,0,0,0,0,0,0,186,34,0,0,0,0,0,0,186,34,186,186,162,0,0,0,186,186,186,186,186,186,0,0,0,0,0,0,0,186,186,0,0,0,0,0,0,186,186,0,0,0,0,0,0,186,186,186,186,0,0,0,0,186,186,0,186,186,186,186,186,186,0,0,0,186,186,186,186,0,0 },
        { 0,0,0,166,166,166,0,0,0,0,166,166,166,166,166,0,0,166,166,0,0,0,0,0,166,166,0,0,0,0,0,0,166,166,0,0,0,0,0,0,166,166,166,166,166,166,0,0,166,166,166,166,166,166,166,0,166,166,0,0,0,0,166,166,166,166,0,0,0,0,166,166,166,166,0,0,0,0,166,166,0,166,166,166,166,166,166,0,0,0,166,166,166,166,0,0 },
        { 0,255,255,255,255,255,255,0,0,255,255,255,255,255,255,0,0,0,0,0,0,247,255,0,0,0,0,0,0,255,189,0,0,0,0,0,0,255,0,0,0,0,0,0,255,255,0,0,0,0,0,0,255,56,0,0,0,0,0,209,255,0,0,0,0,0,0,255,255,0,0,0,0,0,0,255,0,0,0,0,0,0,255,255,0,0,0,0,0,0,37,94,0,0,0,0 },
        { 0,0,145,145,145,145,0,0,0,145,145,145,145,145,145,0,145,145,0,0,0,0,145,145,145,145,0,0,0,0,145,145,145,145,0,0,0,0,145,145,0,145,145,145,145,145,145,0,0,145,145,145,145,145,145,0,145,145,0,0,0,0,145,145,145,145,0,0,0,0,145,145,145,145,0,0,0,0,145,145,0,145,145,145,145,145,145,0,0,0,145,145,145,145,0,0 },
        { 0,0,166,166,166,166,0,0,0,166,166,166,166,166,166,0,166,166,0,0,0,0,166,166,166,166,0,0,0,0,166,166,166,166,0,0,0,0,166,166,0,166,166,166,166,166,166,166,0,0,166,166,166,166,166,166,0,0,0,0,0,0,166,166,0,0,0,0,0,0,166,166,0,0,0,0,0,166,166,0,0,166,166,166,166,166,0,0,0,0,166,166,166,0,0,0 }
    },
    {
        { 0,0,39,155,155,84,0,0,0,102,155,155,155,155,148,0,4,155,155,29,6,148,155,50,52,155,125,0,0,66,155,138,101,155,88,0,0,28,155,155,130,155,68,0,0,15,155,155,130,155,68,0,0,15,155,155,110,155,88,0,0,26,155,155,63,155,120,0,0,58,155,129,13,155,155,27,5,147,155,36,0,113,155,155,155,155,148,0,0,0,57,144,155,69,0,0 },
        { 0,0,3,85,108,116,88,60,0,48,99,109,172,120,88,60,36,104,107,182,191,120,88,60,63,122,89,177,191,120,88,60,37,88,61,95,144,120,88,60,0,0,0,89,144,120,88,60,0,0,0,89,144,120,88,60,0,0,0,89,144,120,88,60,0,0,0,89,144,120,88,60,0,0,0,89,144,120,88,60,23,103,103,103,144,191,191,118,20,103,103,103,144,191,191,116 },
        { 0,0,59,177,177,95,0,0,0,168,177,177,177,177,165,3,12,139,92,16,59,177,177,84,35,57,64,0,18,109,177,84,0,0,0,0,25,123,177,84,0,0,0,0,96,177,173,16,0,0,0,37,177,177,68,0,0,0,23,177,177,77,0,0,0,10,177,177,78,0,0,0,1,177,177,89,0,0,0,0,74,177,177,177,177,177,177,151,107,177,177,177,177,177,177,147 },
        { 0,0,72,185,185,83,0,0,0,148,185,185,185,185,173,0,0,147,100,18,47,185,185,13,4,50,92,0,0,185,185,18,0,0,0,3,76,185,177,0,0,33,93,155,185,183,8,0,0,34,93,106,97,182,174,18,0,0,0,1,19,111,185,129,28,62,70,0,0,111,185,155,24,105,93,23,19,185,185,104,37,185,185,185,185,185,177,0,0,39,107,185,171,72,0,0 },
        { 0,0,0,33,111,194,55,0,0,0,3,89,194,194,62,0,0,0,32,149,169,194,62,0,0,1,97,167,160,194,62,0,0,23,171,118,91,194,62,0,0,119,177,30,91,194,62,0,8,194,112,0,91,194,62,0,127,187,99,99,160,194,116,99,136,194,194,194,194,194,194,135,65,65,65,65,114,194,115,23,0,0,0,0,91,194,62,0,0,0,0,0,89,194,59,0 },
        { 21,97,172,172,172,172,163,0,36,120,172,172,172,172,163,0,36,148,124,13,0,0,0,0,36,172,124,0,0,0,0,0,36,172,136,107,106,95,19,0,36,172,172,172,172,172,140,0,11,76,60,17,59,151,172,45,0,0,0,0,4,127,172,110,26,60,54,0,0,145,172,83,31,92,85,18,46,172,171,12,87,172,172,172,172,171,123,0,8,54,115,172,136,33,0,0 },
        { 0,0,5,108,162,116,50,0,0,26,157,162,162,162,141,0,0,152,162,79,17,79,90,0,9,162,151,0,0,60,49,7,57,162,122,11,20,20,4,0,88,162,153,162,162,162,113,1,88,162,162,108,89,162,162,65,67,162,124,0,0,66,162,120,37,162,141,0,0,43,162,136,2,162,162,39,5,119,162,70,0,106,162,162,162,162,156,0,0,0,45,150,162,73,0,0 },
        { 116,222,222,222,222,222,222,179,117,222,222,222,222,222,222,187,0,0,0,0,0,222,222,25,0,0,0,0,70,222,178,0,0,0,0,0,222,222,64,0,0,0,0,78,222,156,0,0,0,0,0,181,222,109,0,0,0,0,28,222,222,30,0,0,0,0,121,222,156,0,0,0,0,0,222,222,89,0,0,0,0,3,222,222,9,0,0,0,0,33,222,206,0,0,0,0 },
        { 0,0,61,146,146,85,3,0,0,139,146,146,146,146,146,2,10,146,146,2,1,136,146,45,29,146,137,0,0,86,146,54,0,146,146,29,18,146,142,7,0,36,146,146,146,146,49,0,0,76,146,146,146,146,139,0,29,146,146,6,9,113,146,112,114,146,68,0,0,32,146,146,90,146,117,1,1,78,146,139,12,146,146,146,146,146,145,12,0,3,76,146,146,90,3,0 },
        { 0,0,73,153,153,66,0,0,0,143,153,153,153,153,126,0,66,153,141,5,18,153,153,23,127,153,64,0,0,97,153,101,117,153,85,0,0,95,153,139,51,153,153,80,84,153,153,153,0,115,153,153,153,120,153,136,0,2,19,25,15,61,153,120,14,49,72,0,0,133,153,63,3,84,72,8,36,153,153,7,0,153,153,153,153,152,72,0,0,44,120,153,111,14,0,0 }
    }
};

static int sli_is_valid_speed(int v)
{
    static const int kValid[] = { 5, 10, 15, 20, 25, 30, 35, 40, 45, 50, 60, 70, 80, 90, 100, 110, 120, 130 };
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

/* Bilinear sample of Y plane at 1/16th pixel precision */
static int sli_sample_y(const uint8_t* yp, int ystride, int qx, int qy)
{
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

static void sli_extract_grid(const uint8_t* yp, int ystride, int x0, int y0, int x1, int y1, uint8_t out96[96])
{
    const int bw = x1 - x0 + 1, bh = y1 - y0 + 1;
    int min_v = 255, max_v = 0;
    int raw[96];
    for (int r = 0; r < 12; ++r) {
        const int qy = (y0 << 4) + (r * (bh - 1) * 16) / 11;
        for (int c = 0; c < 8; ++c) {
            const int qx = (x0 << 4) + (c * (bw - 1) * 16) / 7;
            const int yv = sli_sample_y(yp, ystride, qx, qy);
            raw[r * 8 + c] = yv;
            if (yv < min_v) min_v = yv;
            if (yv > max_v) max_v = yv;
        }
    }
    const int span = (max_v - min_v > 0) ? (max_v - min_v) : 1;
    long sum = 0;
    for (int i = 0; i < 96; ++i) {
        int ink = ((max_v - raw[i]) * 255) / span;
        if (ink < 0) ink = 0;
        if (ink > 255) ink = 255;
        out96[i] = (uint8_t)ink;
        sum += ink;
    }
    if (sum > 0) {
        for (int i = 0; i < 96; ++i) {
            long v = ((long)out96[i] * 96L * 85L) / sum;
            if (v > 255) v = 255;
            out96[i] = (uint8_t)v;
        }
    }
}

static int sli_zone_mean(const uint8_t g[96], int r0, int r1, int c0, int c1)
{
    int s = 0, n = 0;
    for (int r = r0; r <= r1; ++r)
        for (int c = c0; c <= c1; ++c) {
            s += g[r * 8 + c];
            ++n;
        }
    return n > 0 ? s / n : 0;
}

/* Classify a tight digit box (x0..x1, y0..y1) into '0'..'9', returning confidence score (0 = rejected) */
static int sli_classify_digit(const uint8_t* yp, int ystride, int w, int h, int x0, int y0, int x1, int y1,
                              int x_aspect_q8, int pos, int nchars, int prev_digit, int* out_digit)
{
    const int bw = x1 - x0 + 1, bh = y1 - y0 + 1;
    if (bw < 1 || bh < 5 || x0 < 0 || y0 < 0 || x1 + 1 >= w || y1 + 1 >= h)
        return 0;
    const int vis_aspect_q8 = (bw * x_aspect_q8) / bh;

    uint8_t g[96];
    sli_extract_grid(yp, ystride, x0, y0, x1, y1, g);

    const int up_l = sli_zone_mean(g, 3, 4, 0, 1);
    const int up_r = sli_zone_mean(g, 2, 4, 6, 7);
    const int lo_l = sli_zone_mean(g, 7, 8, 0, 1);
    const int mid = sli_zone_mean(g, 5, 6, 3, 4);
    const int spine1 = sli_zone_mean(g, 3, 8, 3, 5);

    /* 3-digit EU speed limits are 100..140: pos 0 is '1', pos 1 is 0..4, pos 2 is '0' */
    if (nchars == 3 && pos == 0) {
        if (vis_aspect_q8 <= 185) {
            *out_digit = 1;
            return 200;
        }
        return 0;
    }
    if (pos < nchars - 1 && vis_aspect_q8 <= 105 && mid >= 85) {
        *out_digit = 1;
        return 200;
    }

    int best_d = -1, best_dist = 999999;
    for (int d = 0; d <= 9; ++d) {
        if (pos == 0 && d == 0)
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
        if (d == 1 && vis_aspect_q8 > 168)
            continue;
        int pen = 0;
        if (d == 0)
            pen += mid * 16;
        if (d == 1)
            pen += (spine1 < 110 ? (110 - spine1) * 22 : 0) + (vis_aspect_q8 > 120 ? (vis_aspect_q8 - 120) * 18 : 0);
        if (d == 3)
            pen += (up_l + lo_l) * 12;
        if (d == 5)
            pen += up_r * 12 + lo_l * 6;
        if (d == 6)
            pen += up_r * 14 + (lo_l < 60 ? (60 - lo_l) * 10 : 0);
        if (d == 8)
            pen += (mid < 55 ? (55 - mid) * 14 : 0) + (up_l < 55 ? (55 - up_l) * 14 : 0) + (lo_l < 55 ? (55 - lo_l) * 14 : 0);
        if (d == 9)
            pen += lo_l * 14 + (up_l < 60 ? (60 - up_l) * 10 : 0);

        for (int f = 0; f < 2; ++f) {
            int dist = pen;
            for (int i = 0; i < 96; ++i) {
                const int diff = (int)g[i] - (int)kSliTpl[f][d][i];
                dist += diff < 0 ? -diff : diff;
            }
            if (dist < best_dist) {
                best_dist = dist;
                best_d = d;
            }
        }
    }
    if (best_d < 0 || best_dist > 9400)
        return 0;
    *out_digit = best_d;
    return (9600 - best_dist) / 32;
}

/* Verify a candidate sign centered at (cx, cy) with radii (rx, ry) and read its 2-3 digit speed limit */
static int sli_read_circle(const uint8_t* yp, int ystride, const uint8_t* up, const uint8_t* vp, int uvstride,
                           int w, int h, int cx, int cy, int rx, int ry, int x_aspect_q8, int* out_conf)
{
    if (cx - rx < 2 || cx + rx >= w - 2 || cy - ry < 2 || cy + ry >= h - 1 || rx > 64 || ry > 64)
        return 0;

    /* 1. Verify concentric red ring across 16 angles (check r * 0.82..1.00 for thin Maps rings) and non-red outer surround (r * 1.24) */
    int red_hits = 0, outer_red = 0;
    for (int a = 0; a < 16; ++a) {
        int hit = 0;
        for (int rf = 82; rf <= 100 && !hit; rf += 4) {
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

    /* 2. Inspect interior disc (|dx|/rx <= 0.68, |dy|/ry <= 0.68): must be white background + dark ink only */
    const int check_x0 = cx - (rx * 68) / 100, check_x1 = cx + (rx * 68) / 100;
    const int check_y0 = cy - (ry * 68) / 100, check_y1 = cy + (ry * 68) / 100;
    int total_px = 0, white_px = 0, white_sum = 0, red_in = 0, min_y = 255;
    for (int y = check_y0; y <= check_y1; ++y) {
        const int dy_n = ((y - cy) * 100) / ry;
        for (int x = check_x0; x <= check_x1; ++x) {
            const int dx_n = ((x - cx) * 100) / rx;
            if (dx_n * dx_n + dy_n * dy_n > 4624)
                continue;
            ++total_px;
            const int yv = yp[y * ystride + x];
            const int uv = up[(y >> 1) * uvstride + (x >> 1)];
            const int vv = vp[(y >> 1) * uvstride + (x >> 1)];
            if (yv < min_y)
                min_y = yv;
            if (sli_is_white(yv, uv, vv)) {
                ++white_px;
                white_sum += yv;
            } else if (sli_is_red(yv, uv, vv))
                ++red_in;
        }
    }
    if (total_px < 40 || white_px * 100 < total_px * 40 || red_in * 100 > total_px * 6)
        return 0;
    const int white_mean = white_sum / (white_px > 0 ? white_px : 1);
    if (white_mean - min_y < 50)
        return 0;
    const int thresh = (white_mean + min_y) / 2;
    const int white_floor = white_mean - 28 > 108 ? white_mean - 28 : 108;

    /* 3. Row-by-row inward white-disc scan across the digit band [cy - 0.54*ry .. cy + 0.54*ry] */
    const int ix0 = cx - rx, ix1 = cx + rx;
    const int dy0 = cy - (ry * 54) / 100, dy1 = cy + (ry * 54) / 100;
    const int span_w = ix1 - ix0 + 1, band_h = dy1 - dy0 + 1;
    if (span_w > 128 || band_h > 80 || band_h < 6)
        return 0;

    uint8_t mask[80][130];
    int col_hits[130];
    memset(mask, 0, sizeof(mask));
    memset(col_hits, 0, sizeof(col_hits));

    for (int y = dy0; y <= dy1; ++y) {
        int wl = ix0;
        while (wl < cx && yp[y * ystride + wl] < white_floor)
            ++wl;
        int wr = ix1;
        while (wr > cx && yp[y * ystride + wr] < white_floor)
            --wr;
        /* Step 1 px inside the white disc to clear any anti-aliased inner red rim */
        wl += 1;
        wr -= 1;
        if (wl >= wr)
            continue;
        for (int x = wl; x <= wr; ++x) {
            if (yp[y * ystride + x] < thresh) {
                mask[y - dy0][x - ix0] = 1;
                ++col_hits[x - ix0];
            }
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
        if (hi < (band_h * 38) / 100)
            continue;
        bx0[mbox] = bx0[i];
        bx1[mbox] = bx1[i];
        by0[mbox] = by0[i];
        by1[mbox] = by1[i];
        ++mbox;
    }
    nbox = mbox;

    for (int i = 0; i < nbox && nbox < 3; ++i) {
        const int bwi = bx1[i] - bx0[i] + 1, bhi = by1[i] - by0[i] + 1;
        const int thresh_asp = (nbox == 1) ? 225 : 205;
        if (bhi >= 5 && bwi >= 5 && (bwi * x_aspect_q8) / bhi >= thresh_asp) {
            int s0 = bx0[i] + (bwi * 22) / 100;
            int s1 = bx0[i] + (bwi * 76) / 100;
            if (s0 <= bx0[i]) s0 = bx0[i] + 1;
            if (s1 >= bx1[i]) s1 = bx1[i] - 1;
            int best_x = (s0 + s1) / 2, min_h = 999;
            for (int xx = s0; xx <= s1; ++xx) {
                const int hc = col_hits[xx - ix0];
                if (hc < min_h) {
                    min_h = hc;
                    best_x = xx;
                }
            }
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

    if (nbox != 2 && nbox != 3)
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
    /* Reject a stray left-rim speck masquerading as a leading '1' (which turned 40/60/70 into 140) */
    if (nbox == 3) {
        const int h0 = by1[0] - by0[0] + 1;
        const int h1 = by1[1] - by0[1] + 1;
        const int h2 = by1[2] - by0[2] + 1;
        const int hmax = h1 > h2 ? h1 : h2;
        if (h0 * 100 < hmax * 72 || bx0[0] <= ix0 + 2) {
            bx0[0] = bx0[1]; bx1[0] = bx1[1]; by0[0] = by0[1]; by1[0] = by1[1];
            bx0[1] = bx0[2]; bx1[1] = bx1[2]; by0[1] = by0[2]; by1[1] = by1[2];
            nbox = 2;
        }
    }

    int value = 0, score_sum = 0, prev_d = 0;
    for (int i = 0; i < nbox; ++i) {
        int d = 0;
        const int sc = sli_classify_digit(yp, ystride, w, h, bx0[i], by0[i], bx1[i], by1[i],
                                          x_aspect_q8, i, nbox, prev_d, &d);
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

/* Check for a vivid Waze camera / hazard orange-amber circular alert badge in the top-left alert banner area */
static int sli_detect_alert(const uint8_t* yp, int ystride, const uint8_t* up, const uint8_t* vp, int uvstride,
                            int w, int h, int sign_cx, int sign_cy, int sign_ry)
{
    /* Top-left Waze Camera / Police / Hazard popup card badge ONLY (never overspeeding!) */
    const int max_x = (w * 42) / 100, max_y = h < 165 ? h - 8 : 165;
    int amber = 0;
    for (int y = 18; y < max_y; y += 3) {
        for (int x = 18; x < max_x; x += 3) {
            if (sign_ry > 0 && abs(x - sign_cx) <= sign_ry + 10 && abs(y - sign_cy) <= sign_ry + 10)
                continue;
            const int yv = yp[y * ystride + x];
            const int uv = up[(y >> 1) * uvstride + (x >> 1)];
            const int vv = vp[(y >> 1) * uvstride + (x >> 1)];
            if (yv >= 120 && yv <= 220 && vv >= 158 && uv <= 92 && (vv - uv) >= 72)
                ++amber;
        }
    }
    return (amber >= 48 && amber <= 240) ? 1 : 0;
}

static int sli_analyze_yuv(const uint8_t* yp, int ystride, const uint8_t* up, const uint8_t* vp, int uvstride,
                           int w, int h, int* out_alert)
{
    *out_alert = 0;
    if (w < 400 || h < 240)
        return 0;
    const int act_h = h > 480 ? 480 : h;
    /* 800x480 Android Auto uses 1.6x wide anamorphic pixels (PAR 16000); 1280x480 / 1280x720 uses 1:1 square pixels */
    const int x_aspect_q8 = (w >= 760 && w <= 840 && act_h >= 440) ? 410 : 256;

    int best_speed = 0, best_conf = 0, best_cx = 0, best_cy = 0, best_ry = 0;
    const int y_min = 24, y_max = act_h - 8;
    const int x_min = 12, x_max = w - 12;

    for (int y = y_min; y < y_max; y += 2) {
        for (int x = x_min; x < x_max; x += 3) {
            if (best_ry > 0 && abs(x - best_cx) < best_ry && abs(y - best_cy) < best_ry)
                continue;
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
            if (y_in + 3 >= act_h || !sli_is_white(yp[(y_in + 2) * ystride + x],
                                                   up[((y_in + 2) >> 1) * uvstride + (x >> 1)],
                                                   vp[((y_in + 2) >> 1) * uvstride + (x >> 1)]))
                continue;
            int y_bot_in = -1;
            for (int yy = y_in + 16; yy < act_h - 1 && yy - y_top <= 92; ++yy) {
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
            const int ry = (y_bot - y_top) / 2;
            if (ry < 11 || ry > 46)
                continue;
            const int cy = y_top + ry;
            int xl = x, xr = x;
            const int max_rx = (ry * 256) / x_aspect_q8 + 10;
            while (xl > 4 && x - xl <= max_rx &&
                   !sli_is_red(yp[cy * ystride + xl], up[(cy >> 1) * uvstride + (xl >> 1)], vp[(cy >> 1) * uvstride + (xl >> 1)]))
                --xl;
            while (xr + 1 < w - 4 && xr - x <= max_rx &&
                   !sli_is_red(yp[cy * ystride + xr], up[(cy >> 1) * uvstride + (xr >> 1)], vp[(cy >> 1) * uvstride + (xr >> 1)]))
                ++xr;
            if (!sli_is_red(yp[cy * ystride + xl], up[(cy >> 1) * uvstride + (xl >> 1)], vp[(cy >> 1) * uvstride + (xl >> 1)]) ||
                !sli_is_red(yp[cy * ystride + xr], up[(cy >> 1) * uvstride + (xr >> 1)], vp[(cy >> 1) * uvstride + (xr >> 1)]))
                continue;
            while (xl > 4 && x - xl <= max_rx + 12 &&
                   sli_is_red(yp[cy * ystride + (xl - 1)], up[(cy >> 1) * uvstride + ((xl - 1) >> 1)], vp[(cy >> 1) * uvstride + ((xl - 1) >> 1)]))
                --xl;
            while (xr + 1 < w - 4 && xr - x <= max_rx + 12 &&
                   sli_is_red(yp[cy * ystride + (xr + 1)], up[(cy >> 1) * uvstride + ((xr + 1) >> 1)], vp[(cy >> 1) * uvstride + ((xr + 1) >> 1)]))
                ++xr;
            const int cx = (xl + xr) / 2;
            const int rx = (xr - xl) / 2;
            const int exp_rx = (ry * 256) / x_aspect_q8;
            if (rx < 9 || abs(rx - exp_rx) > (exp_rx * 25) / 100 + 3)
                continue;

            int conf = 0;
            const int sp = sli_read_circle(yp, ystride, up, vp, uvstride, w, act_h, cx, cy, rx, ry, x_aspect_q8, &conf);
            if (sp > 0 && conf > best_conf) {
                best_speed = sp;
                best_conf = conf;
                best_cx = cx;
                best_cy = cy;
                best_ry = ry;
            }
        }
    }
    *out_alert = sli_detect_alert(yp, ystride, up, vp, uvstride, w, act_h, best_cx, best_cy, best_ry);
    return best_speed;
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

static void* sli_worker(void* arg)
{
    (void)arg;
    /* Run below normal decoder/iDrive priority so background software decode never starves NBT */
    {
        struct sched_param sp;
        int pol = 0;
        if (pthread_getschedparam(pthread_self(), &pol, &sp) == 0 && sp.sched_priority > 2) {
            sp.sched_priority -= 2;
            pthread_setschedparam(pthread_self(), pol, &sp);
        }
    }
    AVCodecContext* dec = 0;
    AVFrame* frame = 0;
    uint8_t* local_pkt = (uint8_t*)malloc(SLI_MAX_PKT + AV_INPUT_BUFFER_PADDING_SIZE);
    if (!local_pkt)
        return 0;

    int cur_limit = 0, cur_alert = 0, cand_limit = 0, cand_hits = 0;
    int logged_limit = -1, logged_alert = -1;
    long long last_seen_ms = 0, last_analyze_ms = 0;

    for (;;) {
        int job = 0, do_flush = 0;
        size_t plen = 0;
        int yw = 0, yh = 0;

        pthread_mutex_lock(&g_sli.lock);
        while (!g_sli.ring_count && !g_sli.job_type && !g_sli.flush_dec && !g_quit)
            pthread_cond_wait(&g_sli.cond, &g_sli.lock);
        if (g_quit) {
            pthread_mutex_unlock(&g_sli.lock);
            break;
        }
        if (g_sli.flush_dec) {
            do_flush = 1;
            g_sli.flush_dec = 0;
        }
        if (g_sli.ring_count > 0) {
            const int idx = g_sli.ring_head;
            plen = g_sli.slot_len[idx];
            memcpy(local_pkt, g_sli.ring_buf + g_sli.slot_off[idx], plen);
            memset(local_pkt + plen, 0, AV_INPUT_BUFFER_PADDING_SIZE);
            g_sli.ring_head = (idx + 1) % SLI_RING_SLOTS;
            --g_sli.ring_count;
            job = 1;
            pthread_mutex_unlock(&g_sli.lock);
        } else if (g_sli.job_type) {
            job = g_sli.job_type;
            yw = g_sli.yuv_w;
            yh = g_sli.yuv_h;
            pthread_mutex_unlock(&g_sli.lock);
        } else {
            pthread_mutex_unlock(&g_sli.lock);
        }

        if (do_flush) {
            if (dec) {
                avcodec_free_context(&dec);
                dec = 0;
            }
            if (frame) {
                av_frame_free(&frame);
                frame = 0;
            }
            cur_limit = cur_alert = cand_limit = cand_hits = 0;
            if (!job)
                continue;
        }

        if (access(SLI_OFF_FLAG, F_OK) == 0) {
            if (cur_limit || cur_alert) {
                cur_limit = cur_alert = cand_limit = cand_hits = 0;
                unlink(SLI_OUT_FILE);
            }
            if (job == 2) {
                pthread_mutex_lock(&g_sli.lock);
                g_sli.job_type = 0;
                pthread_mutex_unlock(&g_sli.lock);
            }
            continue;
        }

        int analyzed = 0, det_speed = 0, det_alert = 0;
        if (job == 1) {
            if (!dec) {
                AVCodec* codec = avcodec_find_decoder(AV_CODEC_ID_H264);
                dec = codec ? avcodec_alloc_context3(codec) : 0;
                frame = av_frame_alloc();
                if (!dec || !frame) {
                    if (dec) avcodec_free_context(&dec);
                    if (frame) av_frame_free(&frame);
                    dec = 0; frame = 0;
                    continue;
                }
                dec->thread_count = 1;
                dec->flags |= AV_CODEC_FLAG_LOW_DELAY;
                dec->skip_loop_filter = AVDISCARD_ALL;
                dec->skip_frame = AVDISCARD_NONREF;
                if (avcodec_open2(dec, codec, 0) < 0) {
                    avcodec_free_context(&dec);
                    av_frame_free(&frame);
                    dec = 0; frame = 0;
                    continue;
                }
            }
            AVPacket pkt;
            av_init_packet(&pkt);
            pkt.data = local_pkt;
            pkt.size = (int)plen;
            int got = 0;
            avcodec_decode_video2(dec, frame, &got, &pkt);
            const long long now_chk = now_ms();
            if (got && now_chk - last_analyze_ms >= 950 &&
                (frame->format == AV_PIX_FMT_YUV420P || frame->format == AV_PIX_FMT_YUVJ420P)) {
                last_analyze_ms = now_chk;
                det_speed = sli_analyze_yuv(frame->data[0], frame->linesize[0],
                                            frame->data[1], frame->data[2], frame->linesize[1],
                                            frame->width, shown_rows(frame->height), &det_alert);
                analyzed = 1;
            }
        } else if (job == 2) {
            det_speed = sli_analyze_yuv(g_sli.y_buf, yw, g_sli.u_buf, g_sli.v_buf, yw / 2, yw, yh, &det_alert);
            analyzed = 1;
            pthread_mutex_lock(&g_sli.lock);
            g_sli.job_type = 0;
            pthread_mutex_unlock(&g_sli.lock);
        }
        if (!analyzed)
            continue;

        const long long now = now_ms();
        if (det_speed > 0) {
            if (det_speed == cur_limit) {
                last_seen_ms = now;
                cand_limit = det_speed;
                cand_hits = 2;
            } else if (cur_limit == 0 || det_speed == cand_limit) {
                cand_hits = (det_speed == cand_limit) ? cand_hits + 1 : 1;
                cand_limit = det_speed;
                if (cur_limit == 0 || cand_hits >= 2) {
                    cur_limit = det_speed;
                    last_seen_ms = now;
                }
            } else {
                cand_limit = det_speed;
                cand_hits = 1;
            }
        } else if (cur_limit > 0 && now - last_seen_ms > 9000) {
            cur_limit = 0;
            cand_limit = 0;
            cand_hits = 0;
        }
        cur_alert = det_alert;

        if (cur_limit > 0 || cur_alert > 0)
            sli_write_state(cur_limit, cur_alert);
        else
            unlink(SLI_OUT_FILE);

        if (cur_limit != logged_limit || cur_alert != logged_alert) {
            say("sli: speed=%d km/h alert=%d", cur_limit, cur_alert);
            logged_limit = cur_limit;
            logged_alert = cur_alert;
        }
    }

    if (dec)
        avcodec_free_context(&dec);
    if (frame)
        av_frame_free(&frame);
    free(local_pkt);
    return 0;
}

static void sli_ensure_thread(void)
{
    if (g_sli.thread_up)
        return;
    pthread_t th;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    if (pthread_create(&th, &attr, sli_worker, 0) == 0)
        g_sli.thread_up = 1;
    pthread_attr_destroy(&attr);
}

static void sli_on_nal(const uint8_t* nal, size_t len)
{
    const size_t head = nal[2] == 1 ? 3 : 4;
    if (len <= head)
        return;
    const int type = nal[head] & 0x1f;
    if (type == 7 && len <= sizeof(g_sli.sps)) {
        memcpy(g_sli.sps, nal, len);
        g_sli.sps_len = len;
    } else if (type == 8 && len <= sizeof(g_sli.pps)) {
        memcpy(g_sli.pps, nal, len);
        g_sli.pps_len = len;
    } else if (type == 5) {
        g_sli.au_has_idr = 1;
    }
}

static void sli_before_decode(const uint8_t* au, size_t len, int hw_active)
{
    const int is_idr = g_sli.au_has_idr;
    g_sli.au_has_idr = 0;
    if (g_opt.bench || !hw_active || !g_sli.sps_len || !g_sli.pps_len || !len)
        return;
    if (access(SLI_OFF_FLAG, F_OK) == 0)
        return;
    const size_t extra = is_idr ? (g_sli.sps_len + g_sli.pps_len) : 0;
    const size_t total = extra + len;
    if (total > SLI_MAX_PKT)
        return;
    sli_ensure_thread();
    if (!g_sli.thread_up)
        return;
    pthread_mutex_lock(&g_sli.lock);
    if (g_sli.ring_need_idr && !is_idr) {
        pthread_mutex_unlock(&g_sli.lock);
        return;
    }
    size_t woff = g_sli.ring_write_off;
    if (woff + total > SLI_RING_BYTES)
        woff = 0;
    int room = (g_sli.ring_count < SLI_RING_SLOTS);
    if (room && g_sli.ring_count > 0) {
        const size_t h_off = g_sli.slot_off[g_sli.ring_head];
        const int t_prev = (g_sli.ring_tail + SLI_RING_SLOTS - 1) % SLI_RING_SLOTS;
        const size_t t_end = g_sli.slot_off[t_prev] + g_sli.slot_len[t_prev];
        if (woff == 0 && g_sli.ring_write_off > 0) {
            if (woff + total > h_off) room = 0;
        } else if (t_end <= h_off) {
            if (woff + total > h_off) room = 0;
        }
    }
    if (!room) {
        if (is_idr) {
            g_sli.ring_head = g_sli.ring_tail = g_sli.ring_count = 0;
            woff = 0;
            room = 1;
        } else {
            pthread_mutex_unlock(&g_sli.lock);
            return;
        }
    }
    const size_t ah = (len > 4 && au[0] == 0 && au[1] == 0 && au[2] == 1) ? 3 : 4;
    const int starts_sps = (len > ah && (au[ah] & 0x1f) == 7);
    size_t o = woff;
    if (is_idr && !starts_sps) {
        memcpy(g_sli.ring_buf + o, g_sli.sps, g_sli.sps_len);
        o += g_sli.sps_len;
        memcpy(g_sli.ring_buf + o, g_sli.pps, g_sli.pps_len);
        o += g_sli.pps_len;
    }
    memcpy(g_sli.ring_buf + o, au, len);
    o += len;
    g_sli.slot_off[g_sli.ring_tail] = woff;
    g_sli.slot_len[g_sli.ring_tail] = o - woff;
    g_sli.ring_tail = (g_sli.ring_tail + 1) % SLI_RING_SLOTS;
    ++g_sli.ring_count;
    g_sli.ring_write_off = o;
    g_sli.ring_need_idr = 0;
    pthread_cond_signal(&g_sli.cond);
    pthread_mutex_unlock(&g_sli.lock);
}

static void sli_on_sw_frame(const AVFrame* f)
{
    if (g_opt.bench || !f || !f->data[0] || !f->data[1] || !f->data[2])
        return;
    const long long now = now_ms();
    if (now - g_sli.last_submit_ms < 1100)
        return;
    if (access(SLI_OFF_FLAG, F_OK) == 0) {
        g_sli.last_submit_ms = now;
        unlink(SLI_OUT_FILE);
        return;
    }
    const int w = f->width & ~1;
    const int h = shown_rows(f->height) & ~1;
    if (w < 400 || w > SLI_MAX_W || h < 240 || h > SLI_MAX_H)
        return;
    sli_ensure_thread();
    if (!g_sli.thread_up || pthread_mutex_trylock(&g_sli.lock) != 0)
        return;
    if (g_sli.job_type == 0) {
        for (int r = 0; r < h; ++r)
            memcpy(g_sli.y_buf + (size_t)r * (size_t)w, f->data[0] + (size_t)r * (size_t)f->linesize[0], (size_t)w);
        for (int r = 0; r < h / 2; ++r) {
            memcpy(g_sli.u_buf + (size_t)r * (size_t)(w / 2), f->data[1] + (size_t)r * (size_t)f->linesize[1], (size_t)(w / 2));
            memcpy(g_sli.v_buf + (size_t)r * (size_t)(w / 2), f->data[2] + (size_t)r * (size_t)f->linesize[2], (size_t)(w / 2));
        }
        g_sli.yuv_w = w;
        g_sli.yuv_h = h;
        g_sli.job_type = 2;
        g_sli.last_submit_ms = now;
        pthread_cond_signal(&g_sli.cond);
    }
    pthread_mutex_unlock(&g_sli.lock);
}

static void sli_session_end(void)
{
    pthread_mutex_lock(&g_sli.lock);
    g_sli.ring_head = g_sli.ring_tail = g_sli.ring_count = 0;
    g_sli.ring_write_off = 0;
    g_sli.ring_need_idr = 1;
    g_sli.flush_dec = 1;
    pthread_cond_signal(&g_sli.cond);
    pthread_mutex_unlock(&g_sli.lock);
    g_sli.sps_len = 0;
    g_sli.pps_len = 0;
    g_sli.au_has_idr = 0;
    unlink(SLI_OUT_FILE);
}

#endif
