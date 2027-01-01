/* nbt_decoder: Android Auto's picture through the car's own video path (2026-11-19).
 *
 * The phone's H.264 (Annex B, from native_service's FIFO) is decoded on the CPU with FFmpeg 2.8 (H.264 only, with its
 * SIMD assembly, scripts/ffmpeg_qnx.py) and handed to libnmsdk's INvVideo, which converts every picture into its own
 * NV24 surfaces and composites the stream into iDrive's EARLYVIDEO layer; libwal_nvidia places, raises and shows it.
 *
 *   nbt_decoder --input FIFO [--ready FILE] [--size WxH]
 *   nbt_decoder --bench FILE         decode only, as fast as possible, and print the rate (no display needed)
 *
 *   --input  Annex B stream; one writer per Android Auto session, the program stays for the next one
 *   --ready  created whenever the program waits for a writer (native_service starts the session after it)
 *   --size   window size on the display (default 1280x480; split screen 800x480)
 *   --rows   show only the top N rows of the phone's picture (1280x720 canvas with the interface in its top 480 rows:
 *            --rows 480 shows them 1:1 on the 1280x480 display)
 *   --hw     decode with the car's own hardware H.264 decoder (test, 2026-11-22): FFmpeg only parses (hwaccel
 *            h264_vdpau), libnmsdk's VideoDecode decodes into the car's surfaces, VideoRenderFrame shows them without
 *            any copy on the CPU (nbt_hwdec.h). If the car refuses the decoder at the start, the CPU path takes over;
 *            if hardware decoding keeps failing later, the program writes decoder.hwfail into the current folder and
 *            ends (native_service then starts the next session without --hw)
 * Files: decoder.stale in the current folder (ms without a new picture before the window is hidden, default 5000,
 *   0 = never); in /var/opt/hmi/data/rw/NbtAndroidAutoRT: decoder.timeout (NV_NMSDK_TASK_TIMEOUT_MS, default 3000),
 *   decoder.repeat (ms without a new picture before the last one is handed to the car again, default 50, 0 = never).
 *
 * Threads
 *   main, inside NvKdLaunch: reads the FIFO, cuts it into access units, decodes, writes the picture as NV12 into a
 *     three-picture mailbox (the newest picture replaces one not yet taken); runs the window policy every <= 20 ms
 *   display: takes the newest picture and, while the window is shown, uploads it (VideoFrame) and presents it
 *     (VideoRenderFrame); with nothing new for decoder.repeat ms, the last picture again (the car fades the window out
 *     when no picture comes for a short while: still screens such as YouTube Music flickered)
 *   notice: the stability notice (user 2026-12-11, see "the stability notice"), every 20 ms while there is one; the
 *     window and the subpicture are changed by it and by the main thread, one at a time (g_ui). Only started when a
 *     new version is being checked as this program starts, and ends with the check; otherwise it and its lock do not
 *     exist and nothing of the notice runs
 *   screen-nav: with decoder.screennav (Features: "Show Waze arrows from the CarPlay picture", and the arrows not
 *     off: no cluster-nav-off) and decoder.speedlimit ("Phone map speed limit"), reads Waze's speed limit sign off the
 *     picture while Waze guides ("the speed sign read off the picture"; Waze's turn card is read off the iPhone's
 *     second screen by nbt_carplay since 2026-12-19, cp_alt.c); with --hw and readback (on unless decoder.snreadback-off) reads directly from
 *     the car's decoded surface via NVVAVideoSurfaceGetBits (falling back to key frames if unavailable)
 * Window policy: shown while the Android Auto page is in front (no /fs/ram3/nbt-aa-hidden), the session runs
 *   (/fs/ram3/nbt-aa-state says state=running and is at most 5 s old; a stop counts after 1.5 s) and pictures keep
 *   coming (decoder.stale). Hiding waits 400 ms (short page changes do not blink); the window is set again every 2 s.
 *   Nothing is shown before the session's first picture.
 *
 * The car's interface, as libnmsdk.so (2014) exports it (CNvVideoBase with full C++ signatures):
 *   INvVideo::GetNvVideo() -> object; virtual methods 0 Init, 2 VideoOpen(void** h, ICallback*, INvAvSync*,
 *   CConfDecoder*), 4 VideoConfigure(h, const CConfVideo&), 5 VideoFrame(h, EVideoFormat, const uint8_t** planes,
 *   uint32_t* pitches, int64_t pts, EPictureFormat, void*), 12/13 SetVideoSource/SetVideoDestination(h, const CRect&),
 *   14 VideoBufferCreate(void** b, w, h, float, bool), 16 VideoRenderFrame(buffer, h, CVideoRenderFrameParams*),
 *   17 VideoStreamCreate(h, void** buffers, n); 3 VideoClose(h), 15 VideoBufferDestroy(b), 20 VideoStreamDestroy(h).
 *   All calls are queued to the library's worker thread and wait for it
 *   (NV_NMSDK_TASK_TIMEOUT_MS).
 *   - CConfVideo (OnVideoConfigure): width, height, two floats (the second the frame rate: below 32 each picture is
 *     held for two display refreshes, so 30 caps the stream at 30 pictures/s), decoder type in word 5 (0 none:
 *     pictures come with VideoFrame), a 64-bit value in words 9-10, surface count (1-20) in word 11, stream id in
 *     word 12 (stream property 0x1789 of kdCreateStreamNV)
 *   - VideoFrame: EVideoFormat 1 = NV12 (2/3 YV12, 4/5 packed 4:2:2); the library takes a free NV24 surface (it
 *     waits for one, and surfaces come back only once the window is composited) and converts into it on the CPU
 *   - VideoRenderFrame params: word 0 picture structure (3 = frame), surface 0 = the one VideoFrame just filled
 *   - window layers (libwal_nvidia LayerId): 1024 EARLYVIDEO, 1052 VIDEO; the stream with id -28 lands in EARLYVIDEO
 *     (1052 - 28), which iDrive leaves alone while Android Auto is in front (car 2026-11-19)
 * The program ends with _exit(): returning through NvKdLaunch crashed in the libraries' cleanup (car 2026-11-19).
 */
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#include "libavcodec/avcodec.h"
#include "libavcodec/vdpau.h"
#include "libavutil/cpu.h"
#include "libavutil/pixdesc.h"
#include "nbt_hwdec.h"
#include "nbt_panel_font.h"
#include "nbt_boot_picture.h"
#include "nbt_picture_stale.h"
#include "nbt_screen_nav.h"
#include "nbt_sn_readback.h"

#define RT_DIR "/var/opt/hmi/data/rw/NbtAndroidAutoRT"
#define HIDDEN_FILE "/fs/ram3/nbt-aa-hidden"
#define NO_REVERSE_VIEW "/fs/ram3/nbt-aa-no-reverse-view"   /* the plugin: coded without a camera and a parking display */
#define BEHIND_FILE "/fs/ram3/nbt-aa-behind"   /* the plugin's behind(): the picture behind iDrive's window */
#define STATE_FILE "/fs/ram3/nbt-aa-state"
#define LAYER_VIDEO 1052
#define STREAM_ID (-28)   /* -> layer 1024, EARLYVIDEO */

/* ---- the car's interfaces ---- */

struct conf_video {   /* INvVideo::CConfVideo, 13 words */
    uint32_t width, height;
    float aspect, fps;
    uint32_t word4, decoder, word6, word7, word8, value_lo, value_hi, surfaces;
    int32_t stream_id;
};
struct rect {
    uint32_t left, top, right, bottom;
};

typedef int (*nv_init_fn)(void*);
typedef int (*nv_open_fn)(void*, void**, void*, void*, void*);
typedef int (*nv_configure_fn)(void*, void*, const struct conf_video*);
typedef int (*nv_frame_fn)(void*, void*, int, const uint8_t* const*, const uint32_t*, int64_t, int, void*);
typedef int (*nv_rect_fn)(void*, void*, const struct rect*);
typedef int (*nv_buffer_fn)(void*, void**, uint32_t, uint32_t, float, int);
typedef int (*nv_render_fn)(void*, void*, void*, uint8_t*);
typedef int (*nv_stream_fn)(void*, void*, void**, uint32_t);
typedef int (*nv_handle_fn)(void*, void*);   /* VideoClose(h), VideoBufferDestroy(b), VideoStreamDestroy(h) */
/* VideoDecode(h, CBitStreamList* ({data, size} pairs), count, pts, bool, nvh264bspPictureDecode*, reference table
 * (8 bytes per row, the surface first), rows, surface in/out: -1 = take a free one and keep it, else decode into it) */
typedef int (*nv_decode_fn)(void*, void*, const void*, uint32_t, int64_t, int, void*, void**, uint32_t, void**);
/* NVVAVideoSurfaceGetBits(surface, mode, planes[3], strides[3]): read a decoded NVVA video surface back to host RAM
 * (mode 0 = NV12, mode 1 = YV12: Y in planes[0], V in planes[1], U in planes[2]; returns 1 on success, 0 on failure) */
typedef int (*nv_get_bits_fn)(void*, int, void**, uint32_t*);
/* _NVVAVideoSurfaceGetLayout: diagnostic layout fields of an NVVA video surface (11 non-NULL output pointers) */
typedef int (*nv_get_layout_fn)(void*, uint32_t*, uint32_t*, uint64_t*, uint64_t*, uint64_t*, void**, uint32_t*,
                                uint64_t*, uint64_t*, uint64_t*, uint64_t*);
/* Direct NVVA 2D memfetch (top-half luma ROI readback, 300 KB vs 900 KB) */
typedef void (*nvva_memfetch2d_fn)(void*, uint64_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t,
                                   uint32_t, uint32_t, void*);
typedef uint32_t (*nvva_sem_acq_fn)(void*, void*);
typedef void (*nvva_sem_rel_fn)(void*, void*, uint32_t);
typedef void (*nvva_kickoff_fn)(void*);
typedef void* (*wal_create_fn)(void);
typedef void* (*wal_listen_fn)(void* listener);
typedef void (*wal_place_fn)(void*, unsigned long, unsigned long, unsigned long, unsigned long, unsigned long);
typedef void (*wal_order_fn)(void*, const void*, unsigned long);
typedef void (*wal_visible_fn)(void*, unsigned long, int);
/* WalHmiInterface::setViewport(window, x, y, w, h) and resetViewport(window) (libwal_nvidia; WalServer logs "viewport
 * changed %d: [x/y w/h] => [x/y w/h]"): the part of the window's picture it shows. The NBT project's main-menu badge
 * (2026-12-07, car-tested) showed a part of our stream over iDrive so; here the stability notice */
typedef void (*wal_viewport_fn)(void*, unsigned long, unsigned long, unsigned long, unsigned long, unsigned long);
typedef void (*wal_unview_fn)(void*, unsigned long);

enum { NV_INIT = 0, NV_OPEN = 2, NV_CLOSE = 3, NV_CONFIGURE = 4, NV_FRAME = 5, NV_DECODE = 6, NV_SOURCE = 12,
       NV_DEST = 13, NV_BUFFER = 14, NV_BUFFER_DESTROY = 15, NV_RENDER = 16, NV_STREAM = 17, NV_STREAM_FLUSH = 18,
       NV_STREAM_DESTROY = 20 };
enum { FORMAT_NV12 = 1, PICTURE_FRAME = 3, BUFFERS = 3, SURFACES = 4 };
/* hardware decoding: CConfVideo decoder type 3 = H.264 (NVVADecoderCreate with 16 reference frames), the library's
 * most surfaces (1-20); our handles 1..g_hw.surfaces stand for the stream's in FFmpeg's VDPAU frames */
enum { DECODER_H264 = 3, HW_HANDLES = 20, HW_GIVE_UP = 10 };

static void* nv_method(void* obj, int index) { return (*(void***)obj)[index]; }

/* Serializes all libnmsdk INvVideo / NVVA calls (g_car.nv methods, sub_mixer, NVVAVideoSurfaceGetBits, nvvaMemfetch2D)
 * ONLY while hardware surface readback is active (g_nv_lock_on == 1: CarPlay + --hw + readback on + Waze
 * screennav/speedlimit on). CNvVideoKDWM executes every INvVideo call synchronously (QueueTaskAndWait) on one worker
 * thread and writes to NVVA's GPU DMA channel (device + 0x534) without internal locking (car 2026-12-16: unlocked
 * concurrent GetBits wedged VideoRenderFrame with 0x80190053 after ~17 s). When g_nv_lock_on == 0, nv_lock / nv_unlock
 * are no-ops (same pattern as ui_lock). Always a leaf lock: never acquire g_ui, g_box.lock or g_sn.lock inside it. */
static pthread_mutex_t g_nv_lock = PTHREAD_MUTEX_INITIALIZER;
static volatile int g_nv_lock_on;
static int nv_lock(void)
{
    if (!g_nv_lock_on)
        return 0;
    pthread_mutex_lock(&g_nv_lock);
    return 1;
}
static void nv_unlock(int locked)
{
    if (locked)
        pthread_mutex_unlock(&g_nv_lock);
}

/* ICallback for VideoOpen: nothing to report with decoder type 0, every method returns 0 */
static int callback_nothing(void) { return 0; }
static void* g_callback_methods[32];
static struct { void** methods; } g_callback = {g_callback_methods};

/* ---- state ---- */

static struct {
    const char* input;
    const char* ready;
    int width, height, bench;
    long stale_ms, repeat_ms;
    int rows;   /* 0 = the whole picture */
    int hw;     /* --hw */
    int hwscale; /* --hw-scale: hardware decoding with --rows into stream buffers of the whole coded height (scaled twice) */
} g_opt = {0, 0, 1280, 480, 0, 5000, 50, 0, 0, 0};
/* the car's stream, also when the phone is asked for 30 (decoder.30fps): below 32 the car holds every picture for two
 * refreshes, and with that the picture stopped for good at the start, each call waiting its 3 s (VideoFrame 0x800f0053,
 * VideoDecode 0x80110053; 3 cars, every log with 30: discussion 418, JayJay 173 and 281). Phones that send 30 run on 60. */
enum { STREAM_FPS = 60 };

/* rows of a decoded picture that are shown */
static int shown_rows(int height) { return g_opt.rows && height > g_opt.rows ? g_opt.rows : height; }

static volatile sig_atomic_t g_quit;

static struct {
    void* lib;   /* libnmsdk.so */
    void* nv;
    nv_get_bits_fn get_bits;       /* NVVAVideoSurfaceGetBits (0 if absent) */
    nv_get_layout_fn get_layout;   /* _NVVAVideoSurfaceGetLayout (diagnostic log only) */
    nvva_memfetch2d_fn memfetch2d; /* nvvaMemfetch2D (top-half luma ROI fast path) */
    nvva_sem_acq_fn sem_acq;       /* nvvaSemaphoreAcquire */
    nvva_sem_rel_fn sem_rel;       /* nvvaSemaphoreRelease */
    nvva_kickoff_fn kickoff;       /* dmaKickoff */
    void* stream;
    void* buffers[BUFFERS];
    int w, h, buf_w, out_h, ready;
    void* wal;
    wal_place_fn place;
    wal_order_fn order;
    wal_visible_fn visible;
    wal_viewport_fn viewport;   /* 0: the notice only over the phone's picture */
    wal_unview_fn unview;
    unsigned long window;
} g_car;

/* three NV12 pictures: one being written, the newest finished one, one being shown; with --hw the decoded surface
 * instead (the frame is held so FFmpeg does not decode into its surface while it may still be shown) */
struct picture {
    uint8_t* y;
    uint8_t* uv;
    AVFrame* hw;
    void* surface;
    unsigned long number;
};
static struct {
    struct picture pic[3];
    int writing, newest, showing, fresh;
    int pause_req, paused, clear_have;
    volatile int have;   /* the display thread has a picture it could present again (the notice alone over iDrive) */
    pthread_mutex_t lock;
    pthread_cond_t posted;
    pthread_cond_t state;
} g_box = {.writing = 0, .newest = 1, .showing = 2, .lock = PTHREAD_MUTEX_INITIALIZER,
           .state = PTHREAD_COND_INITIALIZER};
/* g_box.posted is made in main(): it waits on CLOCK_MONOTONIC (the display thread's timed wait) */
static clockid_t g_wait_clock = CLOCK_MONOTONIC;   /* the clock that wait really counts on (main()) */

static struct {
    volatile int shown;   /* -1 not set yet */
    long long refresh_at, hide_from, last_picture, state_read, stopped_since;
    long long away_at;   /* the last moment our page was not on the screen (nbt_picture_stale.h) */
    int running, stale_said;
    long long last_alive;   /* the phone's last keep-alive (CP_ALIVE): its last picture stands */
    int behind;   /* shown behind iDrive's window */
} g_win = {-1, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0};

/* the window and the subpicture are changed by the main thread (window_policy, a new or reconfigured stream, the end
 * of a session) and by the notice thread (notice_apply): one at a time. Taken before g_box.lock, never after it.
 * Only when the notice thread was started (a new version was being checked when this program started, run()):
 * otherwise ui_lock / ui_unlock do nothing and everything runs as without the notice. */
static pthread_mutex_t g_ui = PTHREAD_MUTEX_INITIALIZER;
static pthread_t g_notice_thread;
/* the notice thread runs: set before the first ui_lock (run()), cleared by the thread itself as it ends (under g_ui),
 * so from then on, and with a proven version always, every notice check in the decoder is this one flag */
static volatile int g_notice_started;
static int g_notice_ran;       /* the notice thread was started: car_close joins it */
/* a new version was being checked as this program started (run(), before car_open): the only thing of the notice
 * looked at otherwise, so a proven version runs none of it, not even the window library lookups */
static int g_notice_check;
/* 1: locked (the notice thread runs); give it to ui_unlock */
static int ui_lock(void)
{
    if (!g_notice_started)
        return 0;
    pthread_mutex_lock(&g_ui);
    return 1;
}
static void ui_unlock(int locked)
{
    if (locked)
        pthread_mutex_unlock(&g_ui);
}

/* statistics per interval (the display thread's part under g_box.lock), logged every 5 s: received = access units
 * from the FIFO (pictures the phone sent), decoded = pictures the decoder returned (counted when the call, VideoDecode
 * with --hw included, has come back), shown = new pictures the car took (VideoFrame / VideoRenderFrame succeeded),
 * repeated = the last picture again, replaced = decoded but never shown (a newer one came first) */
static struct {
    long long since;
    unsigned long received, decoded, errors, replaced, shown, hidden, repeated, present_errors;
    long long decode_us, decode_max, upload_us, upload_max;
    unsigned long total;
} g_stat;

/* pictures shown since the start (repeats not counted) and decoded stream size, for the frame rate overlay
 * (decoder.showfps); under g_box.lock */
static unsigned long g_fps_shown;
static int g_fps_w, g_fps_h;

static AVCodecContext* g_dec;
static AVFrame* g_frame;

static struct {
    int active;                       /* this stream is decoded by the car */
    int failed;                       /* not for this program any more: the CPU path */
    int surfaces;                     /* the car has this many for the stream (hw_surfaces) */
    int taken;                        /* so many given out, one for each new handle; lost when that picture failed */
    int reconf_first;                 /* log the first picture decoded after an in-place stream reconfigure */
    AVVDPAUContext* ctx;
    void* surf[HW_HANDLES + 1];       /* the car's surface for each handle, 0 = none yet */
    void* table[2 * (HW_HANDLES + 1)];/* reference table for VideoDecode: row = handle */
    volatile int in_use[HW_HANDLES + 1];
    uint8_t token[HW_HANDLES + 1];
    uint8_t bsp[BSP_SIZE];
    unsigned long pictures, errors, in_a_row;
    int64_t pts;
} g_hw;

/* ---- helpers ---- */

static long long now_us(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000000 + t.tv_nsec / 1000;
}
static long long now_ms(void) { return now_us() / 1000; }

static void say(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
static void say(const char* fmt, ...)
{
    char line[400];
    va_list a;
    va_start(a, fmt);
    vsnprintf(line, sizeof(line), fmt, a);
    va_end(a);
    const long long ms = now_ms();
    printf("%5lld.%03lld %s\n", ms / 1000 % 100000, ms % 1000, line);
    fflush(stdout);
}

static long read_number(const char* path, long fallback)
{
    long v = fallback;
    FILE* f = fopen(path, "r");
    if (f) {
        if (fscanf(f, "%ld", &v) != 1)
            v = fallback;
        fclose(f);
    }
    return v;
}

static void on_signal(int sig)
{
    (void)sig;
    g_quit = 1;
}

/* ---- car: video and window ---- */

/* BMW's own video (window 1052: the camera, TV) has a stream open: the window server's events to every client
 * (wal::WalListener), its close included. Our first picture has to come after that close (window_policy_locked). */
static volatile int g_bmw_video;
static int g_bmw_heard;            /* those events come: without them nobody knows when it is closed */
static volatile int g_side;        /* the front side cameras (side_camera): 1 opening, 2 our stream handed back for them */
static void* g_wal_methods[16];
static struct { void** methods; } g_wal_listener = {g_wal_methods};
static void bmw_video(unsigned long id, int open)
{
    if (id != LAYER_VIDEO)
        return;
    g_bmw_video = open;
    say("BMW's video: stream %s", open ? "open" : "closed");
}
static void wal_created(void* self, unsigned long id) { (void)self; bmw_video(id, 1); }
static void wal_destroyed(void* self, unsigned long id) { (void)self; bmw_video(id, 0); }
/* the listener's methods: the two at their places in the library's own table, found by name, the rest do nothing.
 * 0: not there, no listener */
static int wal_methods(void* const* table, const void* created, const void* destroyed)
{
    int found = 0;
    for (int i = 0; i < 16; ++i)
        g_wal_methods[i] = (void*)callback_nothing;
    for (int i = 0; table && created && destroyed && i < 8; ++i) {   /* table[0], [1]: offset and type */
        if (table[2 + i] == created)
            g_wal_methods[i] = (void*)wal_created, ++found;
        if (table[2 + i] == destroyed)
            g_wal_methods[i] = (void*)wal_destroyed, ++found;
    }
    return found == 2;
}

static int car_open(void)
{
    void* lib = dlopen("libnmsdk.so", RTLD_NOW | RTLD_GLOBAL);
    void* (*get)(void) = lib ? (void* (*)(void))dlsym(lib, "_ZN8INvVideo10GetNvVideoEv") : 0;
    g_car.lib = lib;
    g_car.nv = get ? get() : 0;
    if (!g_car.nv) {
        say("video: libnmsdk.so not usable (%s)", lib ? "no INvVideo" : dlerror());
        return -1;
    }
    const int nvl = nv_lock();
    const int r = ((nv_init_fn)nv_method(g_car.nv, NV_INIT))(g_car.nv);
    nv_unlock(nvl);
    if (r < 0) {
        say("video: Init failed 0x%08x", r);
        return -1;
    }
    g_car.get_bits = (nv_get_bits_fn)dlsym(lib, "NVVAVideoSurfaceGetBits");
    g_car.get_layout = (nv_get_layout_fn)dlsym(lib, "_NVVAVideoSurfaceGetLayout");
    g_car.memfetch2d = (nvva_memfetch2d_fn)dlsym(lib, "nvvaMemfetch2D");
    g_car.sem_acq = (nvva_sem_acq_fn)dlsym(lib, "nvvaSemaphoreAcquire");
    g_car.sem_rel = (nvva_sem_rel_fn)dlsym(lib, "nvvaSemaphoreRelease");
    g_car.kickoff = (nvva_kickoff_fn)dlsym(lib, "dmaKickoff");

    void* wal = dlopen("/opt/sys/lib/libwal_nvidia.so", RTLD_NOW | RTLD_GLOBAL);
    if (!wal)
        wal = dlopen("libwal_nvidia.so", RTLD_NOW | RTLD_GLOBAL);
    wal_create_fn create = wal ? (wal_create_fn)dlsym(wal, "_ZN3wal15WalHmiInterface9createPtrEv") : 0;
    wal_listen_fn listen = wal ? (wal_listen_fn)dlsym(wal, "_ZN3wal15WalHmiInterface9createPtrERNS_11WalListenerE") : 0;
    if (create) {
        g_car.place = (wal_place_fn)dlsym(wal, "_ZN3wal15WalHmiInterface24setWindowPositionAndSizeEmmmmm");
        g_car.order = (wal_order_fn)dlsym(wal, "_ZN3wal15WalHmiInterface9setZOrderEPKNS0_12OrderTypeDefEm");
        g_car.visible = (wal_visible_fn)dlsym(wal, "_ZN3wal15WalHmiInterface10setVisibleEmb");
        if (g_notice_check) {
            g_car.viewport = (wal_viewport_fn)dlsym(wal, "_ZN3wal15WalHmiInterface11setViewportEmmmmm");
            g_car.unview = (wal_unview_fn)dlsym(wal, "_ZN3wal15WalHmiInterface13resetViewportEm");
            if (!g_car.viewport || !g_car.unview) {
                g_car.viewport = 0;
                say("window: no setViewport / resetViewport in libwal_nvidia.so: the notice only over the phone's "
                    "picture");
            }
        }
        g_bmw_heard = listen && wal_methods((void* const*)dlsym(wal, "_ZTVN3wal11WalListenerE"),
                                            dlsym(wal, "_ZN3wal11WalListener16evtWindowCreatedEm"),
                                            dlsym(wal, "_ZN3wal11WalListener18evtWindowDestroyedEm"));
        if (g_car.place && g_car.order && g_car.visible)
            g_car.wal = g_bmw_heard ? listen(&g_wal_listener) : create();
    }
    if (!g_car.wal)
        say("window: libwal_nvidia.so not usable, the picture cannot be shown");
    g_car.window = (unsigned long)(LAYER_VIDEO + STREAM_ID);
    return 0;
}

static void panel_open(void);
static void panel_reset_for_reconfigure(void);
static void sub_mixer(int w, int h, int buf_w, int out_h);
static void display_pause(void);
static void display_resume(void);
static void display_sync(void);

/* the stream, sized like the first picture: decoder 0 = pictures from VideoFrame, DECODER_H264 = from VideoDecode;
 * source = the part of the picture shown, destination = where it goes in the stream's buffers (both 0 = the whole
 * picture); out_h = the height of those buffers (the window shows a whole buffer), h for the whole picture */
static void car_release(int streamed);
static unsigned long g_turn;       /* the stream's buffer for the next picture */
static int g_handed_back;          /* a stream of this process was closed before */
enum { CVIDEO_CAPTURE_AT = 0x5c };

static int car_stream_with(int w, int h, uint32_t decoder, uint32_t surfaces, const struct rect* source,
                           const struct rect* destination, int out_h)
{
    for (int i = 0; i < 32; ++i)
        g_callback_methods[i] = (void*)callback_nothing;
    static uint8_t decoder_conf[32];
    void* nv = g_car.nv;
    int nvl = nv_lock();
    int r = ((nv_open_fn)nv_method(nv, NV_OPEN))(nv, &g_car.stream, &g_callback, 0, decoder_conf);
    nv_unlock(nvl);
    if (r < 0 || !g_car.stream) {
        say("video: VideoOpen failed 0x%08x", r);
        return -1;
    }
    /* VideoOpen leaves this field as the heap had it and VideoClose destroys what it points to: in a second stream that
     * ended the program and the head unit reset (PCichowczyc's F11, discussion 120) */
    if (g_handed_back)
        *(void**)((uint8_t*)g_car.stream + CVIDEO_CAPTURE_AT) = 0;
    g_turn = 0;
    const struct conf_video conf = {(uint32_t)w, (uint32_t)h, 1.0f, (float)STREAM_FPS, 0, decoder, 0, 0, 0, 50000000u, 0,
                                    surfaces, STREAM_ID};
    nvl = nv_lock();
    r = ((nv_configure_fn)nv_method(nv, NV_CONFIGURE))(nv, g_car.stream, &conf);
    nv_unlock(nvl);
    if (r < 0) {
        say("video: VideoConfigure failed 0x%08x", r);
        car_release(0);
        return -1;
    }
    sub_mixer(w, h, w, out_h);
    for (int i = 0; i < BUFFERS; ++i) {
        nvl = nv_lock();
        r = ((nv_buffer_fn)nv_method(nv, NV_BUFFER))(nv, &g_car.buffers[i], (uint32_t)w, (uint32_t)out_h, 0.0f, 0);
        nv_unlock(nvl);
        if (r < 0) {
            say("video: VideoBufferCreate failed 0x%08x", r);
            car_release(0);
            return -1;
        }
    }
    nvl = nv_lock();
    r = ((nv_stream_fn)nv_method(nv, NV_STREAM))(nv, g_car.stream, g_car.buffers, BUFFERS);
    nv_unlock(nvl);
    if (r < 0) {
        say("video: VideoStreamCreate failed 0x%08x", r);
        car_release(-1);
        return -1;
    }
    const struct rect all = {0, 0, (uint32_t)w, (uint32_t)h};
    nvl = nv_lock();
    ((nv_rect_fn)nv_method(nv, NV_SOURCE))(nv, g_car.stream, source ? source : &all);
    ((nv_rect_fn)nv_method(nv, NV_DEST))(nv, g_car.stream, destination ? destination : &all);
    nv_unlock(nvl);
    const int ui = ui_lock();
    g_car.w = w;
    g_car.h = h;
    g_car.buf_w = w;
    g_car.out_h = out_h;
    g_car.ready = 1;
    {   /* for native_service: a car stream was set up in this boot (another nbt_decoder would need a reboot) */
        const int fd = open("decoder.streamed", O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd >= 0)
            close(fd);
    }
    say("video: stream %dx%d (buffers %dx%d) at %d fps, id %d, %s (window %lu, %dx%d on the display)", w, h, w, out_h,
        STREAM_FPS, STREAM_ID, decoder ? "decoded by the car" : "pictures from the CPU", g_car.window, g_opt.width,
        g_opt.height);
    panel_open();
    ui_unlock(ui);
    return 0;
}

static int car_stream(int w, int h) { return car_stream_with(w, h, 0, SURFACES, 0, 0, h); }

/* behind iDrive's window (its z is its id, 256; the lower one is in front) and before its map and camera windows (511 on,
 * dumpWindowIds in the car's log 2026-12-22): where BMW has its own video, seen through the page (aa_entry_plugin.cpp,
 * behind()) */
enum { Z_BEHIND = 300 };

static void window_set(int show)
{
    if (!g_car.wal)
        return;
    if (show) {
        /* OrderTypeDef (libwal_nvidia setZOrder): window id, then the z value as 16 bits; sent to WalServer. z 64, not 0:
         * another NBT project (2026-11-26) found z 0 has side effects in WalServer and uses 64 */
        const struct { uint32_t id; uint16_t z, pad; } order = {(uint32_t)g_car.window, g_win.behind ? Z_BEHIND : 64, 0};
        g_car.place(g_car.wal, g_car.window, 0, 0, (unsigned long)g_opt.width, (unsigned long)g_opt.height);
        g_car.order(g_car.wal, &order, 1);
    }
    g_car.visible(g_car.wal, g_car.window, show);
}

/* the stream, its buffers and the decoder handed back (2026-11-24). The stream lives in the window server
 * (kdCreateStreamNV, buffers in our memory) and, as it looks, does not end with the process: car, unplug the iPhone,
 * restart the service, plug it in: the next nbt_decoder's stream (same id) showed garbage and the head unit went
 * down. streamed: 1 VideoStreamCreate worked; 2 and the program goes on (stream_back): in the order of BMW's own
 * dev-nvideocapture then, the buffers back from the window server first. Without that the next stream stopped after a few
 * pictures (VideoDecode 0x80110053; PCichowczyc's F11, discussion 120). -1 VideoStreamCreate failed, maybe only because it took
 * longer than decoder.timeout: the library goes on with it and reads our buffers. VideoClose waits for that, so it comes first
 * (2012 software, MrMobbss's F10, issue 348: eight cores alike, with buffers[0] already 0) */
static void car_release(int streamed)
{
    void* nv = g_car.nv;
    int r1 = 0, r2 = 0, r3 = 0;
    const int nvl = nv_lock();
    if (streamed < 0) {
        r3 = ((nv_handle_fn)nv_method(nv, NV_CLOSE))(nv, g_car.stream);
        if (r3 < 0) {
            say("video: VideoStreamCreate still runs (close 0x%08x), ending", r3);
            _exit(3);
        }
        g_car.stream = 0;
    } else if (streamed == 2)
        ((nv_handle_fn)nv_method(nv, NV_STREAM_FLUSH))(nv, g_car.stream);
    else if (streamed)
        r1 = ((nv_handle_fn)nv_method(nv, NV_STREAM_DESTROY))(nv, g_car.stream);
    for (int i = 0; i < BUFFERS; ++i)
        if (g_car.buffers[i]) {
            const int r = ((nv_handle_fn)nv_method(nv, NV_BUFFER_DESTROY))(nv, g_car.buffers[i]);
            if (r < 0)
                r2 = r;
            g_car.buffers[i] = 0;
        }
    if (streamed == 2)
        r1 = ((nv_handle_fn)nv_method(nv, NV_STREAM_DESTROY))(nv, g_car.stream);
    if (g_car.stream)
        r3 = ((nv_handle_fn)nv_method(nv, NV_CLOSE))(nv, g_car.stream);
    nv_unlock(nvl);
    g_car.stream = 0;
    g_car.ready = 0;
    g_handed_back = 1;
    say("video: stream closed (stream 0x%08x, buffers 0x%08x, close 0x%08x)", r1, r2, r3);
}

/* the trip computer box is in the stream's mixer (panel code), and a VideoRenderFrame failed while it was */
static volatile int g_sub_live, g_sub_failed;

static pthread_t g_display;
static int g_display_started;
static void sn_hw_drain(void);
static int sn_readback_active(void);
static void sn_rb_trigger_fallback(const char* why);

/* before the program ends: the notice and display threads stopped, the window hidden, the stream closed */
static void car_close(void)
{
    g_quit = 1;
    const int notice = g_notice_ran;
    if (notice) {   /* it looks at g_quit at least every 250 ms */
        pthread_join(g_notice_thread, 0);
        g_notice_started = g_notice_ran = 0;
    }
    if (g_display_started) {
        pthread_mutex_lock(&g_box.lock);
        pthread_cond_broadcast(&g_box.posted);
        pthread_mutex_unlock(&g_box.lock);
        pthread_join(g_display, 0);
        g_display_started = 0;
    }
    sn_hw_drain();
    g_nv_lock_on = 0;
    if (!g_car.ready)
        return;
    if (notice && g_car.wal && g_car.unview)   /* the notice's part of the picture, if it was shown alone */
        g_car.unview(g_car.wal, g_car.window);
    window_set(0);
    car_release(1);
}

/* --hw: show a surface the car decoded (no copy) */
static void car_present_surface(const struct picture* p, int repeat)
{
    uint8_t params[64];
    memset(params, 0, sizeof(params));
    params[0] = PICTURE_FRAME;
    memcpy(params + 0xc, &p->surface, sizeof(p->surface));   /* the surface to show (0 = the one VideoFrame filled) */
    params[0x14] = 1;
    const long long t0 = now_us();
    const int nvl = nv_lock();
    const int r = ((nv_render_fn)nv_method(g_car.nv, NV_RENDER))(g_car.nv, g_car.buffers[g_turn++ % BUFFERS], g_car.stream,
                                                                params);
    nv_unlock(nvl);
    const long long dt = now_us() - t0;
    if (r < 0 && !g_stat.present_errors)   /* the first in 5 s, stats_maybe counts them */
        say("video: VideoRenderFrame failed 0x%08x (picture %lu, surface %p)", r, p->number, p->surface);
    if (r < 0 && g_sub_live)
        g_sub_failed = 1;
    {
        static int rb_render_fail;
        if (r < 0) {
            if (sn_readback_active() && ++rb_render_fail >= 2)
                sn_rb_trigger_fallback("VideoRenderFrame failed during readback");
        } else {
            rb_render_fail = 0;
        }
    }
    pthread_mutex_lock(&g_box.lock);
    if (r < 0)
        ++g_stat.present_errors;
    else if (repeat)
        ++g_stat.repeated;
    else {
        ++g_stat.shown;
        ++g_fps_shown;
    }
    g_stat.upload_us += dt;
    if (dt > g_stat.upload_max)
        g_stat.upload_max = dt;
    pthread_mutex_unlock(&g_box.lock);
}

/* upload and present one picture; the buffer turns over with every picture the car took */
static void car_present(const struct picture* p, int repeat)
{
    static unsigned long presented;
    if (p->surface) {
        car_present_surface(p, repeat);
        return;
    }
    const uint8_t* planes[3] = {p->y, p->uv, 0};
    const uint32_t pitches[3] = {(uint32_t)g_car.w, (uint32_t)g_car.w, 0};
    const int64_t pts = (int64_t)++presented * 1000000 / STREAM_FPS;   /* every hand-over, repeats too */
    const long long t0 = now_us();
    int nvl = nv_lock();
    int r = ((nv_frame_fn)nv_method(g_car.nv, NV_FRAME))(g_car.nv, g_car.stream, FORMAT_NV12, planes, pitches, pts,
                                                         PICTURE_FRAME, 0);
    nv_unlock(nvl);
    const long long dt = now_us() - t0;
    if (r < 0) {
        if (!g_stat.present_errors)
            say("video: VideoFrame failed 0x%08x after %lld ms (picture %lu)", r, dt / 1000, p->number);
        pthread_mutex_lock(&g_box.lock);
        ++g_stat.present_errors;
        pthread_mutex_unlock(&g_box.lock);
        return;
    }
    uint8_t params[64];
    memset(params, 0, sizeof(params));
    params[0] = PICTURE_FRAME;
    params[0x14] = 1;   /* set on the car since the first working picture; its meaning is not traced in the library */
    nvl = nv_lock();
    r = ((nv_render_fn)nv_method(g_car.nv, NV_RENDER))(g_car.nv, g_car.buffers[g_turn++ % BUFFERS], g_car.stream, params);
    nv_unlock(nvl);
    if (r < 0 && !g_stat.present_errors)
        say("video: VideoRenderFrame failed 0x%08x (picture %lu)", r, p->number);
    if (r < 0 && g_sub_live)
        g_sub_failed = 1;
    pthread_mutex_lock(&g_box.lock);
    if (r < 0)
        ++g_stat.present_errors;
    else if (repeat)
        ++g_stat.repeated;
    else {
        ++g_stat.shown;
        ++g_fps_shown;
    }
    g_stat.upload_us += dt;
    if (dt > g_stat.upload_max)
        g_stat.upload_max = dt;
    pthread_mutex_unlock(&g_box.lock);
}


/* ---- trip computer box (2026-11-23; shown per "Show info overlay" in iDrive) ----
 * User: instead of iDrive's split screen, a box over Android Auto at x 880, y 100, 380 x 136 with the trip computer (20 px from the right edge, icons before the values).
 * Car 2026-11-23, a stream of its own for the box: (1) in this process it took over Android Auto's window (only its
 * top-left 280 x 100 was left, as the reference decoder's 64x64 stream created first was taken over by the real one);
 * (2) in a process of its own it never showed, with stream id -27 or 0 (slog: window 1052=VIDEO placed at 1000/120,
 * 280/100, visible, z 1, nothing on screen): a window shows the stream its owner accepts (kdAcceptClientStreamNV), and
 * 1052 belongs to another application (conn 151586_2).
 * Then a WAL sprite (2026-11-23 to 11-26, a process of its own, nbt_decoder --panel). Removed: the head unit went down
 * on 2026-11-26 19:40 with "NVRM: PUSHER RESERVED CMD ERROR", Fifo Parse Error on channel 1 (WalServer); in
 * WalServer's GPU command ring (NVshm_44) a later command batch had been written into the middle of our sprite's
 * pixel upload (the 2D engine's SIFC data, ~60 % of the ring each second): two writers in one ring.
 * Now libnmsdk's subpicture (2026-11-26): our own stream's video mixer blends it into every picture in
 * VideoRenderFrame, in our process's GPU channel; the WalServer only sees the finished buffers, as before. Traced in
 * libnmsdk.so (2014):
 *   - SubPictureConfigure (method 21, {width, height}): an NVVA output surface of that size for the stream
 *   - SubPicturePalette (22): 16 entries of Y, Cr, Cb bytes, converted to RGB with alpha 255
 *   - SubPictureFrame (23, h, format (unused), bits, start, end, 0): NVVAOutputSurfacePutBitsIndexed of the whole
 *     surface, one byte per pixel, alpha in the high 4 bits and the palette index in the low 4, pitch = width; sets
 *     the stream's subpicture flag. VideoRenderFrame adds the surface as a layer over the whole picture (no source or
 *     destination rectangle) while start <= the stream's time <= end (unsigned 64 bit; without a clock the start
 *     itself)
 *   - SubPictureAbort (24) clears the flag; SubPictureEnd / Display / RegisterSubPictureAsync only trace (unsupported)
 *   - but the stream's mixer is created without room for a layer: see sub_mixer, which replaces it
 * So the subpicture is as large as the stream's buffers (1280 x 480 for the full window, one byte per pixel, 600 KB
 * per upload) with the box in it and the rest transparent; uploaded only when the box's picture changed (at most once
 * a second; the video itself is 0.9 MB per picture on the CPU path). It shows and hides with Android Auto's window by
 * itself, and also with hardware decoding. No box if the buffers are not the window's size (it would be scaled).
 * Position in the window: decoder.panelx / decoder.panely (default 875 + 384 - the box's width / 96: the right edge;
 * with the phone's navigation bar on the right, the left edge; "Alternative overlay position": next to the bar, see
 * g_lay).
 * Data: /fs/ram3/nbt-aa-tripkombi (nbt_knob, from the cluster: trip start, duration, distance, averages) and
 * /fs/ram3/nbt-aa-trip (HMI plugin, CDS: range, tank, temperatures, instantaneous consumption, averages as fallback).
 *   12:04        44 min        30 km
 *   7.4 L/100km           42.1 km/h
 *   833 km        52 L        0.7 L/h (stationary) / 6.3 L/100km (moving)
 *   11.5°C    E 80°    O 73°    B 85%
 * White text on a translucent black background. Shown while Android Auto's window is shown full width and
 * /fs/ram3/nbt-aa-panel-off does not exist ("Show info overlay" in iDrive). */
#define PANEL_OFF_FILE "/fs/ram3/nbt-aa-panel-off"
#define TRIP_KOMBI_FILE "/fs/ram3/nbt-aa-tripkombi"
#define TRIP_CDS_FILE "/fs/ram3/nbt-aa-trip"
/* user 2026-11-23: icons before the values, 22 px font, 4 px between lines (380 x 136, x 880, 20 px from the right edge, 12 px inner padding); at y 100, corners rounded like Android Auto's (radius 12), 20 px font
 * at full precision ("-12.5°C  E 105°  O 120°  B 100%" and "1036 km  57 L  112.5 L/100km" fit), inner padding 16 px
 * left / right and 8 px top / bottom: 356 x 112 */
enum { PANEL_PAD_X = 12, PANEL_PAD_Y = 8 };
enum { PANEL_LINE = PANEL_FONT_HEIGHT + 4 };   /* line pitch: 31 px at 22 px */
enum { PANEL_X = 875, PANEL_Y = 96, PANEL_W = 384, PANEL_H = 2 * 8 + 4 * PANEL_LINE + PANEL_FONT_HEIGHT, PANEL_BG = 24, PANEL_FG = 235, PANEL_RADIUS = 16 };
/* small box (user 2026-11-23): "Widget size" in iDrive's Android Auto page, decoder.panelsize in RT_DIR (read when
 * the session starts): "full" = the full box; none (the default) or "small" = a third narrower (256 px, the right edge where the full box's
 * is, so x 1003), two pages of a title and four lines ("Trip": start, duration, distance, average consumption, average
 * speed; "Vehicle", "Car" until 2026-12-03: range, tank, instantaneous consumption, temperatures, battery), as tall as the full box,
 * page 2 while /fs/ram3/nbt-aa-panel-page2 exists (long NAV in nbt_knob cycled them until 2026-11-28); "trip" / "car" =
 * the same box with only that page. At the end of the title: the short-term average speed while it runs,
 * else (two pages only) two dots for the page (as Android Auto shows pages: top right, same size, the current one
 * white, the other grey). */
#define PANEL_PAGE2_FILE "/fs/ram3/nbt-aa-panel-page2"
enum { PANEL_PAGED_W = 256, PANEL_PAGED_H = PANEL_H, PANEL_H_MAX = PANEL_H };

static struct {
    int ok, have;
    volatile int shown;
    int w, h, paged, pages, page;          /* size (PANEL_W x PANEL_H, or small), pages 1 or 2, page 1 or 2 */
    uint8_t draw[PANEL_W * PANEL_H_MAX];   /* coverage over PANEL_BG, rows of w */
    long long text_at;
} g_panel;

/* our own icons (scripts/gen_panel_font.py), characters 1..12 in the strings */
#define I_CLOCK "\x01"
#define I_STOPWATCH "\x02"
#define I_ROAD "\x03"
#define I_PUMP "\x04"
#define I_GAUGE "\x05"
#define I_RANGE "\x06"
#define I_CAN "\x07"
#define I_DROP "\x08"
#define I_THERMO "\x09"
#define I_COOLANT "\x0a"
#define I_OIL "\x0b"
#define I_BATTERY "\x0c"
static int panel_glyph(unsigned char c)
{
    return c >= 32 && c <= 126 ? c - 32 : c == 0xb0 ? 95 : c >= 1 && c <= 12 ? 95 + c : '?' - 32;
}

static int panel_width(const char* t)
{
    int w = 0;
    for (; *t; ++t)
        w += panel_glyphs[panel_glyph((unsigned char)*t)].advance;
    return w;
}

/* align: 0 left at x, 1 centred on x, 2 right at x */
static void panel_text_at(const char* t, int x, int top, int align)
{
    x -= align == 1 ? panel_width(t) / 2 : align == 2 ? panel_width(t) : 0;
    for (; *t; ++t) {
        const int g = panel_glyph((unsigned char)*t);
        const unsigned char* bits = panel_bits + panel_glyphs[g].offset;
        const int gw = panel_glyphs[g].width, gx = x + panel_glyphs[g].left;
        for (int row = 0; row < PANEL_FONT_HEIGHT; ++row) {
            const int y = top + row;
            if (y < 0 || y >= g_panel.h)
                continue;
            for (int col = 0; col < gw; ++col) {
                const int px = gx + col;
                const unsigned a = bits[row * gw + col];
                if (px < 0 || px >= g_panel.w || !a)
                    continue;
                uint8_t* d = &g_panel.draw[y * g_panel.w + px];
                const unsigned v = PANEL_BG + (PANEL_FG - PANEL_BG) * a / 255;
                if (v > *d)
                    *d = (uint8_t)v;
            }
        }
        x += panel_glyphs[g].advance;
    }
}

static int panel_read(const char* path, char* buf, size_t size)
{
    buf[0] = 0;
    const int fd = open(path, O_RDONLY);
    if (fd < 0)
        return 0;
    const ssize_t n = read(fd, buf, size - 1);
    close(fd);
    buf[n > 0 ? n : 0] = 0;
    return n > 0;
}

/* "key=value" line of nbt_knob's file */
static int kombi_value(const char* text, const char* key, int* out)
{
    char k[24];
    snprintf(k, sizeof(k), "%s=", key);
    for (const char* p = text; (p = strstr(p, k)); ++p)
        if (p == text || p[-1] == '\n')
            return sscanf(p + strlen(k), "%d", out) == 1 && *out >= 0;
    return 0;
}

/* a number after "key": on the CDS line that starts with name */
static int cds_value(const char* text, const char* name, const char* key, double* out)
{
    const size_t n = strlen(name);
    for (const char* line = text; line && *line; line = strchr(line, '\n') ? strchr(line, '\n') + 1 : 0) {
        if (strncmp(line, name, n) || line[n] != ' ')
            continue;
        const char* end = strchr(line, '\n');
        char k[40];
        snprintf(k, sizeof(k), "\"%s\":", key);
        const char* p = strstr(line, k);
        if (!p || (end && p > end))
            return 0;
        return sscanf(p + strlen(k), "%lf", out) == 1;
    }
    return 0;
}

/* a filled circle (4 x 4 samples per pixel) in the drawing, level = brightness in percent of the text's */
static void panel_dot(double cx, double cy, double r, int level)
{
    for (int y = (int)(cy - r) - 1; y <= (int)(cy + r) + 1; ++y)
        for (int x = (int)(cx - r) - 1; x <= (int)(cx + r) + 1; ++x) {
            if (y < 0 || y >= g_panel.h || x < 0 || x >= g_panel.w)
                continue;
            int in = 0;
            for (int sy = 0; sy < 4; ++sy)
                for (int sx = 0; sx < 4; ++sx) {
                    const double dx = x + (sx + 0.5) / 4 - cx, dy = y + (sy + 0.5) / 4 - cy;
                    in += dx * dx + dy * dy <= r * r;
                }
            const unsigned v = PANEL_BG + (PANEL_FG - PANEL_BG) * level / 100 * in / 16;
            uint8_t* d = &g_panel.draw[y * g_panel.w + x];
            if (v > *d)
                *d = (uint8_t)v;
        }
}

/* paged box: the page's four lines (two values: one left, one right).
 * v = start, duration, distance, average consumption, average speed, range, tank, instantaneous consumption, outside,
 * coolant, oil, battery */
static void panel_pages(char v[12][40], const int top[4], int L, int R)
{
    static const signed char page[2][4][2] = {
        {{0, 1}, {2, -1}, {3, -1}, {4, -1}},    /* Trip */
        {{5, 6}, {7, -1}, {8, 11}, {9, 10}},    /* Car */
    };
    const int p = g_panel.page == 2;
    for (int line = 0; line < 4; ++line) {
        panel_text_at(v[(int)page[p][line][0]], R, top[line], 0);
        if (page[p][line][1] >= 0)
            panel_text_at(v[(int)page[p][line][1]], L, top[line], 2);
    }
}

static void panel_compose(void)
{
    char kombi[256], cds[1200];
    const int have_kombi = panel_read(TRIP_KOMBI_FILE, kombi, sizeof(kombi));
    const int have_cds = panel_read(TRIP_CDS_FILE, cds, sizeof(cds));
    if (!have_kombi && !have_cds)
        return;
    char a[40], b[40], c[40];
    char pg[12][40];   /* paged box: the values, in the order they appear on the pages */
    const int paged = g_panel.paged;
    int v, w;
    double x;
    memset(g_panel.draw, PANEL_BG, sizeof(g_panel.draw));
    const int L = g_panel.w - PANEL_PAD_X, M = g_panel.w / 2, R = PANEL_PAD_X;
    /* title line (user 2026-11-23): "Trip computer" and a rule from after it to the right padding, 2 px, at the height
     * of the lower-case letters' middle, a little dimmer than the text; the four value lines below it */
    {
        /* short-term average speed (user 2026-11-23): a long roller push (nbt_knob) creates /fs/ram3/nbt-aa-avgspeed
         * with its start time and removes it on the next one. From a new start on, driving.speedActual (CDS, km/h) is
         * integrated over time once a second (standing time counts, as in the trip computer's average) and shown at
         * the end of the title line, the rule ending before it. */
        char avg[40] = "";
        {
            static char started[32];
            static double km, secs;
            static long long last;
            char mark[32];
            if (panel_read("/fs/ram3/nbt-aa-avgspeed", mark, sizeof(mark))) {
                const long long now = now_ms();
                double speed;
                if (strcmp(mark, started)) {   /* a new start */
                    snprintf(started, sizeof(started), "%s", mark);
                    km = secs = 0;
                } else if (now - last > 0 && now - last < 5000) {
                    const double dt = (now - last) / 1000.0;
                    secs += dt;
                    if (cds_value(cds, "driving.speedActual", "speedActual", &speed) && speed > 0)
                        km += speed * dt / 3600.0;
                }
                last = now;
                if (secs >= 1)
                    snprintf(avg, sizeof(avg), I_GAUGE "%.1f km/h", km / secs * 3600.0);
                else
                    strcpy(avg, I_GAUGE "-- km/h");
                {   /* the cluster's overlay menu shows it (nbt_knob, 2026-12-03) */
                    char now_txt[24];
                    FILE* nf;
                    if (secs >= 1)
                        snprintf(now_txt, sizeof(now_txt), "%.1f\n", km / secs * 3600.0);
                    else
                        strcpy(now_txt, "--\n");
                    if ((nf = fopen("/fs/ram3/nbt-aa-avgspeed-now", "w")) != NULL) {
                        fputs(now_txt, nf);
                        fclose(nf);
                    }
                }
            } else {
                if (started[0])
                    unlink("/fs/ram3/nbt-aa-avgspeed-now");
                started[0] = 0;
            }
        }
        const char* const title = !paged ? "Trip computer" : g_panel.page == 2 ? "Vehicle" : "Trip";
        panel_text_at(title, R, PANEL_PAD_Y, 0);
        if (avg[0])
            panel_text_at(avg, L, PANEL_PAD_Y, 2);
        const int x0 = R + panel_width(title) + 10, y = PANEL_PAD_Y + PANEL_FONT_ASCENT - 7;
        int x1 = avg[0] ? L - panel_width(avg) - 10 : L;
        if (paged && g_panel.pages == 2 && !avg[0]) {   /* the page dots, right-aligned, centred on the rule */
            panel_dot(L - 4 - 16, y + 1, 4, g_panel.page == 2 ? 50 : 100);
            panel_dot(L - 4, y + 1, 4, g_panel.page == 2 ? 100 : 50);
            x1 = L - 24 - 10;
        }
        for (int row = y; row < y + 2; ++row)
            for (int col = x0; col < x1; ++col)
                g_panel.draw[row * g_panel.w + col] = (uint8_t)(PANEL_BG + (PANEL_FG - PANEL_BG) * 6 / 10);
    }
    const int top[4] = {PANEL_PAD_Y + PANEL_LINE, PANEL_PAD_Y + 2 * PANEL_LINE, PANEL_PAD_Y + 3 * PANEL_LINE,
                        PANEL_PAD_Y + 4 * PANEL_LINE};
    /* 1: trip start, duration, distance (cluster) */
    if (strstr(kombi, "start=") && sscanf(strstr(kombi, "start=") + 6, "%d:%d", &v, &w) == 2 && v >= 0)
        snprintf(a, sizeof(a), I_CLOCK "%d:%02d", v, w);
    else
        strcpy(a, I_CLOCK "--:--");
    int hours = 0, minutes;
    kombi_value(kombi, "hours", &hours);
    if (kombi_value(kombi, "minutes", &minutes) && hours > 0)
        snprintf(b, sizeof(b), I_STOPWATCH "%d:%02d h", hours, minutes);
    else if (kombi_value(kombi, "minutes", &minutes))
        snprintf(b, sizeof(b), I_STOPWATCH "%d min", minutes);
    else
        strcpy(b, I_STOPWATCH "-- min");
    if (kombi_value(kombi, "km", &v))
        snprintf(c, sizeof(c), I_ROAD "%d km", v);
    else
        strcpy(c, I_ROAD "-- km");
    if (paged) {
        strcpy(pg[0], a);
        strcpy(pg[1], b);
        strcpy(pg[2], c);
    } else {
        panel_text_at(a, R, top[0], 0);
        panel_text_at(b, M, top[0], 1);
        panel_text_at(c, L, top[0], 2);
    }
    /* 2: average consumption and speed (cluster, x0.1; CDS averageConsumption2 / averageSpeed2 otherwise) */
    if (kombi_value(kombi, "cons", &v) && v < 4095)
        snprintf(a, sizeof(a), I_PUMP "%d.%d L/100km", v / 10, v % 10);
    else if (cds_value(cds, "driving.averageConsumption", "averageConsumption2", &x))
        snprintf(a, sizeof(a), I_PUMP "%.1f L/100km", x);
    else
        strcpy(a, I_PUMP "-- L/100km");
    if (kombi_value(kombi, "speed", &v) && v < 4095)
        snprintf(b, sizeof(b), I_GAUGE "%d.%d km/h", v / 10, v % 10);
    else if (cds_value(cds, "driving.averageSpeed", "averageSpeed2", &x))
        snprintf(b, sizeof(b), I_GAUGE "%.1f km/h", x);
    else
        strcpy(b, I_GAUGE "-- km/h");
    if (paged) {
        strcpy(pg[3], a);
        strcpy(pg[4], b);
    } else {
        panel_text_at(a, R, top[1], 0);
        panel_text_at(b, L, top[1], 2);
    }
    /* 3: range, tank, instantaneous consumption. CDS engine.consumption is a counter, not a rate (car 2026-11-23: it
     * rises with the engine idling and wraps at 65536). Its unit is a guess: microlitres of fuel per count
     * (decoder.fuelscale: microlitres per count x 1000, default 1000), so L/h = counts per second x 0.0036. The rate is
     * taken over the last 5 s (one sample a second, each step unwrapped on its own); from 5 km/h on
     * (driving.speedActual) it is shown as L/100km. */
    if (cds_value(cds, "sensors.fuel", "range", &x))
        snprintf(a, sizeof(a), I_RANGE "%.0f km", x);
    else
        strcpy(a, I_RANGE "-- km");
    if (cds_value(cds, "sensors.fuel", "tanklevel", &x))
        snprintf(b, sizeof(b), I_CAN "%.0f L", x);
    else
        strcpy(b, I_CAN "-- L");
    {
        enum { SAMPLES = 6 };
        static long long when[SAMPLES];
        static long count[SAMPLES];
        static int n;
        static long scale = -1;
        if (scale < 0)
            scale = read_number(RT_DIR "/decoder.fuelscale", 1000);
        strcpy(c, I_DROP "-- L/h");
        if (cds_value(cds, "engine.consumption", "consumption", &x)) {
            if (n == SAMPLES) {
                memmove(when, when + 1, sizeof(when[0]) * (SAMPLES - 1));
                memmove(count, count + 1, sizeof(count[0]) * (SAMPLES - 1));
                --n;
            }
            when[n] = now_ms();
            count[n] = (long)x;
            ++n;
            long counts = 0;
            for (int i = 1; i < n; ++i)
                counts += (count[i] - count[i - 1]) & 0xffff;
            const double secs = n > 1 ? (when[n - 1] - when[0]) / 1000.0 : 0;
            if (secs >= 2.0) {
                const double lph = counts / secs * 0.0036 * scale / 1000.0;
                double speed = 0;
                if (cds_value(cds, "driving.speedActual", "speedActual", &speed) && speed >= 5)
                    snprintf(c, sizeof(c), lph / speed >= 0.9995 ? I_DROP "%.0f L/100km" : I_DROP "%.1f L/100km",
                             lph / speed * 100.0);   /* 100 and more (pulling away) without the decimal: fits */
                else
                    snprintf(c, sizeof(c), I_DROP "%.1f L/h", lph);
            }
        }
    }
    if (paged) {
        strcpy(pg[5], a);
        strcpy(pg[6], b);
        strcpy(pg[7], c);
    } else {
        /* "833 km  52 L  8.8 L/100km" does not fit at 380 px: the instantaneous consumption reads "L/100" then */
        if (R + panel_width(a) + 16 + panel_width(b) + 12 > L - panel_width(c)) {
            char* km = strstr(c, "L/100km");
            if (km)
                km[5] = 0;
        }
        panel_text_at(a, R, top[2], 0);
        panel_text_at(b, R + panel_width(a) + 16, top[2], 0);   /* tank right after range */
        panel_text_at(c, L, top[2], 2);
    }
    /* 4: outside, coolant, oil temperature, starter battery charge (CDS sensors.battery {"battery":N}, percent as
     * BimmerGestalt's apps read it, "ACC battery"; 255 = not known). Four items spread evenly over the line. */
    char d[40];
    double out_value = 0;
    const int have_out_value = cds_value(cds, "sensors.temperatureExterior", "temperatureExterior", &out_value);
    x = out_value;
    if (have_out_value)
        snprintf(a, sizeof(a), I_THERMO "%.1f\xb0" "C", x);
    else
        strcpy(a, I_THERMO "--\xb0" "C");
    if (cds_value(cds, "engine.temperature", "engine", &x))
        snprintf(b, sizeof(b), I_COOLANT "%.0f\xb0", x);
    else
        strcpy(b, I_COOLANT "--\xb0");
    if (cds_value(cds, "engine.temperature", "oil", &x))
        snprintf(c, sizeof(c), I_OIL "%.0f\xb0", x);
    else
        strcpy(c, I_OIL "--\xb0");
    if (cds_value(cds, "sensors.battery", "battery", &x) && x >= 0 && x < 255)
        snprintf(d, sizeof(d), I_BATTERY "%.0f%%", x);
    else
        strcpy(d, I_BATTERY "--%");
    if (paged) {
        strcpy(pg[8], a);
        strcpy(pg[9], b);
        strcpy(pg[10], c);
        strcpy(pg[11], d);
        panel_pages(pg, top, L, R);
        g_panel.have = 1;
        return;
    }
    const char* items[4] = {a, b, c, d};
    int total = 0;
    for (int i = 0; i < 4; ++i)
        total += panel_width(items[i]);
    if (L - R - total < 3 * 6 && have_out_value) {   /* hot engine and cold outside at 380 px: "-12°C" */
        snprintf(a, sizeof(a), I_THERMO "%.0f\xb0" "C", out_value);
        total = 0;
        for (int i = 0; i < 4; ++i)
            total += panel_width(items[i]);
    }
    {
        const int gap = (L - R - total) / 3;
        int xpos = R;
        for (int i = 0; i < 4; ++i) {
            panel_text_at(items[i], i == 3 ? L : xpos, top[3], i == 3 ? 2 : 0);
            xpos += panel_width(items[i]) + (gap > 4 ? gap : 4);
        }
    }
    g_panel.have = 1;
}

/* coverage of the box with rounded corners (PANEL_RADIUS), and of the same shape 1 px inside it: the difference is
 * the 1 px outline (user 2026-11-23); 4 x 4 samples per pixel */
static uint8_t g_corner[PANEL_W * PANEL_H_MAX], g_inner[PANEL_W * PANEL_H_MAX];
static int shape_samples(int col, int row, double inset)
{
    int in = 0;
    const double r = PANEL_RADIUS - inset;
    for (int sy = 0; sy < 4; ++sy)
        for (int sx = 0; sx < 4; ++sx) {
            const double x = col + (sx + 0.5) / 4, y = row + (sy + 0.5) / 4;
            const int W = g_panel.w, H = g_panel.h;
            if (x < inset || y < inset || x > W - inset || y > H - inset)
                continue;
            const double cx = x < PANEL_RADIUS ? PANEL_RADIUS : x > W - PANEL_RADIUS ? W - PANEL_RADIUS : x;
            const double cy = y < PANEL_RADIUS ? PANEL_RADIUS : y > H - PANEL_RADIUS ? H - PANEL_RADIUS : y;
            in += (x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r;
        }
    return in;
}
/* sampled only at the corners: between them a pixel is as the one before it, or above it. Every pixel sampled took 0.5 to
 * 0.7 s, with the picture waiting for it at each return from a camera (logs 2026-12-26, 2026-12-28) */
static void corner_mask(void)
{
    const int W = g_panel.w, H = g_panel.h;
    for (int row = 0; row < H; ++row)
        for (int col = 0; col < W; ++col) {
            const int i = row * W + col, back = col > PANEL_RADIUS && col < W - PANEL_RADIUS   ? 1
                                                : row > PANEL_RADIUS && row < H - PANEL_RADIUS ? W
                                                                                               : 0;
            g_corner[i] = back ? g_corner[i - back] : (uint8_t)(shape_samples(col, row, 0) * 255 / 16);
            g_inner[i] = back ? g_inner[i - back] : (uint8_t)(shape_samples(col, row, 1) * 255 / 16);
        }
}

/* the box as libnmsdk's subpicture, composited by our own stream's video mixer (see the comment above) */
typedef int (*nv_sub_configure_fn)(void*, void*, const uint32_t*);   /* 21 SubPictureConfigure(h, {width, height}) */
typedef int (*nv_sub_palette_fn)(void*, void*, const uint8_t*);      /* 22 SubPicturePalette(h, 16 x {Y, Cr, Cb}) */
typedef int (*nv_sub_frame_fn)(void*, void*, int, const uint8_t*, uint64_t, uint64_t, void*);   /* 23 SubPictureFrame */
typedef int (*nv_sub_abort_fn)(void*, void*);                        /* 24 SubPictureAbort(h) */
enum { NV_SUB_CONFIGURE = 21, NV_SUB_PALETTE = 22, NV_SUB_FRAME = 23, NV_SUB_ABORT = 24 };
/* libnmsdk (2014) stream object: the subpicture's NVVA output surface (OnSubPictureConfigure) and the flag that puts
 * it into VideoRenderFrame's mixer (set by OnSubPictureFrame, cleared by OnSubPictureAbort); read for the log only */
enum { SUB_SURFACE_AT = 0x114, SUB_FLAG_AT = 0x1a8 };

/* background colour and opacity: decoder.panelbg, hex RRGGBBAA (user 2026-11-23: to match Android Auto's dark grey
 * buttons; default 000000B4, translucent black; the car: 323232F0). Read when a stream is set up. Text colour and
 * outline follow from it (sub_box). Grey backgrounds are exact; for coloured ones red and blue may come out swapped
 * (the order of the library's colour table in the surface is not traced). */
static unsigned g_bg_r = 0, g_bg_g = 0, g_bg_b = 0, g_bg_a = 0xB4;

/* The subpicture's palette (16 entries, one for everything in it): 0 = the stability notice's text colour (red while a
 * version is checked, green once it passed: SubPicturePalette again when it changes; transparent pixels are byte 0,
 * alpha 0, so their colour does not matter), 1..9 = the trip box, from its background to its text colour (sub_box),
 * 10..15 = the notice's and the frame rate box's (g_vol_rgb), the volume popup's own while it is in the picture
 * (vol_palette_sync). */
enum { SUB_BOX_FIRST = 1, SUB_BOX_STEPS = 9 };
enum { VOL_DARK = 10, VOL_LIGHT, VOL_EDGE, VOL_TRACK, VOL_CREAM, VOL_PALE };
/* the stability notice's state and picture (shared with the emulator's scripts/emulator/notice_emu.c): its text in
 * entry 0 (NOTICE_TEXT), its panel and outline in the volume popup's entries */
#define NOTICE_BG VOL_DARK
#define NOTICE_EDGE VOL_LIGHT
#define NOTICE_CORNER VOL_TRACK
#include "nbt_notice.h"
static int g_notice_colour;   /* the colour entry 0 holds now (g_notice_rgb) */
static const unsigned char g_vol_rgb[6][3] = {
    {26, 29, 31},     /* VOL_DARK: the panel */
    {83, 86, 87},     /* VOL_LIGHT: its 1 px outline, as the box's: a quarter of the way to white */
    {180, 190, 192},  /* VOL_EDGE: the text's soft edge */
    {4, 8, 12},       /* VOL_TRACK: near-black, corners */
    {250, 246, 196},  /* VOL_CREAM: not used but by the volume popup */
    {252, 253, 246},  /* VOL_PALE: the text */
};

static struct {
    void* stream;   /* the stream the subpicture belongs to */
    int fw, fh;     /* its size: the stream's buffers */
    int x, y, flip;
    uint8_t* frame;   /* fw x fh, one byte per pixel (alpha << 4 | index), 0 = transparent */
    uint8_t box[PANEL_W * PANEL_H_MAX], last[PANEL_W * PANEL_H_MAX];
    int dirty;    /* the box composed since it was last put into the frame */
    int box_in;   /* the box is in the frame */
    int vol_in;   /* the volume popup is in the frame */
    int fps_in;   /* the frame rate overlay is in the frame */
    int notice_in;/* the stability notice is in the frame */
    int cur_in;   /* the touchpad cursor is in the picture (cursor_policy; never kept in the frame) */
    int grid_in;  /* WebUI Display Pixel & Edge Test Grid overlay is active */
    int live;     /* the frame is in the mixer (uploaded, not aborted) */
    int upload;   /* the frame changed */
} g_sub;

/* the volume popup's state (vol_policy) */
static struct {
    long seq;          /* the last line's number; -1 = none read yet (the first is only the starting point) */
    int level, max, muted, type;
    int fade;          /* its phase: 0 idle, 1 sliding in, 2 held, 3 sliding out */
    long long until;   /* when that phase began (monotonic ms) */
    int drawn_x, drawn_y, drawn_w, drawn_h; /* last blitted rectangle in g_sub.frame for clean erase */
    int last_alpha;    /* last rendered 4-bit alpha scale (0..15) */
    int disp_fill;     /* smoothly eased fill in pixels (x16 fixed-point) */
    long long read_at; /* the file is read at most every VOL_POLL_MS */
    unsigned shown;    /* how many times, for the log */
} g_vol = {.seq = -1};

static int g_carplay = 1;   /* the last phone known (layout_poll): until one is, CarPlay (the wider) */

/* the volume popup's pixels and colours (nbt_volume_aa.h), Android Auto's look or Apple's by the phone (g_carplay) */
#define VAA_PANEL VOL_DARK
#define VAA_GREY VOL_LIGHT
#define VAA_ACTIVE VOL_CREAM
#define VAA_TRACK VOL_TRACK
#define VAA_WHITE VOL_PALE
#include "nbt_volume_aa.h"
#include "../day_night.h"
#include "../cursor_shm.h"

/* g_vol_day: the popup shows this time in the car's day (vol_day, read as it comes into the picture); g_vol_palette:
 * whose colours the palette's entries 10..15 have now, 0 = g_vol_rgb, else the popup's (vol_palette_sync) */
static int g_vol_day, g_vol_palette;

/* the frame rate overlay's state (fps_policy) */
enum { FPS_W = 232, FPS_H = 34, FPS_X = 12, FPS_Y = 12, FPS_RADIUS = 8 };
static struct {
    int on;               /* decoder.showfps */
    int value;            /* the number in the frame, -1 none */
    int w, h;             /* the resolution in the frame */
    unsigned long last;   /* g_fps_shown at the last second */
    long long at;
} g_fps = {0, -1, 0, 0, 0, 0};

/* ---- where the overlays go (2026-12-03, not car-tested) ----
 * CarPlay's dock and Android Auto's rail, the phone's navigation bar, run down the driver's side of the picture
 * (/fs/ram3/nbt-aa-drive-side, written by native_service: "left" or "right"; none = left). Every overlay drawn into
 * the subpicture (the trip box, the volume popup, the frame rate box) stays clear of it:
 *   the volume popup centred in the columns beside it; the frame rate box in the top
 *     corner, past the bar's width when the bar is on its side
 *   the trip box (user 2026-12-06: "Trip / Vehicle overlay: Right / Left" in Advanced, decoder.altoverlay in the
 *     package, none = right; the side is the driver's choice, the steering wheel's side does not move it): at the right
 *     or left edge as always; when the bar runs down that side, next to it instead, ALT_TRIP_INTO_BAR px into the bar's
 *     assumed width and ALT_TRIP_DROP px below its default height (the user's place, seen in the car on 2026-12-03:
 *     33 px left of the bar's edge with CarPlay's 140). Until 2026-12-06 the default was the edge away from the bar
 *     and the setting ("Alternative overlay position") the place next to it
 * decoder.panelx / decoder.panely still place the trip box exactly when they exist. The bar's width differs:
 * CAR-INPUT(cp-navbar-width) / CAR-INPUT(aa-navbar-width): provisional, a little wider than it looks to be, so the
 * overlays rather keep away too far; decoder.cpbar / decoder.aabar (pixels, in the package) override them while they
 * are measured. Which phone it is: kind= in STATE_FILE (none yet: CarPlay's width, the wider). All of it is read
 * once a second (settings_poll) and applies at once: what is in the picture moves. */
enum { CP_NAVBAR_W = 140, AA_NAVBAR_W = 110, ALT_TRIP_DROP = 128, ALT_TRIP_INTO_BAR = 33 };
static struct {
    int right;   /* the bar is on the right (right-hand drive) */
    int bar;     /* its width now (CarPlay's or Android Auto's) */
    int left;    /* the trip box on the left (decoder.altoverlay), else on the right */
} g_lay = {0, CP_NAVBAR_W, 0};

/* a palette entry as OnSubPicturePalette reads it: Y, Cr, Cb (BT.601 video range), each colour channel truncated and
 * stored as a byte without clamping (outside 0-255 it wraps): the nearest entry that stays inside. OnSubPicturePalette
 * writes [R, G, B, 0xff] into memory, while NVVAOutputSurfacePutBitsIndexed reads each 32-bit entry as 0xAARRGGBB
 * ([B, G, R, A] in little-endian), so these colours appear with red and blue swapped: the near-greys alike, the volume
 * bar's cream (VOL_CREAM) as a pale blue. Left so (what the driver knows); the notice's text colour swaps R and B
 * before sub_ycrcb (sub_palette_make), so the converted channels stay in 0-255 instead of wrapping. */
static void sub_ycrcb(double r, double g, double b, uint8_t out[3])
{
    const double k = 1 + 0.391 / 2.018 + 0.813 / 1.596;
    const double l = (g + 0.391 * b / 2.018 + 0.813 * r / 1.596) / k;
    const int y0 = (int)(l / 1.164 + 16.5), v0 = (int)((r - l) / 1.596 + 128.5), u0 = (int)((b - l) / 2.018 + 128.5);
    double best = 1e30;
    out[0] = 16;
    out[1] = out[2] = 128;
    for (int y = y0 - 2; y <= y0 + 2; ++y)
        for (int v = v0 - 2; v <= v0 + 2; ++v)
            for (int u = u0 - 2; u <= u0 + 2; ++u) {
                if (y < 0 || y > 255 || v < 0 || v > 255 || u < 0 || u > 255)
                    continue;
                const double ly = 1.164 * (y - 16), R = 1.596 * (v - 128) + ly,
                             G = -0.391 * (u - 128) + ly + -0.813 * (v - 128), B = 2.018 * (u - 128) + ly;
                if (R < 0 || R >= 256 || G < 0 || G >= 256 || B < 0 || B >= 256)
                    continue;
                const double e = ((int)R - r) * ((int)R - r) + ((int)G - g) * ((int)G - g) + ((int)B - b) * ((int)B - b);
                if (e < best) {
                    best = e;
                    out[0] = (uint8_t)y;
                    out[1] = (uint8_t)v;
                    out[2] = (uint8_t)u;
                }
            }
}

/* the drawn box (coverage over PANEL_BG) as palette index and alpha (user 2026-11-23): text and icons white on a dark
 * background, black on a light one (decoder.panelbg's luminance, BT.601); a 1 px outline derived from the background:
 * a quarter of the way towards the text colour, at least as opaque as the background, half way to opaque. Layers,
 * each "over" the one below (straight alpha): background, outline, text; then the rounded corners. Every colour lies
 * between background and text colour: s = 0..1 along that line, palette entries 1..9 = 9 steps of it (panel_open).
 * Byte per pixel: NVVAOutputSurfacePutBitsIndexed with format 1 (as OnSubPictureFrame calls it) builds its table as
 * alpha << 4 | index, alpha 0-15 (libnmsdk 2014). decoder.panelflip: bit 0 rows reversed, bit 1 columns (default 0). */
static void sub_box(void)
{
    const double bga = g_bg_a / 255.0, ola = (1 + bga) / 2;
    const int W = g_panel.w, H = g_panel.h;
    for (int i = 0; i < W * H; ++i) {
        const int row = i / W, col = i % W;
        const int src = ((g_sub.flip & 1) ? H - 1 - row : row) * W + ((g_sub.flip & 2) ? W - 1 - col : col);
        const int d = g_panel.draw[src] - PANEL_BG;
        const double t = d <= 0 ? 0 : d >= PANEL_FG - PANEL_BG ? 1 : (double)d / (PANEL_FG - PANEL_BG);
        const double outer = g_corner[src] / 255.0, inner = g_inner[src] / 255.0;
        const double w = outer > 0 && outer > inner ? (outer - inner) / outer : 0;   /* the outline's share */
        double s = 0, a = bga;
        if (w > 0) {   /* outline over the background */
            const double oa = ola * w, na = oa + a * (1 - oa);
            s = na > 0 ? (0.25 * oa + s * a * (1 - oa)) / na : 0;
            a = na;
        }
        if (t > 0) {   /* text over both */
            const double na = t + a * (1 - t);
            s = na > 0 ? (t + s * a * (1 - t)) / na : 0;
            a = na;
        }
        const int alpha = (int)(a * outer * 15 + 0.5), index = SUB_BOX_FIRST + (int)(s * (SUB_BOX_STEPS - 1) + 0.5);
        g_sub.box[i] = alpha ? (uint8_t)(alpha << 4 | index) : 0;
    }
}

/* The stream's video mixer, as libnmsdk's OnVideoConfigure creates it: NVVAVideoMixerCreate(device, 0, width,
 * height, 0, 0), the last argument the most layers over the video (min(n, 4), mixer byte 0x6c), and
 * NVVAVideoMixerRender fails when given more layers than that (car 2026-11-26: every picture failed with the
 * subpicture on, "ERROR: NVVAVideoMixerRender failed"). So right after VideoConfigure (nothing else is running in the
 * library then: the worker thread is idle, no buffers, no stream, no picture yet) the same mixer with 1 layer replaces
 * it: created with the same arguments, put where the stream keeps it (CVideo + 0x60, which VideoRenderFrame and
 * CVideo::Destroy use), the old one destroyed. Its per-layer arrays are sized at creation ((2 x layers + 3) entries),
 * so the old mixer's limit cannot simply be raised in place. Only when the box can be shown at all. */
enum { NV_DEVICE_AT = 0x1e0, CVIDEO_MIXER_AT = 0x60 };
typedef void* (*nvva_mixer_create_fn)(void*, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t);
typedef void (*nvva_destroy_fn)(void*);
static int g_sub_mixer;   /* the stream has our mixer with a layer */

static int panel_possible(int w, int out_h)
{
    return g_opt.width >= PANEL_X + PANEL_W && w >= 1280 && out_h >= 480;
}

static void sub_mixer(int w, int h, int buf_w, int out_h)
{
    g_sub_mixer = 0;
    if (!panel_possible(buf_w, out_h))
        return;
    nvva_mixer_create_fn create = (nvva_mixer_create_fn)dlsym(g_car.lib, "NVVAVideoMixerCreate");
    nvva_destroy_fn destroy = (nvva_destroy_fn)dlsym(g_car.lib, "NVVADeviceObjectDestroy");
    void* const device = *(void* const*)((const uint8_t*)g_car.nv + NV_DEVICE_AT);
    void** const slot = (void**)((uint8_t*)g_car.stream + CVIDEO_MIXER_AT);
    void* const old = *slot;
    if (!create || !destroy || !device || !old) {
        say("panel: no mixer with a layer (%s), no box", !create || !destroy ? "symbols" : "no device or mixer");
        return;
    }
    const int nvl = nv_lock();
    void* const mixer = create(device, 0, (uint32_t)w, (uint32_t)h, 0, 1);
    if (!mixer) {
        nv_unlock(nvl);
        say("panel: NVVAVideoMixerCreate with 1 layer failed, no box");
        return;
    }
    *slot = mixer;
    destroy(old);
    nv_unlock(nvl);
    g_sub_mixer = 1;
    say("panel: the stream's mixer %p replaced by %p (1 layer, %dx%d)", old, mixer, w, h);
}

/* "Enable MINI screen" (mini-screen, read with the box by panel_geometry): the phone's picture starts this far in from
 * each side of the full-width window */
static int g_mini;

/* the box's size and place from decoder.panelsize (read again every second by panel_policy, so "Use large info overlay" in
 * iDrive's menu applies at once): "full" = the full box, anything else = small (two pages); the old "trip" / "car"
 * (one page each) are still understood */
static char g_panel_size[16];
static void panel_geometry(void)
{
    panel_read(RT_DIR "/decoder.panelsize", g_panel_size, sizeof(g_panel_size));
    const char* const size = g_panel_size;
    const int trip = !strncmp(size, "trip", 4), car = !strncmp(size, "car", 3);
    const int small = !trip && !car && strncmp(size, "full", 4) != 0;   /* the default */
    g_panel.paged = small || trip || car;
    g_panel.pages = small ? 2 : 1;
    g_panel.page = car ? 2 : small && access(PANEL_PAGE2_FILE, F_OK) == 0 ? 2 : 1;
    g_panel.w = g_panel.paged ? PANEL_PAGED_W : PANEL_W;
    g_panel.h = g_panel.paged ? PANEL_PAGED_H : PANEL_H;
    {   /* clear of the navigation bar (g_lay); decoder.panelx / decoder.panely win when they exist */
        const int fw = g_car.buf_w > 0 ? g_car.buf_w : g_opt.width, edge = 21;   /* 21 px from the right edge, as always */
        int x = g_lay.left ? edge : fw - edge - g_panel.w, y = PANEL_Y;
        if (g_lay.left != g_lay.right) {   /* the bar runs down the chosen side: next to it, partly into its width */
            const int in = g_lay.bar > ALT_TRIP_INTO_BAR ? g_lay.bar - ALT_TRIP_INTO_BAR : 0;
            x = g_lay.left ? in : fw - in - g_panel.w;
            y = PANEL_Y + ALT_TRIP_DROP;
        }
        g_mini = g_opt.width == 1280 && access(RT_DIR "/mini-screen", F_OK) == 0 ? 40 : 0;
        x += x + g_panel.w / 2 < fw / 2 ? g_mini : -g_mini;   /* towards the middle, into the picture */
        g_sub.x = (int)read_number(RT_DIR "/decoder.panelx", x);
        g_sub.y = (int)read_number(RT_DIR "/decoder.panely", y);
    }
    corner_mask();
}

static void panel_reset_for_reconfigure(void)
{
    if (g_sub.live) {
        const int nvl = nv_lock();
        const int r = ((nv_sub_abort_fn)nv_method(g_car.nv, NV_SUB_ABORT))(g_car.nv, g_car.stream);
        nv_unlock(nvl);
        say("panel: aborting subpicture for reconfigure (0x%08x)", r);
    }
    g_sub.stream = 0;
    g_sub.live = 0;
    g_sub_live = 0;
    g_panel.ok = 0;
    g_panel.shown = 0;
}

/* the whole palette (see SUB_BOX_FIRST; panel_open's, as before the notice): g_vol_rgb, the box's line, entry 0
 * black; while the notice has given entry 0 its text colour (g_notice_colour, notice_palette), that colour */
static void sub_palette_make(uint8_t palette[48])
{
    const unsigned luma = (299 * g_bg_r + 587 * g_bg_g + 114 * g_bg_b) / 1000;
    const double fg = luma > 128 ? 0 : 255, n = SUB_BOX_STEPS - 1;
    sub_ycrcb(0, 0, 0, palette);
    for (int k = 0; k < SUB_BOX_STEPS; ++k)
        sub_ycrcb(g_bg_r + (fg - g_bg_r) * k / n, g_bg_g + (fg - g_bg_g) * k / n, g_bg_b + (fg - g_bg_b) * k / n,
                  palette + 3 * (SUB_BOX_FIRST + k));
    /* the popup's own colours: the screen shows these entries with red and blue swapped (sub_ycrcb), so they are fed
     * B, G, R, as the notice's text, and reach it as meant */
    const unsigned char (*const vrgb)[3] = g_vol_palette ? vaa_rgb[g_carplay][g_vol_day] : g_vol_rgb;
    const int red = g_vol_palette ? 2 : 0;
    for (int k = 0; k < 6; ++k)
        sub_ycrcb(vrgb[k][red], vrgb[k][1], vrgb[k][2 - red], palette + 3 * (VOL_DARK + k));
    if (g_notice_colour) {   /* OnSubPicturePalette writes [R, G, B, 0xff] from (Y, Cr, Cb) without clamping, while
                              * NVVAOutputSurfacePutBitsIndexed reads little-endian 0xAARRGGBB ([B, G, R, A]). Swap
                              * R and B on input so the output stays in 0-255 (swapping Cr/Cb after sub_ycrcb wrapped
                              * B past 255 and turned red into dark green, car 2026-12-11). */
        const unsigned char* const text = g_notice_rgb[g_notice_colour];
        sub_ycrcb(text[2], text[1], text[0], palette + 3 * NOTICE_TEXT);
    }
}

/* after a stream is set up: the subpicture as large as its buffers, the palette, the box's settings */
static void panel_open(void)
{
    if (g_sub.stream == g_car.stream)
        return;
    g_sub.stream = g_car.stream;
    g_panel.ok = 0;
    g_panel.shown = 0;
    g_sub_live = g_sub_failed = 0;
    g_sub.box_in = g_sub.vol_in = g_sub.fps_in = g_sub.notice_in = g_sub.cur_in = g_sub.grid_in = g_sub.live = g_sub.upload = 0;
    g_fps.on = 0;
    g_fps.at = 0;
    g_fps.value = -1;
    g_fps.w = g_fps.h = 0;
    g_vol.seq = -1;
    if (g_opt.width < PANEL_X + PANEL_W) {
        say("panel: window only %d wide (split screen), no box", g_opt.width);
        return;
    }
    if (!panel_possible(g_car.buf_w, g_car.out_h)) {   /* the box would be scaled with the picture */
        say("panel: stream buffers %dx%d, window %dx%d: no box", g_car.buf_w, g_car.out_h, g_opt.width, g_opt.height);
        return;
    }
    if (!g_sub_mixer)
        return;
    panel_geometry();
    g_sub.flip = (int)read_number(RT_DIR "/decoder.panelflip", 0);
    {
        FILE* f = fopen(RT_DIR "/decoder.panelbg", "r");
        unsigned v;
        if (f) {
            if (fscanf(f, "%x", &v) == 1) {
                g_bg_r = v >> 24 & 255;
                g_bg_g = v >> 16 & 255;
                g_bg_b = v >> 8 & 255;
                g_bg_a = v & 255;
            }
            fclose(f);
        }
    }
    free(g_sub.frame);
    g_sub.fw = g_car.buf_w;
    g_sub.fh = g_car.out_h;
    g_sub.frame = (uint8_t*)calloc((size_t)g_sub.fw * g_sub.fh, 1);
    if (!g_sub.frame) {
        say("panel: out of memory");
        return;
    }
    g_vol_palette = 0;
    uint8_t palette[48];
    sub_palette_make(palette);
    void* nv = g_car.nv;
    const uint32_t conf[2] = {(uint32_t)g_sub.fw, (uint32_t)g_sub.fh};
    const int nvl = nv_lock();
    const int r1 = ((nv_sub_configure_fn)nv_method(nv, NV_SUB_CONFIGURE))(nv, g_car.stream, conf);
    const int r2 = ((nv_sub_palette_fn)nv_method(nv, NV_SUB_PALETTE))(nv, g_car.stream, palette);
    nv_unlock(nvl);
    void* const surface = *(void* const*)((const uint8_t*)g_car.stream + SUB_SURFACE_AT);
    const char* const kind = !g_panel.paged      ? ""
                             : g_panel.pages == 2 ? " (small)"
                             : g_panel.page == 2  ? " (car only)"
                                                  : " (trip only)";
    say("panel: subpicture %dx%d (configure 0x%08x, palette 0x%08x, surface %p), box %dx%d%s at %d,%d, background "
        "%02x%02x%02x%02x", g_sub.fw, g_sub.fh, r1, r2, surface, g_panel.w, g_panel.h, kind, g_sub.x, g_sub.y, g_bg_r,
        g_bg_g, g_bg_b, g_bg_a);
    if (r1 < 0 || r2 < 0 || !surface)
        return;
    g_panel.ok = 1;
    g_panel.text_at = 0;
}

/* a w x h block of the frame at x, y: from src (rows of w), or cleared (src 0); clipped to the frame */
static void sub_put(int x, int y, int w, int h, const uint8_t* src)
{
    for (int row = 0; row < h; ++row) {
        const int fy = y + row;
        if (fy < 0 || fy >= g_sub.fh)
            continue;
        for (int col = 0; col < w; ++col) {
            const int fx = x + col;
            if (fx >= 0 && fx < g_sub.fw)
                g_sub.frame[(size_t)fy * g_sub.fw + fx] = src ? src[row * w + col] : 0;
        }
    }
    g_sub.upload = 1;
}

/* ---- the touchpad cursor ("Touchpad moves a cursor", over Android Auto and CarPlay) ----
 * nbt_knob moves it (knob/pad_cursor.hpp) and gives its place in shared memory (cursor_shm.h). A light translucent disc
 * with a dark rim, smaller and denser while the knob is pushed, over everything else in the subpicture: laid into the
 * frame only for the upload (sub_commit) and taken out again, so the other overlays never see it. The pad gives places
 * every 80 ms: the cursor glides there. */
enum { CUR_R = 21, CUR_SIZE = 2 * CUR_R + 1, CUR_STEP_MS = 30 };
static struct {
    volatile const uint32_t* word;
    long long open_at, step_at;
    uint32_t want;              /* the last word */
    int x, y, look;             /* as drawn */
    int was_x, was_y;           /* cursor_lay: where it is in the frame */
    uint8_t under[CUR_SIZE * CUR_SIZE];
} g_cur;
static volatile int g_cur_moving;   /* the display thread repeats the picture faster */

/* the cursor's pixel: alpha 0..15 and 0 (dark) .. 255 (light) */
static int cursor_pixel(int col, int row, int look, int* light)
{
    const double r = look == NBT_CURSOR_PRESSED ? CUR_R - 5 : CUR_R - 0.5;
    const double d = sqrt((double)((col - CUR_R) * (col - CUR_R) + (row - CUR_R) * (row - CUR_R)));
    double out = r - d + 0.5;       /* how far inside, in pixels */
    if (out <= 0)
        return 0;
    out = out > 1 ? 1 : out;
    *light = d > r - 1.5 ? 0 : 255;
    return (int)(out * (d > r - 1.5 ? 8 : d > r - 4 ? 12 : look == NBT_CURSOR_PRESSED ? 10 : 6) + 0.5);
}

/* into the frame (in), or what was there before back */
static void cursor_lay(int in)
{
    if (!g_sub.cur_in)
        return;
    if (in) {
        g_cur.was_x = g_cur.x - CUR_R;
        g_cur.was_y = g_cur.y - CUR_R;
    }
    /* the box's steps go from its background to its text: the light end is the text's on a dark box */
    const int dark_box = (299 * g_bg_r + 587 * g_bg_g + 114 * g_bg_b) / 1000 <= 128;
    for (int row = 0; row < CUR_SIZE; ++row) {
        const int fy = g_cur.was_y + row;
        if (fy < 0 || fy >= g_sub.fh)
            continue;
        for (int col = 0; col < CUR_SIZE; ++col) {
            const int fx = g_cur.was_x + col;
            if (fx < 0 || fx >= g_sub.fw)
                continue;
            uint8_t* const p = g_sub.frame + (size_t)fy * g_sub.fw + fx;
            uint8_t* const u = g_cur.under + row * CUR_SIZE + col;
            if (!in) {
                *p = *u;
                continue;
            }
            *u = *p;
            int light = 0;
            const int a = cursor_pixel(col, row, g_cur.look, &light), b = *u >> 4, i = *u & 15;
            if (!a)
                continue;
            const int top = SUB_BOX_FIRST + ((light != 0) == dark_box ? SUB_BOX_STEPS - 1 : 0);
            if (!b)
                *p = (uint8_t)(a << 4 | top);
            else if (i >= SUB_BOX_FIRST && i < SUB_BOX_FIRST + SUB_BOX_STEPS) {   /* over the box: mixed */
                const double fa = a / 15.0, ba = b / 15.0 * (1 - fa);
                *p = (uint8_t)((int)((fa + ba) * 15 + 0.5) << 4 | (int)((top * fa + i * ba) / (fa + ba) + 0.5));
            } else if (a >= 8)   /* over the popup or the notice: only its rim */
                *p = (uint8_t)(15 << 4 | top);
        }
    }
}

/* every window policy round, last before the upload */
static void cursor_policy(long long now)
{
    if (!g_cur.word && now >= g_cur.open_at) {
        g_cur.open_at = now + 1000;
        g_cur.word = nbt_cursor_open(0);
    }
    const uint32_t w = g_cur.word && g_win.shown == 1 ? *g_cur.word : 0;
    const int look = nbt_cursor_look(w), x = nbt_cursor_x(w), y = nbt_cursor_y(w);
    if (!look) {
        if (g_sub.cur_in)
            g_sub.upload = 1;
        g_sub.cur_in = g_cur_moving = 0;
        return;
    }
    if (g_sub.cur_in && w == g_cur.want && x == g_cur.x && y == g_cur.y) {
        g_cur_moving = 0;
        return;
    }
    if (g_sub.cur_in && look == g_cur.look && now - g_cur.step_at < CUR_STEP_MS)
        return;
    const int jump = !g_sub.cur_in || look == NBT_CURSOR_PRESSED;   /* a push: at once where the phone gets it */
    const int dx = x - g_cur.x, dy = y - g_cur.y;
    const int near = abs(dx) <= 2 && abs(dy) <= 2;
    g_cur.x = jump || near ? x : g_cur.x + (dx * 3 + (dx > 0 ? 3 : -3)) / 5;
    g_cur.y = jump || near ? y : g_cur.y + (dy * 3 + (dy > 0 ? 3 : -3)) / 5;
    g_cur.look = look;
    g_cur.want = w;
    g_cur.step_at = now;
    g_cur_moving = 1;
    g_sub.cur_in = g_sub.upload = 1;
}

/* the frame into the mixer: uploaded while anything is in it (the first upload after an abort also puts it back into
 * the mixer), taken out of the mixer (SubPictureAbort) when nothing is */
static void sub_commit(void)
{
    if (!g_sub.upload)
        return;
    g_sub.upload = 0;
    if (!g_sub.box_in && !g_sub.vol_in && !g_sub.fps_in && !g_sub.notice_in && !g_sub.cur_in && !g_sub.grid_in) {
        if (g_sub.live) {
            g_sub.live = g_sub_live = 0;
            const int nvl = nv_lock();
            const int r = ((nv_sub_abort_fn)nv_method(g_car.nv, NV_SUB_ABORT))(g_car.nv, g_car.stream);
            nv_unlock(nvl);
            say("panel: nothing to show, out of the picture (SubPictureAbort 0x%08x)", r);
        }
        return;
    }
    const long long t0 = now_ms();
    cursor_lay(1);
    /* shown from time 0 to the end of time: VideoRenderFrame blends it while start <= now <= end */
    const int nvl = nv_lock();
    const int r = ((nv_sub_frame_fn)nv_method(g_car.nv, NV_SUB_FRAME))(g_car.nv, g_car.stream, 0, g_sub.frame, 0,
                                                                       UINT64_MAX, 0);
    nv_unlock(nvl);
    cursor_lay(0);
    const long long dt = now_ms() - t0;
    if (r < 0 || dt > 200)
        say("panel: SubPictureFrame 0x%08x after %lld ms", r, dt);
    if (r < 0)
        return;
    if (!g_sub.live)
        say("panel: in the picture (subpicture flag %d)", *((const uint8_t*)g_car.stream + SUB_FLAG_AT));
    g_sub.live = g_sub_live = 1;
}

/* the box into the frame if its picture changed */
static void box_put(void)
{
    sub_box();
    const size_t n = (size_t)g_panel.w * g_panel.h;
    if (g_sub.box_in && !memcmp(g_sub.box, g_sub.last, n))
        return;
    memcpy(g_sub.last, g_sub.box, n);
    sub_put(g_sub.x, g_sub.y, g_panel.w, g_panel.h, g_sub.box);
    if (!g_sub.box_in)
        say("panel: box shown");
    g_sub.box_in = 1;
    g_panel.shown = 1;
}

static void box_take(void)
{
    if (!g_sub.box_in)
        return;
    sub_put(g_sub.x, g_sub.y, g_panel.w, g_panel.h, 0);
    g_sub.box_in = 0;
    g_panel.shown = 0;
    say("panel: box hidden");
}

/* ---- the volume popup (user 2026-11-27) ----
 * iDrive's own volume popup is behind Android Auto's / CarPlay's picture, so ours is drawn into it: a small bar at the
 * top, clear of the phone's navigation bar, in the look of the phone's own (nbt_volume_aa.h), Android Auto's light in the car's day.
 * The level comes from /fs/ram3/nbt-aa-volume, one line "<number> <level> <maximum> <muted 0/1> <type>", written by
 * nbt_knob from the audio master's volume status (MOST 20/00 C08) on every step (the number counts up, so the same
 * level again, at the maximum, shows the popup too). Type 2 = the call's volume (the keys during a call, car 2026-12-01).
 * By hand: echo "1 12 40 0 1" > /fs/ram3/nbt-aa-volume
 * The first line read is only the starting point. It slides in, stays VOL_SHOW_MS after the last change and slides out
 * again (a step while it leaves brings it back), only while the phone's window is shown (otherwise iDrive's own popup is
 * on screen). */
#define VOL_FILE "/fs/ram3/nbt-aa-volume"
enum { VOL_POLL_MS = 50, VOL_SHOW_MS = 1800, VOL_IN_MS = 180, VOL_OUT_MS = 220, VOL_Y_START = -24, VOL_Y_END = -18 };
static uint8_t g_vol_faded[VAA_W * VAA_H];
static uint8_t g_vol_px[VAA_W * VAA_H];

/* its place now: at the top, centred in the columns beside the phone's navigation bar, VAA_W wide (narrower where they
 * leave less room); 0, and g all 0, when they leave too little (the popup then drawn nowhere, an empty rectangle) */
static int vaa_place(struct vaa_geom* g)
{
    const int lo = g_lay.right ? 0 : g_lay.bar, hi = g_lay.right ? g_sub.fw - g_lay.bar : g_sub.fw;
    if (!vaa_layout(g_sub.fw, g_sub.fh, lo, hi, g_carplay, g))
        return 0;
    /* Android Auto's VAA_SHIFT toward the bar's side, never under the bar or out of the picture */
    const int first = lo > 0 ? lo : 0, last = (hi < g_sub.fw ? hi : g_sub.fw) - g->w, shift = g_carplay ? 0 : VAA_SHIFT;
    const int x = g->x + (g_lay.right ? shift : -shift);
    g->x = x < first ? first : x > last ? last : x;
    g->light = g_vol_day;
    return 1;
}

/* where its fill or handle belongs for the level: where vol_policy's eased one (g_vol.disp_fill) is going */
static int vol_target(void)
{
    struct vaa_geom g;
    return !g_vol.muted && vaa_place(&g) ? vaa_handle(&g, g_vol.level, g_vol.max) : 0;
}

/* the popup as it is now into g_vol_px: the pill and its icon only when they changed, then the track */
static void vol_draw(void)
{
    static uint8_t base[VAA_W * VAA_H];
    static struct {
        struct vaa_geom g;
        int muted, type;
    } was, is;
    vaa_place(&is.g);
    is.g.waves = g_carplay ? vaa_waves(&is.g, g_vol.disp_fill >> 4) : 0;
    is.muted = g_vol.muted;
    is.type = g_vol.type;
    if (memcmp(&was, &is, sizeof(is)) != 0)
        vaa_base(&is.g, is.muted, is.type, base);
    was = is;
    memcpy(g_vol_px, base, (size_t)is.g.w * is.g.h);
    if (g_carplay && !g_vol.muted && g_vol.max > 0)
        vaa_percent(&is.g, (g_vol.level * 100 + g_vol.max / 2) / g_vol.max, g_vol_px);
    vaa_bar_at(&is.g, g_vol.disp_fill >> 4, g_vol_px);
}

static uint8_t g_fps_px[FPS_W * FPS_H];
static int fps_x(void);
static int fps_y(void);
static void notice_on_top(void);

/* Repaint only the part of a lower layer touched by the previous volume rectangle. */
static void vol_restore(int x, int y, int w, int h, const uint8_t* src)
{
    const int left = x > g_vol.drawn_x ? x : g_vol.drawn_x;
    const int top = y > g_vol.drawn_y ? y : g_vol.drawn_y;
    const int right = x + w < g_vol.drawn_x + g_vol.drawn_w ? x + w : g_vol.drawn_x + g_vol.drawn_w;
    const int bottom = y + h < g_vol.drawn_y + g_vol.drawn_h ? y + h : g_vol.drawn_y + g_vol.drawn_h;
    for (int row = top; right > left && row < bottom; ++row)
        sub_put(left, row, right - left, 1, src + (row - y) * w + (left - x));
}

/* the whole palette (sub_palette_make) to the car's subpicture, when there is one */
static void vol_palette_send(void)
{
    if (g_car.nv && g_car.stream) {
        uint8_t palette[48];
        sub_palette_make(palette);
        const int nvl = nv_lock();
        ((nv_sub_palette_fn)nv_method(g_car.nv, NV_SUB_PALETTE))(g_car.nv, g_car.stream, palette);
        nv_unlock(nvl);
    }
}

/* the light colours this time? The car's day or night as the session tells the phone (day_night.h: "Suggested
 * Appearance", else the headlights), read as the popup comes into the picture: only a definite day; night, no answer or
 * no file the dark colours. It follows what the car tells the phone, not what the phone shows (the phone's own setting
 * may keep it dark or light). */
static int vol_day(void)
{
    char text[NBT_DAY_NIGHT_TEXT];
    int r = -1, fd = open(NBT_DAY_NIGHT_SCHEME, O_RDONLY);
    if (fd >= 0) {
        const ssize_t n = read(fd, text, sizeof(text) - 1);
        close(fd);
        if (n > 0) {
            text[n] = 0;
            r = nbt_day_night(text, 0);
        }
    }
    if (r < 0 && (fd = open(NBT_DAY_NIGHT_HEADLIGHTS, O_RDONLY)) >= 0) {   /* the scheme did not decide */
        const ssize_t n = read(fd, text, sizeof(text) - 1);
        close(fd);
        if (n > 0) {
            text[n] = 0;
            r = nbt_day_night(0, text);
        }
    }
    return r == 0;
}

/* once a round, before the picture's upload (panel_policy): the palette has the popup's colours while it is in the
 * picture, the other overlays' otherwise */
static void vol_palette_sync(void)
{
    const int want = g_sub.vol_in ? 1 + g_vol_day + 2 * g_carplay : 0;
    if (want == g_vol_palette)
        return;
    g_vol_palette = want;
    vol_palette_send();
}

static void vol_wipe(void)
{
    if (!g_sub.vol_in)
        return;
    sub_put(g_vol.drawn_x, g_vol.drawn_y, g_vol.drawn_w, g_vol.drawn_h, 0);
    if (g_sub.box_in)
        vol_restore(g_sub.x, g_sub.y, g_panel.w, g_panel.h, g_sub.last);
    if (g_sub.fps_in)
        vol_restore(fps_x(), fps_y(), FPS_W, FPS_H, g_fps_px);
    g_sub.vol_in = 0;
}

/* Lay non-zero volume pixels over whatever lower layers already occupy the rectangle. */
static void vol_blit(int x, int y, int w, int h, const uint8_t* src)
{
    for (int row = 0; row < h; ++row) {
        const int fy = y + row;
        if (fy < 0 || fy >= g_sub.fh)
            continue;
        for (int col = 0; col < w; ++col) {
            const int fx = x + col;
            const uint8_t p = src[row * w + col];
            if (p && fx >= 0 && fx < g_sub.fw)
                g_sub.frame[(size_t)fy * g_sub.fw + fx] = p;
        }
    }
    g_sub.upload = 1;
}

static void vol_clear(void)
{
    const int was = g_sub.vol_in;
    vol_wipe();
    g_vol.fade = 0;
    g_vol.last_alpha = 0;
    if (was)
        notice_on_top();
}

static void vol_put_rect(int x, int y, int w, int h, const uint8_t* src, int alpha15)
{
    const int was = g_sub.vol_in;
    vol_wipe();
    if (alpha15 <= 0) {
        g_vol.last_alpha = 0;
        if (was)
            notice_on_top();
        return;
    }
    const uint8_t* ptr = src;
    if (alpha15 < 15) {
        const int n = w * h;
        for (int i = 0; i < n; ++i) {
            const int a = ((src[i] >> 4) * alpha15 + 7) / 15;
            g_vol_faded[i] = a ? (uint8_t)(a << 4 | (src[i] & 15)) : 0;
        }
        ptr = g_vol_faded;
    }
    vol_blit(x, y, w, h, ptr);
    g_vol.drawn_x = x;
    g_vol.drawn_y = y;
    g_vol.drawn_w = w;
    g_vol.drawn_h = h;
    g_vol.last_alpha = alpha15;
    g_sub.vol_in = 1;
}

/* the stability notice over whatever was just drawn where they overlap (the volume popup stays under it); its
 * transparent pixels (look 0's rounded corners) leave what is under them */
static void notice_on_top(void)
{
    if (!g_sub.notice_in)
        return;
    for (int row = 0; row < g_notice.h; ++row) {
        const int fy = g_notice.y + row;
        if (fy < 0 || fy >= g_sub.fh)
            continue;
        for (int col = 0; col < g_notice.w; ++col) {
            const int fx = g_notice.x + col;
            const uint8_t p = g_notice.px[row * g_notice.w + col];
            if (p && fx >= 0 && fx < g_sub.fw)
                g_sub.frame[(size_t)fy * g_sub.fw + fx] = p;
        }
    }
    g_sub.upload = 1;
}

/* every window policy round: a new line in VOL_FILE shows the popup, VOL_SHOW_MS after the last one it goes */
static void vol_policy(long long now)
{
    int dirty = 0;
    if (now >= g_vol.read_at) {
        g_vol.read_at = now + VOL_POLL_MS;
        char line[64] = "";
        long seq;
        int level, max, muted = 0, type = 1;
        FILE* f = fopen(VOL_FILE, "r");
        if (f) {
            if (!fgets(line, sizeof(line), f))
                line[0] = 0;
            fclose(f);
        } else if (g_vol.seq == -1) {
            /* No volume file yet at startup: the first user volume change (seq 1) should show the popup. */
            g_vol.seq = 0;
        }
        if (sscanf(line, "%ld %d %d %d %d", &seq, &level, &max, &muted, &type) >= 3 && seq != g_vol.seq) {
            const int first = g_vol.seq == -1;
            g_vol.seq = seq;
            if (!first && g_win.shown == 1) {
                if (g_vol.shown++ < 20)
                    say("volume: %d of %d%s", level, max, muted ? ", muted" : "");
                g_vol.level = level;
                g_vol.max = max;
                g_vol.muted = muted;
                g_vol.type = type;
                if (g_vol.fade == 0) {
                    g_vol_day = !g_carplay && vol_day();   /* its colours, this time (CarPlay's look has one set) */
                    g_vol.disp_fill = vol_target() * 16;
                    g_vol.fade = 1;
                    g_vol.until = now;
                } else if (g_vol.fade == 3) {
                    double out_t = (double)(now - g_vol.until) / VOL_OUT_MS;
                    if (out_t < 0.0) out_t = 0.0;
                    if (out_t > 1.0) out_t = 1.0;
                    g_vol.fade = 1;
                    g_vol.until = now - (long long)((1.0 - out_t) * VOL_IN_MS);
                } else if (g_vol.fade == 2) {
                    g_vol.until = now;
                }
                dirty = 1;
            }
        }
    }
    if (g_vol.fade == 0)
        return;
    const int target16 = vol_target() * 16;
    if (g_vol.disp_fill != target16) {
        const int diff = target16 - g_vol.disp_fill;
        int step = (diff * 3) / 8;
        if (step == 0)
            step = diff > 0 ? 1 : -1;
        const int prev_px = g_vol.disp_fill >> 4;
        g_vol.disp_fill += step;
        if (abs(target16 - g_vol.disp_fill) <= 4)
            g_vol.disp_fill = target16;
        dirty |= (g_vol.disp_fill >> 4) != prev_px;
    }
    if (dirty)
        vol_draw();
    int y = VAA_TOP, alpha15 = 15;
    if (g_vol.fade == 1) {
        const long long dt = now - g_vol.until;
        if (dt >= VOL_IN_MS) {
            g_vol.fade = 2;
            g_vol.until = now;
        } else {
            const double t = dt <= 0 ? 0.0 : (double)dt / VOL_IN_MS;
            const double u = 1.0 - t;
            const double e = 1.0 - u * u * u;
            y = VOL_Y_START + (int)((VAA_TOP - VOL_Y_START) * e + 0.5);
            alpha15 = (int)(e * 15.0 + 0.5);
            if (alpha15 < 1)
                alpha15 = 1;
        }
    } else if (g_vol.fade == 2) {
        if (now - g_vol.until >= VOL_SHOW_MS) {
            g_vol.fade = 3;
            g_vol.until = now;
        }
    }
    if (g_vol.fade == 3) {
        const long long dt = now - g_vol.until;
        const double t = dt <= 0 ? 0.0 : (double)dt / VOL_OUT_MS;
        const double e = t * t * t;
        y = VAA_TOP + (int)((VOL_Y_END - VAA_TOP) * e + 0.5);
        alpha15 = dt >= VOL_OUT_MS ? 0 : (int)((1.0 - e) * 15.0 + 0.5);
        if (alpha15 <= 0) {
            vol_clear();
            if (g_notice_started)
                notice_on_top();
            return;
        }
    }
    struct vaa_geom g;
    vaa_place(&g);
    if (dirty || !g_sub.vol_in || y != g_vol.drawn_y || g.x != g_vol.drawn_x || alpha15 != g_vol.last_alpha) {
        vol_put_rect(g.x, y, g.w, g.h, g_vol_px, alpha15);
        if (g_notice_started)
            notice_on_top();
    }
}

/* ---- the frame rate overlay (user 2026-11-27, "Show frame rate" in iDrive's Advanced settings) ----
 * decoder.showfps in the package: a small box in the top corner away from the phone's navigation bar, or past it
 * (fps_x, g_lay), with the pictures shown in the last second
 * (repeats of the last picture not counted), updated every second. Off: nothing is drawn or uploaded, only the flag is
 * looked at once a second (settings_poll). Same subpicture as the box (full width only): opaque black (user 2026-11-27: readable over any picture), the
 * volume popup's outline and text colours. */

/* coverage (of 16, 4 x 4 samples) of a w x h rectangle with corners of radius r, inset px inside it */
static int round_cover(int col, int row, int w, int h, double r0, double inset)
{
    int in = 0;
    const double r = r0 - inset;
    for (int sy = 0; sy < 4; ++sy)
        for (int sx = 0; sx < 4; ++sx) {
            const double x = col + (sx + 0.5) / 4, y = row + (sy + 0.5) / 4;
            if (x < inset || y < inset || x > w - inset || y > h - inset)
                continue;
            const double cx = x < r0 ? r0 : x > w - r0 ? w - r0 : x;
            const double cy = y < r0 ? r0 : y > h - r0 ? h - r0 : y;
            in += (x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r;
        }
    return in;
}

static void fps_draw(int value, int w, int h)
{
    char text[32];
    if (w > 0 && h > 0)
        snprintf(text, sizeof(text), "%dx%d  %d fps", w, h, value);
    else
        snprintf(text, sizeof(text), "%d fps", value);
    static uint8_t cov[FPS_W * FPS_H];
    memset(cov, 0, sizeof(cov));
    int x = 0;
    for (const char* t = text; *t; ++t)
        x += panel_glyphs[panel_glyph((unsigned char)*t)].advance;
    x = (FPS_W - x) / 2;
    const int top = (FPS_H - PANEL_FONT_HEIGHT) / 2;
    for (const char* t = text; *t; ++t) {
        const int g = panel_glyph((unsigned char)*t);
        const unsigned char* bits = panel_bits + panel_glyphs[g].offset;
        const int gw = panel_glyphs[g].width, gx = x + panel_glyphs[g].left;
        for (int row = 0; row < PANEL_FONT_HEIGHT; ++row)
            for (int col = 0; col < gw; ++col) {
                const int px = gx + col, py = top + row;
                if (px >= 0 && px < FPS_W && py >= 0 && py < FPS_H && bits[row * gw + col] > cov[py * FPS_W + px])
                    cov[py * FPS_W + px] = bits[row * gw + col];
            }
        x += panel_glyphs[g].advance;
    }
    /* its corners opaque black (palette 0); while the stability notice has given entry 0 its text colour, near-black
     * VOL_TRACK instead */
    const int corner = g_notice_colour ? VOL_TRACK : 0;
    for (int row = 0; row < FPS_H; ++row)
        for (int col = 0; col < FPS_W; ++col) {
            const int cover = round_cover(col, row, FPS_W, FPS_H, FPS_RADIUS, 0);
            const int inner = round_cover(col, row, FPS_W, FPS_H, FPS_RADIUS, 1);
            int index = cover > inner ? VOL_LIGHT : corner, alpha = 15;   /* the light outline, the corners */
            const unsigned tc = cov[row * FPS_W + col];
            if (tc >= 40) {
                index = tc < 110 ? VOL_LIGHT : tc < 190 ? VOL_EDGE : VOL_PALE;
                alpha = 15;
            }
            alpha = alpha * cover / 16;
            g_fps_px[row * FPS_W + col] = alpha ? (uint8_t)(alpha << 4 | index) : 0;
        }
}

/* the frame rate box's place: the top corner, past the navigation bar on its side (g_lay); not moved by "Alternative
 * overlay position" */
static int fps_x(void)
{
    return (g_lay.right ? FPS_X : g_lay.bar + FPS_X) + g_mini;
}

static int fps_y(void)
{
    return FPS_Y;
}

/* once a second: the resolution and frame rate into the overlay while it is on and the window is shown */
static void fps_policy(long long now)
{
    pthread_mutex_lock(&g_box.lock);
    const unsigned long shown = g_fps_shown;
    const int w = g_fps_w, h = g_fps_h;
    pthread_mutex_unlock(&g_box.lock);
    const long long dt = g_fps.at ? now - g_fps.at : 0;
    const int value = dt > 0 ? (int)((shown - g_fps.last) * 1000 / dt) : -1;
    g_fps.last = shown;
    g_fps.at = now;
    const int want = g_fps.on && g_win.shown == 1 && value >= 0;
    if (!want) {
        if (g_sub.fps_in) {
            sub_put(fps_x(), fps_y(), FPS_W, FPS_H, 0);
            g_sub.fps_in = 0;
            g_fps.value = -1;
            g_fps.w = g_fps.h = 0;
        }
        return;
    }
    if (g_sub.fps_in && value == g_fps.value && w == g_fps.w && h == g_fps.h)
        return;
    fps_draw(value, w, h);
    sub_put(fps_x(), fps_y(), FPS_W, FPS_H, g_fps_px);
    g_sub.fps_in = 1;
    g_fps.value = value;
    g_fps.w = w;
    g_fps.h = h;
}

/* the first word of a small file: "left" / "right" -> 0 / 1; -1 neither or no file */
static int side_of(const char* path)
{
    char b[16] = "";
    const int fd = open(path, O_RDONLY);
    if (fd >= 0) {
        const ssize_t n = read(fd, b, sizeof(b) - 1);
        b[n > 0 ? n : 0] = 0;
        close(fd);
    }
    return !strncmp(b, "right", 5) ? 1 : !strncmp(b, "left", 4) ? 0 : -1;
}

/* once a second (settings_poll): the overlays' layout (g_lay) from the driving side, the phone (CarPlay / Android Auto)
 * and "Alternative overlay position"; on a change, what is in the picture moves at once */
static void layout_poll(void)
{
    char text[200] = "";
    /* "Layout" (2026-12-20) & custom Display Resolution (display-size): split screen (split800 -> 800x480) or the
     * full-screen display-size preset (default 1280x480; 1440x540 / 1600x600 for aftermarket screens). Updates
     * g_opt.width/height/rows in place and triggers immediate WAL window resize without restarting nbt_decoder. */
    {
        static int disp_seen;
        int want_w = 1280, want_h = 480, has_disp = 0;
        if (access("split800", F_OK) == 0) {
            want_w = 800;
            want_h = 480;
            has_disp = 1;
        } else {
            FILE* df = fopen(RT_DIR "/display-size", "r");
            if (df) {
                char db[32] = "";
                int pw = 0, ph = 0;
                if (fgets(db, sizeof(db), df) && sscanf(db, "%dx%d", &pw, &ph) == 2 && pw >= 800 && pw <= 1920 &&
                    ph >= 480 && ph <= 720) {
                    want_w = pw;
                    want_h = ph;
                    has_disp = 1;
                    disp_seen = 1;
                }
                fclose(df);
            }
        }
        if (has_disp || disp_seen || g_opt.width == 800 || g_opt.width == 1280) {
            if (want_w != g_opt.width || want_h != g_opt.height) {
                say("layout: display size %dx%d -> %dx%d", g_opt.width, g_opt.height, want_w, want_h);
                g_opt.width = want_w;
                g_opt.height = want_h;
                if (g_opt.rows > 0)
                    g_opt.rows = want_h <= 720 ? want_h : 720;
                g_win.refresh_at = 0;
            }
        }
    }
    const int fd = open(STATE_FILE, O_RDONLY);
    if (fd >= 0) {
        const ssize_t n = read(fd, text, sizeof(text) - 1);
        text[n > 0 ? n : 0] = 0;
        close(fd);
    }
    const int phone = g_carplay;
    if (strstr(text, "kind=carplay"))
        g_carplay = 1;
    else if (strstr(text, "kind=android"))
        g_carplay = 0;
    if (g_carplay != phone && g_sub.vol_in)   /* the volume popup has the other phone's look */
        vol_clear();
    const int side = side_of("/fs/ram3/nbt-aa-drive-side");
    const int right = side == 1;
    const long wanted = g_carplay ? read_number(RT_DIR "/decoder.cpbar", CP_NAVBAR_W)
                                  : read_number(RT_DIR "/decoder.aabar", AA_NAVBAR_W);
    const int bar = wanted < 0 ? 0 : wanted > g_sub.fw / 2 ? g_sub.fw / 2 : (int)wanted;
    const int left = access(RT_DIR "/decoder.altoverlay", F_OK) == 0;
    if (right == g_lay.right && bar == g_lay.bar && left == g_lay.left)
        return;
    /* out of the picture at the old places, back in at the new ones */
    const int vol_in = g_sub.vol_in && g_vol.fade == 2, fps_in = g_sub.fps_in;
    if (g_sub.vol_in)
        vol_clear();
    if (fps_in)
        sub_put(fps_x(), fps_y(), FPS_W, FPS_H, 0);
    box_take();
    g_lay.right = right;
    g_lay.bar = bar;
    g_lay.left = left;
    panel_geometry();
    g_sub.dirty = 1;   /* the box back at its new place (panel_policy) */
    struct vaa_geom g;
    vaa_place(&g);
    if (vol_in) {   /* drawn again at its new place's width (it may be narrower there) */
        g_vol.fade = 2;
        vol_draw();
        vol_put_rect(g.x, g.y, g.w, g.h, g_vol_px, 15);
    }
    if (fps_in)
        sub_put(fps_x(), fps_y(), FPS_W, FPS_H, g_fps_px);
    say("overlays: %s's navigation bar on the %s, %d px; trip box on the %s%s (box at %d,%d, volume at %d,%d, frame "
        "rate at %d,%d)", g_carplay ? "CarPlay" : "Android Auto", right ? "right" : "left", g_lay.bar,
        left ? "left" : "right", left != right ? ", next to the bar" : "", g_sub.x, g_sub.y, g.x, g.y, fps_x(),
        fps_y());
}

/* ---- the speed sign read off the picture (2026-12-14; the turn card until 2026-12-19) ----
 * Waze gives the car's route guidance nothing: its turn card was read here off the CarPlay picture until 2026-12-19,
 * and is read off the iPhone's second screen (AltScreen) by nbt_carplay now (cp_alt.c, owner 2026-12-19: the same card
 * at every turn there, whatever the main screen shows), into nav.state with src=screen. What stays here is Waze's speed
 * limit sign and alert badge (decoder.speedlimit, nbt_sli.h, Rainer Tok's, discussion 56, 2026-12-14), which only the
 * main screen shows: with the Waze arrows on (decoder.screennav), CarPlay, and only while Waze guides (sn_waze_guiding:
 * nav.state is its AltScreen card), never for Apple Maps or Google Maps (owner 2026-12-15), into /fs/ram3/nbt-aa-speedlimit
 * for nbt_cluster. Twice a second at most the picture goes to a thread of its own (the decoder never waits for it), at
 * priority 8: below every thread of iDrive (HmiMain3D 9 to 12, car 2026-12-14). With the car's hardware decoder (the
 * default) there is no CPU picture:
 * - with readback (the default since 2026-12-19; off with decoder.snreadback-off in RT_DIR, nbt_sn_readback.h): the newest hardware-decoded
 *   AVFrame is pinned in a single snapshot slot and the reader thread copies luma and NV12 chroma (de-interleaved to
 *   planar U/V) straight from the car's NVVA video surface via NVVAVideoSurfaceGetBits, then releases the frame
 *   immediately. No key frames are requested from the iPhone and no CPU H.264 decode runs. If the symbol is missing or
 *   GetBits fails SN_RB_FAIL_LIMIT times in a row, decoder.snreadfail is written in RAM and the session falls back to
 *   the key-frame path below;
 * - otherwise: the access unit of each key frame is handed over and the thread decodes it itself with FFmpeg (an IDR
 *   picture carries its SPS / PPS and needs no other); nbt_carplay asks the iPhone for one every 2 s while Waze guides
 *   and the sign is on (SN_SIGN_KEY_MS; before 2026-12-19 one a second whenever the Waze arrows were on, guided or not),
 *   and at once for the one that confirms a new sign (reader.key, sn_gap_ms).
 * Nothing of it runs or is allocated without decoder.speedlimit. */
#include "nbt_sli.h"
enum sn_work { SN_WORK_NONE = 0, SN_WORK_CPU = 1, SN_WORK_AU = 2, SN_WORK_HW = 3 };
static struct {
    int on;                 /* decoder.screennav, CarPlay (settings_poll) */
    int sign;               /* decoder.speedlimit with the reader on (settings_poll) */
    uint8_t* uv;            /* with the sign: the picture's U then V (uv_cap bytes, zeroed when allocated) */
    size_t uv_cap;
    uint8_t* uv_raw;        /* readback (mode 0, NV12): interleaved UV buffer for GetBits planes[1] */
    size_t uv_raw_cap;
    int thread, busy, w, h; /* thread: 1 running, -1 could not start; busy: reader owns its current work item */
    enum sn_work work;      /* what the reader is to process on this wake */
    int showing;            /* the thread's reading is in nav.state */
    int gap;                /* the least ms between two pictures handed over (sn_gap_ms, set by the thread) */
    long long at;           /* the last picture handed over (now_ms) */
    uint8_t* y;             /* y_cap bytes: the car's picture when handed over (it may grow: car_reconfigure_hw) */
    size_t y_cap;
    uint8_t* au;            /* --hw key-frame path: access unit (au_n bytes), decoded by the thread */
    size_t au_n, au_cap;
    AVCodecContext* dec;    /* the thread's own decoder for those (opened by the main thread, as FFmpeg 2.8 wants) */
    AVFrame* pic;
    /* --hw surface readback (on unless decoder.snreadback-off): single snapshot slot + in-flight frame */
    struct sn_hw_slot hw_slot;
    AVFrame* hw_taken;      /* owned by sn_thread during GetBits, unref'd immediately after */
    int hw_reading;         /* 1 while sn_thread holds hw_taken / calls GetBits */
    int in_flight;          /* 1 while sn_thread is executing a work item (still using g_sn.y / g_sn.uv) */
    pthread_cond_t hw_done; /* signaled when hw_reading clears (for sn_hw_drain) */
    volatile int rb_enabled;/* 1 when readback is on and usable */
    volatile int rb_failed; /* 1 after SN_RB_FAIL_LIMIT consecutive GetBits failures in this session */
    int rb_fail_file;       /* 1 if this process wrote decoder.snreadfail */
    int rb_reset_streak;    /* 1: sn_thread resets fail_streak on next wake (new session / re-enabled) */
    int rb_unavail_logged;  /* 1 after logging "readback unavailable" once */
    int rb_layout_logged;   /* 1 after logging _NVVAVideoSurfaceGetLayout once */
    int rb_first_logged;    /* 1 after logging first successful readback once */
    int rb_sign_logged;     /* 1 after logging first chroma de-interleave once */
    pthread_mutex_t lock;
    pthread_cond_t go;
} g_sn = {.gap = 500, .hw_done = PTHREAD_COND_INITIALIZER, .lock = PTHREAD_MUTEX_INITIALIZER,
          .go = PTHREAD_COND_INITIALIZER};

static int sn_av_ref(void* dst, const void* src) { return av_frame_ref((AVFrame*)dst, (const AVFrame*)src); }
static void sn_av_move(void* dst, void* src) { av_frame_move_ref((AVFrame*)dst, (AVFrame*)src); }
static void sn_av_unref(void* f) { av_frame_unref((AVFrame*)f); }

static int sn_readback_active(void) { return g_sn.rb_enabled && !g_sn.rb_failed; }

static void sn_rb_write_fail_file(void)
{
    const int fd = open(SN_READBACK_FAIL_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0)
        close(fd);
    g_sn.rb_fail_file = 1;
}

static void sn_rb_trigger_fallback(const char* why)
{
    pthread_mutex_lock(&g_sn.lock);
    sn_rb_write_fail_file();
    g_sn.rb_failed = 1;
    g_sn.rb_enabled = 0;
    sn_hw_slot_clear(&g_sn.hw_slot, sn_av_unref);
    if (!g_sn.rb_unavail_logged) {
        g_sn.rb_unavail_logged = 1;
        say("screen-nav: readback unavailable (%s): key frames again", why);
    }
    pthread_mutex_unlock(&g_sn.lock);
}

/* main thread (car_reconfigure_hw, decoder_reset, car_close): drop any queued hardware snapshot and wait until
 * sn_thread has finished GetBits and unref'd its frame, so surfaces can be destroyed or reused safely */
static void sn_hw_drain(void)
{
    g_sn.rb_enabled = 0;
    pthread_mutex_lock(&g_sn.lock);
    if (g_sn.hw_slot.has_pending) {
        sn_hw_slot_clear(&g_sn.hw_slot, sn_av_unref);
        /* only clear busy when sn_thread has not started processing; if in_flight is set, sn_thread may still be
         * inside sli_analyze_yuv() / sn_read() on g_sn.y / g_sn.uv and will clear busy itself when done */
        if (g_sn.work == SN_WORK_HW && !g_sn.in_flight) {
            g_sn.work = SN_WORK_NONE;
            g_sn.busy = 0;
        }
    }
    while (g_sn.hw_reading)
        pthread_cond_wait(&g_sn.hw_done, &g_sn.lock);
    pthread_mutex_unlock(&g_sn.lock);
}

/* at process start and session start: clean slate for readback failure state */
static void sn_readback_session_reset(void)
{
    pthread_mutex_lock(&g_sn.lock);
    if (g_car.get_bits) {
        g_sn.rb_failed = 0;
        g_sn.rb_fail_file = 0;
        g_sn.rb_reset_streak = 1;
        g_sn.rb_unavail_logged = 0;
        g_sn.rb_first_logged = 0;
        g_sn.rb_sign_logged = 0;
        unlink(SN_READBACK_FAIL_FILE);
    } else if (sn_readback_on()) {
        sn_rb_write_fail_file();
    } else {
        unlink(SN_READBACK_FAIL_FILE);
    }
    pthread_mutex_unlock(&g_sn.lock);
}

/* once a second (settings_poll, under g_ui): gate g_nv_lock and readback strictly on active Waze/speed-limit usage
 * on CarPlay hardware decoding, and keep decoder.snreadfail in sync for nbt_carplay */
static void sn_readback_poll(int reader_on)
{
    const int flag = sn_readback_on();
    const enum sn_rb_state st = sn_rb_decide(flag, g_car.get_bits != 0, g_sn.rb_failed);
    const int want = sn_rb_want_active(flag, g_car.get_bits != 0, g_sn.rb_failed, reader_on, g_carplay, g_hw.active);
    if (st == SN_RB_OFF) {
        if (g_sn.rb_enabled)
            say("screen-nav: readback off (decoder.snreadback-off): key frames again");
        if (g_sn.rb_failed || g_sn.rb_fail_file || access(SN_READBACK_FAIL_FILE, F_OK) == 0) {
            unlink(SN_READBACK_FAIL_FILE);
            pthread_mutex_lock(&g_sn.lock);
            g_sn.rb_failed = 0;
            g_sn.rb_fail_file = 0;
            g_sn.rb_reset_streak = 1;
            g_sn.rb_unavail_logged = 0;
            pthread_mutex_unlock(&g_sn.lock);
        }
        g_sn.rb_first_logged = 0;
        g_sn.rb_sign_logged = 0;
    } else if (st == SN_RB_NO_SYM && reader_on && g_hw.active) {
        if (!g_sn.rb_fail_file)
            sn_rb_write_fail_file();
        if (!g_sn.rb_unavail_logged) {
            g_sn.rb_unavail_logged = 1;
            say("screen-nav: readback unavailable (NVVAVideoSurfaceGetBits not in libnmsdk.so): key frames again");
        }
    }
    if (want) {
        if (!g_nv_lock_on) {
            g_nv_lock_on = 1;
            __sync_synchronize();
            /* barrier: ensure any unlocked display_thread VideoRenderFrame finishes before first readback */
            display_sync();
        }
        g_sn.rb_enabled = 1;
    } else if (g_sn.rb_enabled || g_nv_lock_on) {
        g_sn.rb_enabled = 0;
        sn_hw_drain();
        g_nv_lock_on = 0;
    }
}

/* nav.state: r, or status=0 without one */
static void sn_write(const struct sn_result* r)
{
    static const struct sn_result none;
    static unsigned seq;
    const struct sn_result* v = r ? r : &none;
    char text[300];
    const int m = snprintf(text, sizeof(text),
                           "seq=%u\nstatus=%d\ntype=%d\nangle=%d\nhas_angle=%d\ndist_m=%ld\ndist_text=%s\nunit=%d\n"
                           "road=\ntype2=-1\nroad2=\nlanes=\nexits=\nsrc=screen\n",
                           ++seq, r != 0, v->type, v->angle, v->has_angle, v->dist_m, v->dist_text, v->unit);
    const int fd = open(NAV_STATE ".sn", O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0)
        return;
    if (write(fd, text, (size_t)m) == m)
        rename(NAV_STATE ".sn", NAV_STATE);
    close(fd);
}

/* the picture's top half (the regions read) as snapshots/sn-NN.pgm, the first free NN; 0 when all 16 are there */
static int sn_save(const char* what)
{
    char path[sizeof(RT_DIR) + 24];
    int i = 0;
    mkdir(RT_DIR "/snapshots", 0755);
    do
        snprintf(path, sizeof(path), RT_DIR "/snapshots/sn-%02d.pgm", i);
    while (access(path, F_OK) == 0 && ++i < 16);
    FILE* f = i < 16 ? fopen(path, "wb") : 0;
    if (!f)
        return 0;
    fprintf(f, "P5 %d %d 255\n", g_sn.w, g_sn.h / 2);
    fwrite(g_sn.y, 1, (size_t)g_sn.w * (size_t)(g_sn.h / 2), f);
    fclose(f);
    say("screen-nav: picture saved as %s (%s)", path + sizeof(RT_DIR), what);
    return 1;
}

/* a picture's luma (its shown rows) into y, with the sign its chroma into uv */
static void sn_luma(const AVFrame* f)
{
    g_sn.w = f->width;
    g_sn.h = shown_rows(f->height);
    for (int row = 0; row < g_sn.h; ++row)
        memcpy(g_sn.y + (size_t)row * g_sn.w, f->data[0] + (size_t)row * f->linesize[0], (size_t)g_sn.w);
    const size_t cw = (size_t)(g_sn.w / 2), ch = (size_t)(g_sn.h / 2);
    for (size_t row = 0; g_sn.uv && row < 2 * ch; ++row)
        memcpy(g_sn.uv + row * cw, f->data[1 + row / ch] + (row % ch) * (size_t)f->linesize[1 + row / ch], cw);
}

/* --hw: the reader's own decoder, for key frames only; opened on the main thread */
static int sn_decoder(void)
{
    AVCodec* codec = avcodec_find_decoder(AV_CODEC_ID_H264);
    g_sn.dec = codec ? avcodec_alloc_context3(codec) : 0;
    g_sn.pic = av_frame_alloc();
    if (!g_sn.dec || !g_sn.pic)
        return -1;
    g_sn.dec->thread_count = 1;
    g_sn.dec->flags |= AV_CODEC_FLAG_LOW_DELAY;
    return avcodec_open2(g_sn.dec, codec, 0) < 0 ? -1 : 0;
}

/* --hw: the key frame's access unit -> y; 0 when a picture came out */
static int sn_decode(void)
{
    AVPacket pkt;
    int got = 0, r = -1;
    av_init_packet(&pkt);
    pkt.data = g_sn.au;
    pkt.size = (int)g_sn.au_n;
    if (avcodec_decode_video2(g_sn.dec, g_sn.pic, &got, &pkt) >= 0 && !got) {   /* held back: drained */
        pkt.data = 0;
        pkt.size = 0;
        avcodec_decode_video2(g_sn.dec, g_sn.pic, &got, &pkt);
    }
    const AVFrame* f = g_sn.pic;
    if (got && (f->format == AV_PIX_FMT_YUV420P || f->format == AV_PIX_FMT_YUVJ420P) &&
        (size_t)f->width * shown_rows(f->height) <= g_sn.y_cap) {
        sn_luma(f);
        r = 0;
    }
    avcodec_flush_buffers(g_sn.dec);   /* every key frame alone: nothing kept for the next */
    return r;
}

/* with the lock, the thread idle or done: turned off (settings_poll), its last arrow cleared at once (an Android Auto
 * session right after CarPlay would show it for nbt_cluster's 15 s); the sign's chroma freed and its file removed */
static void sn_off(void)
{
    if (!g_sn.on) {
        if (g_sn.showing) {
            if (!sn_other())
                sn_write(0);
            g_sn.showing = 0;
            say("screen-nav: off, its arrow cleared");
        }
    }
    if (!g_sn.on && !g_sn.sign) {
        if (g_sn.uv_raw) {
            free(g_sn.uv_raw);
            g_sn.uv_raw = 0;
            g_sn.uv_raw_cap = 0;
        }
        sn_hw_slot_clear(&g_sn.hw_slot, sn_av_unref);
    }
    if (!g_sn.sign && g_sn.uv) {
        free(g_sn.uv);
        g_sn.uv = 0;
        g_sn.uv_cap = 0;
        memset(&g_sli, 0, sizeof(g_sli));
        unlink(SLI_OUT_FILE);
        say("speed limit sign: off, its file removed");
    }
}

/* log NVVA surface geometry and _NVVAVideoSurfaceGetLayout numbers once at the first readback */
static void sn_log_layout(void* surface)
{
    const unsigned sw = *(const uint16_t*)((const uint8_t*)surface + 0x1c);
    const unsigned sh = *(const uint16_t*)((const uint8_t*)surface + 0x1e);
    const unsigned fmt = *(const uint32_t*)((const uint8_t*)surface + 0x24);
    const unsigned pitch = *(const uint16_t*)((const uint8_t*)surface + 0x6c);
    if (g_car.get_layout) {
        uint32_t dev_f = 0, f30 = 0, flags = 0;
        uint64_t f2c = 0, base = 0, f78 = 0, off_yt = 0, off_yb = 0, off_ct = 0, off_cb = 0;
        void* f80 = 0;
        g_car.get_layout(surface, &dev_f, &f30, &f2c, &base, &f78, &f80, &flags, &off_yt, &off_yb, &off_ct, &off_cb);
        say("screen-nav: surface layout %ux%u (pitch %u, fmt %u, flags 0x%x, y 0x%llx/0x%llx, uv 0x%llx/0x%llx)",
            sw, sh, pitch, fmt, flags, (unsigned long long)off_yt, (unsigned long long)off_yb,
            (unsigned long long)off_ct, (unsigned long long)off_cb);
    } else {
        say("screen-nav: surface %ux%u (pitch %u, fmt %u; no _NVVAVideoSurfaceGetLayout)", sw, sh, pitch, fmt);
    }
}

static void sn_hw_release_taken(void)
{
    av_frame_unref(g_sn.hw_taken);
    pthread_mutex_lock(&g_sn.lock);
    g_sn.hw_reading = 0;
    pthread_cond_signal(&g_sn.hw_done);
    pthread_mutex_unlock(&g_sn.lock);
}

static int sn_have_fast_luma(void)
{
    return g_car.memfetch2d && g_car.sem_acq && g_car.sem_rel && g_car.kickoff;
}

/* reader thread: copy from the car's decoded NVVA surface under g_nv_lock, release g_sn.hw_taken immediately after
 * the copy, and track failures.
 *   - want_full == 0 && sn_have_fast_luma(): top-half luma only via nvvaMemfetch2D (300 KB vs 900 KB, ~21 ms on car).
 *   - else (want_full == 1 or fast-luma symbols absent): full frame via NVVAVideoSurfaceGetBits mode 0 (NV12, ~58 ms
 *     via memcpy; car 2026-12-16 showed mode 1 YV12 took 129 ms because libnmsdk 0x6e440 does byte-by-byte reads from
 *     the uncached GPU staging buffer) + cached-RAM de-interleave into g_sn.uv when want_full is set (< 0.5 ms).
 * Sets *got_chroma = 1 when g_sn.uv was freshly populated. Returns 1 when g_sn.y is ready. */
static int sn_readback_surface(void* surface, int pic_w, int pic_h, int want_full, int* got_chroma,
                               struct sn_rb_stats* rb_st)
{
    *got_chroma = 0;
    if (!g_sn.rb_layout_logged) {
        g_sn.rb_layout_logged = 1;
        sn_log_layout(surface);
    }
    const unsigned sw = *(const uint16_t*)((const uint8_t*)surface + 0x1c);
    const unsigned sh = *(const uint16_t*)((const uint8_t*)surface + 0x1e);
    const unsigned fmt = *(const uint32_t*)((const uint8_t*)surface + 0x24);
    const int out_h = shown_rows(pic_h);
    const int top_rows = ((out_h / 2) + 1) & ~1;
    const int fast_luma = !want_full && sn_have_fast_luma();
    int ok_rb = 0;
    long long rb_us = 0;
    if (sw < (unsigned)pic_w || sh < (unsigned)pic_h || sw > 4096 || sh > 4096 || (sw & 1) || (sh & 3) || fmt != 0) {
        sn_hw_release_taken();
        say("screen-nav: unexpected surface %ux%u (fmt %u) for picture %dx%d", sw, sh, fmt, pic_w, pic_h);
    } else if (fast_luma) {
        const size_t y_need = (size_t)sw * (size_t)top_rows;
        if (y_need > g_sn.y_cap) {
            free(g_sn.y);
            g_sn.y_cap = (g_sn.y = (uint8_t*)malloc(y_need)) ? y_need : 0;
        }
        if (!g_sn.y) {
            sn_hw_release_taken();
            return 0;
        }
        void* const dev = *(void* const*)((const uint8_t*)surface + 0x18);
        void* const ch = dev ? *(void* const*)((const uint8_t*)dev + 0x534) : 0;
        const long long rb_t0 = now_us();
        if (ch && top_rows >= 2 && sw >= 16) {
            void* const sem = (uint8_t*)surface + 0x70;
            const uint8_t flags = *(const uint8_t*)((const uint8_t*)surface + 0x48);
            uint64_t y_top = 0, y_bot = 0;
            memcpy(&y_top, (const uint8_t*)surface + 0x4c, sizeof(y_top));
            memcpy(&y_bot, (const uint8_t*)surface + 0x54, sizeof(y_bot));
            if (y_bot != 0 && y_bot != y_top) {
                const uint32_t field_h = sh >> 1;
                const uint32_t copy_h = (uint32_t)(top_rows >> 1);
                sn_rb_canary_fill(g_sn.y, (int)sw, top_rows);
                pthread_mutex_lock(&g_nv_lock);
                const uint32_t seq = g_car.sem_acq(ch, sem);
                g_car.memfetch2d(ch, y_top, flags, sw, field_h, 0, 0, sw, copy_h, sw * 2, g_sn.y);
                g_car.memfetch2d(ch, y_bot, flags, sw, field_h, 0, 0, sw, copy_h, sw * 2, g_sn.y + sw);
                g_car.sem_rel(ch, sem, seq);
                g_car.kickoff(ch);
                pthread_mutex_unlock(&g_nv_lock);
                ok_rb = sn_rb_canary_written(g_sn.y, (int)sw, top_rows);
            }
        }
        rb_us = now_us() - rb_t0;
        sn_hw_release_taken();
    } else {
        const size_t y_need = (size_t)sw * (size_t)sh;
        const size_t uv_raw_need = (size_t)sw * (size_t)(sh / 2);
        const size_t uv_need = want_full ? (size_t)(pic_w / 2) * (size_t)(out_h / 2) * 2 : 0;
        if (y_need > g_sn.y_cap) {
            free(g_sn.y);
            g_sn.y_cap = (g_sn.y = (uint8_t*)malloc(y_need)) ? y_need : 0;
        }
        if (uv_raw_need > g_sn.uv_raw_cap) {
            free(g_sn.uv_raw);
            g_sn.uv_raw_cap = (g_sn.uv_raw = (uint8_t*)malloc(uv_raw_need)) ? uv_raw_need : 0;
        }
        if (want_full && uv_need > g_sn.uv_cap) {
            free(g_sn.uv);
            g_sn.uv_cap = (g_sn.uv = (uint8_t*)calloc(uv_need, 1)) ? uv_need : 0;
        }
        if (!g_sn.y || !g_sn.uv_raw || (want_full && !g_sn.uv)) {
            sn_hw_release_taken();
            return 0;
        }
        void* planes[3] = {g_sn.y, g_sn.uv_raw, 0};
        uint32_t strides[3] = {(uint32_t)sw, (uint32_t)sw, 0};
        const long long rb_t0 = now_us();
        pthread_mutex_lock(&g_nv_lock);
        ok_rb = g_car.get_bits(surface, SN_RB_MODE_NV12, planes, strides) != 0;
        pthread_mutex_unlock(&g_nv_lock);
        rb_us = now_us() - rb_t0;
        sn_hw_release_taken();
    }
    const int tripped = sn_rb_stats_record_kind(rb_st, ok_rb, fast_luma, rb_us, SN_RB_FAIL_LIMIT);
    if (!ok_rb) {
        say("screen-nav: surface readback failed (%d in a row, %lld us)", rb_st->fail_streak, rb_us);
        if (tripped) {
            char why[64];
            snprintf(why, sizeof(why), "surface readback failed %d times in a row", rb_st->fail_streak);
            sn_rb_trigger_fallback(why);
        }
        return 0;
    }
    g_sn.w = pic_w;
    g_sn.h = out_h;
    sn_compact_luma(g_sn.y, (int)sw, g_sn.w, fast_luma ? top_rows : g_sn.h);
    if (want_full && g_sn.uv) {
        const int cw = g_sn.w / 2, ch = g_sn.h / 2;
        sn_nv12_deinterleave(g_sn.uv_raw, (int)sw, g_sn.uv, g_sn.uv + (size_t)cw * (size_t)ch, cw, ch);
        *got_chroma = 1;
        if (!g_sn.rb_sign_logged) {
            g_sn.rb_sign_logged = 1;
            say("screen-nav: speed sign chroma from the car's surface (%dx%d, mode %d NV12 -> U/V planar)", g_sn.w,
                g_sn.h, SN_RB_MODE_NV12);
        }
    }
    if (!g_sn.rb_first_logged) {
        g_sn.rb_first_logged = 1;
        say("screen-nav: readback from the car's surface (%dx%d, %s) in %lld us", g_sn.w, g_sn.h,
            fast_luma ? "top-half luma nvvaMemfetch2D" : "mode 0 NV12", rb_us);
    }
    return 1;
}

static void* sn_thread(void* arg)
{
    (void)arg;
    struct sched_param sp;
    int policy, same = 0, full = 0, reads = 0, keys = 0, decoded = 0;
    if (pthread_getschedparam(pthread_self(), &policy, &sp) == 0 && sp.sched_priority > 8) {   /* below iDrive: above */
        sp.sched_priority = 8;
        pthread_setschedparam(pthread_self(), policy, &sp);
    }
    static struct sn_result r, last, shown, prev_r;   /* zeroed: one thread */
    static struct sn_hang hang;
    static struct sn_card_sig prev_sig, cur_sig;
    int hung = 0, prev_ok = 0;
    struct sn_rb_stats rb_st;
    memset(&rb_st, 0, sizeof(rb_st));
    long long seen = 0, written = 0, saved = -30000, since = now_ms(), sum_us = 0, max_us = 0, bytes = 0, max_bytes = 0;
    long long cpu_since = 0, first = 0, last_sli_ms = 0, prev_full_sn_ms = 0;
    for (;;) {
        pthread_mutex_lock(&g_sn.lock);
        while (!g_sn.busy)
            pthread_cond_wait(&g_sn.go, &g_sn.lock);
        g_sn.in_flight = 1;
        const int card = 0;   /* Waze's turn card: the AltScreen's now (nbt_carplay, cp_alt.c, 2026-12-19) */
        const int sign = g_sn.sign;
        const enum sn_work work = g_sn.work;
        if (g_sn.rb_reset_streak) {
            rb_st.fail_streak = 0;
            g_sn.rb_reset_streak = 0;
        }
        void* rb_surf = 0;
        int rb_w = 0, rb_h = 0, rb_have = 0;
        if (work == SN_WORK_HW) {
            rb_have = sn_hw_slot_take(&g_sn.hw_slot, g_sn.hw_taken, &rb_surf, &rb_w, &rb_h, now_ms(),
                                      SN_RB_MAX_AGE_MS, sn_av_move, sn_av_unref);
            if (rb_have > 0)
                g_sn.hw_reading = 1;
        }
        pthread_mutex_unlock(&g_sn.lock);
        if (work == SN_WORK_HW && rb_have <= 0) {
            pthread_mutex_lock(&g_sn.lock);
            sn_off();
            if (g_sn.hw_slot.has_pending && sn_readback_active()) {
                g_sn.work = SN_WORK_HW;
                g_sn.busy = 1;
            } else {
                if (g_sn.hw_slot.has_pending)
                    sn_hw_slot_clear(&g_sn.hw_slot, sn_av_unref);
                g_sn.work = SN_WORK_NONE;
                g_sn.busy = 0;
                g_sn.in_flight = 0;
            }
            pthread_mutex_unlock(&g_sn.lock);
            continue;
        }
        const long long t0 = now_us();
        /* Read speed-limit signs on both Android Auto (Waze / Google Maps, bottom half) and CarPlay (Waze, top half),
         * including cruising without an active route (nbt_cluster displays speed-only when nav is idle). */
        const int other = 0, need = sign;
        if (!need)
            prev_sig.valid = 0;
        int pic = 0, got_chroma = 0;
        if (work == SN_WORK_HW) {
            if (need && !g_quit) {
                /* the sign needs the colour: every read the whole picture (the luma-only reads in between were the
                 * turn card's, read off the AltScreen now) */
                const int want_full = sign;
                pic = sn_readback_surface(rb_surf, rb_w, rb_h, want_full, &got_chroma, &rb_st);
            } else {
                sn_hw_release_taken();
            }
        } else if (work == SN_WORK_AU) {
            pic = need && sn_decode() == 0;
            got_chroma = pic && sign && g_sn.uv != 0;
            if (need) {
                ++decoded;
                bytes += (long long)g_sn.au_n;
                max_bytes = (long long)g_sn.au_n > max_bytes ? (long long)g_sn.au_n : max_bytes;
                if (!keys++)
                    say("screen-nav: reading key frames (hardware decoding), the first %s in %lld us",
                        pic ? "decoded" : "NOT decoded", now_us() - t0);
            }
        } else if (work == SN_WORK_CPU) {
            pic = need;
            got_chroma = pic && sign && g_sn.uv != 0;
        }
        if (pic && got_chroma && g_sn.uv) {
            int alert = 0;
            const int x_aspect_q8 = (!g_carplay && g_opt.width > g_sn.w && g_sn.w > 0) ? (g_opt.width * 256) / g_sn.w : 256;
            /* Scan full height (up to 96%) on both Android Auto and CarPlay so bottom-placed signs
             * (Android Auto Waze/Google Maps and CarPlay AMap/Gaode Maps) are detected too. */
            sli_y1_pct = 96;
            const int speed = sli_analyze_yuv_aspect(g_sn.y, g_sn.w, g_sn.uv,
                                                     g_sn.uv + (size_t)(g_sn.w / 2) * (size_t)(g_sn.h / 2), g_sn.w / 2,
                                                     g_sn.w & ~1, g_sn.h & ~1, x_aspect_q8, &alert);
            last_sli_ms = now_ms();
            sli_track(speed, alert, last_sli_ms);
        }
        int ok = 0;
        if (card && pic && !other) {
            if (work == SN_WORK_HW) {
                const long long t_sn = now_ms();
                sn_card_sig_compute(g_sn.y, g_sn.w, g_sn.h, g_sn.w, &cur_sig);
                if (same != 1 && t_sn - prev_full_sn_ms < SN_RB_SIG_REFRESH_MS &&
                    sn_card_sig_same(&prev_sig, &cur_sig, SN_RB_SIG_TOL)) {
                    ++rb_st.skipped_static;
                    ok = prev_ok;
                    r = prev_r;
                } else {
                    ok = sn_read(g_sn.y, g_sn.w, g_sn.h, g_sn.w, &r);
                    prev_sig = cur_sig;
                    prev_ok = ok;
                    prev_r = r;
                    prev_full_sn_ms = t_sn;
                }
            } else {
                prev_sig.valid = 0;
                ok = sn_read(g_sn.y, g_sn.w, g_sn.h, g_sn.w, &r);
            }
        }
        const long long now = now_ms(), us = now_us() - t0;
        if (ok) {   /* a card that does not count down while the car drives: not used (sn_hangs) */
            char cds[2048];
            double kmh;
            if (!panel_read(TRIP_CDS_FILE, cds, sizeof(cds)) || !cds_value(cds, "driving.speedActual", "speedActual", &kmh))
                kmh = -1;
            const int h = sn_hangs(&hang, &r, kmh, now);
            if (h != hung)
                say(h ? "screen-nav: the card still says %s (unit %d) after %.0f m driven: hung, not used" :
                        "screen-nav: the card changes again: %s (unit %d)", r.dist_text, r.unit, hang.m);
            hung = h;
            ok = !h;
        }
        same = ok ? (same && sn_same(&last, &r, 1) ? same + 1 : 1) : 0;
        first = same == 1 ? now : first;
        const int changed = same >= 2 && (!g_sn.showing || !sn_same(&shown, &r, 0));
        int rec = changed && (!g_sn.showing || shown.type != r.type);   /* screennavrec: a new arrow, a lost card */
        if (ok) {
            last = r;
            seen = now;
        }
        if (same >= 2 && (changed || now - written >= 5000)) {
            if (changed)
                say("screen-nav: type %d angle %d, %s (unit %d, %ld m), read in %lld us, %lld ms after the first read",
                    r.type, r.angle, r.dist_text, r.unit, r.dist_m, us, now - first);
            sn_write(&r);
            shown = r;
            g_sn.showing = 1;
            written = now;
        } else if (g_sn.showing && (other || now - seen >= 4000)) {
            if (!other)
                sn_write(0);
            say("screen-nav: %s", other ? "another source guides" : "no card for 4 s");
            g_sn.showing = 0;
            rec = 1;
        }
        /* no write for 6 s while still reading: nbt_cluster drops the arrow at 15 s (car 2026-12-15, f10test18: three
         * times cards were read but no two in a row agreed); each such reading, to see why */
        if (g_sn.showing && pic && !other && now - written >= 6000) {
            if (ok)
                say("screen-nav: %lld s without a write, read: type %d angle %d, %s (unit %d)", (now - written) / 1000,
                    r.type, r.angle, r.dist_text, r.unit);
            else
                say("screen-nav: %lld s without a write, no card read", (now - written) / 1000);
        }
        if (card && !other && !full && (now - saved >= 30000 || (rec && now - saved >= 4000))) {
            saved = now;
            if (access(RT_DIR "/decoder.screennavrec", F_OK) == 0) {
                char what[48];
                snprintf(what, sizeof(what), ok ? "type %d, %s unit %d" : "nothing read", r.type, r.dist_text, r.unit);
                full = !sn_save(what);
            }
        }
        sum_us += us;
        max_us = us > max_us ? us : max_us;
        ++reads;
        if (now - since >= 60000) {
            /* for the tests only (owner 2026-12-15: out again after them): the thread's CPU time, not wall time,
             * key-frame sizes, and hardware surface readback count / failures / timing */
            struct timespec ts;
            const long long cpu = clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts) ? -1 : ts.tv_sec * 1000000LL + ts.tv_nsec / 1000;
            say("screen-nav: %d reads in %lld s, %lld us each, at most %lld; CPU %lld ms (%lld per mille of one CPU); "
                "%d key frames decoded, %lld bytes each, at most %lld; "
                "readback %d ok (%d fast, %d fail, %d static), %lld us each, at most %lld",
                reads, (now - since) / 1000, reads ? sum_us / reads : 0, max_us,
                cpu < 0 ? -1 : (cpu - cpu_since) / 1000, cpu < 0 ? -1 : (cpu - cpu_since) / (now - since),
                decoded, decoded ? bytes / decoded : 0, max_bytes,
                rb_st.ok, rb_st.fast_ok, rb_st.fail, rb_st.skipped_static, sn_rb_stats_avg_us(&rb_st), rb_st.max_us);
            since = now;
            cpu_since = cpu;
            sum_us = max_us = reads = decoded = 0;
            bytes = max_bytes = 0;
            sn_rb_stats_reset_window(&rb_st);
        }
        g_sn.gap = sn_gap_ms(sign && g_sli.hits == 1 && g_sli.cand != g_sli.limit, work == SN_WORK_AU && g_sn.gap,
                             sn_readback_active());   /* still busy: uv and g_sli are the thread's */
        if (!g_sn.gap)
            close(open("/fs/ram3/nbt-aa-native/reader.key", O_WRONLY | O_CREAT, 0644));   /* nbt_carplay's cp_screen */
        pthread_mutex_lock(&g_sn.lock);
        sn_off();
        if (g_sn.hw_slot.has_pending && sn_readback_active()) {
            g_sn.work = SN_WORK_HW;
            g_sn.busy = 1;
        } else {
            if (g_sn.hw_slot.has_pending)
                sn_hw_slot_clear(&g_sn.hw_slot, sn_av_unref);
            g_sn.work = SN_WORK_NONE;
            g_sn.busy = 0;
            g_sn.in_flight = 0;
        }
        pthread_mutex_unlock(&g_sn.lock);
    }
    return 0;
}

/* --hw with readback on: pin the newest hardware-decoded frame in the single snapshot slot (latest wins)
 * and wake the reader thread to read it back from the car's NVVA surface; never blocks on GetBits */
static void sn_post_hw(const AVFrame* f)
{
    const long long now = now_ms();
    if (!g_sn.sign || now - g_sn.at < g_sn.gap || g_sn.thread < 0)
        return;
    const int handle = (int)(intptr_t)f->data[3];
    if (handle < 1 || handle > HW_HANDLES || !g_hw.surf[handle])
        return;
    if (!g_sn.hw_slot.pending && !(g_sn.hw_slot.pending = av_frame_alloc()))
        return;
    if (!g_sn.hw_taken && !(g_sn.hw_taken = av_frame_alloc()))
        return;
    const int pic_w = f->width > 0 ? f->width : g_car.w;
    const int pic_h = f->height > 0 ? f->height : g_car.h;
    int posted = 0;
    pthread_mutex_lock(&g_sn.lock);
    if ((!g_sn.busy || g_sn.work == SN_WORK_HW) && !g_sn.hw_reading) {
        if (sn_hw_slot_put(&g_sn.hw_slot, f, g_hw.surf[handle], pic_w, pic_h, now, sn_av_ref, sn_av_unref) == 0) {
            g_sn.at = now;
            g_sn.work = SN_WORK_HW;
            g_sn.busy = 1;
            pthread_cond_signal(&g_sn.go);
            posted = 1;
        }
    }
    pthread_mutex_unlock(&g_sn.lock);
    if (posted && !g_sn.thread) {
        pthread_t t;
        g_sn.thread = pthread_create(&t, 0, sn_thread, 0) == 0 ? 1 : -1;
        say("screen-nav: reader %s", g_sn.thread > 0 ? "started" : "could not start");
        if (g_sn.thread < 0) {
            pthread_mutex_lock(&g_sn.lock);
            sn_hw_slot_clear(&g_sn.hw_slot, sn_av_unref);
            g_sn.work = SN_WORK_NONE;
            g_sn.busy = 0;
            pthread_mutex_unlock(&g_sn.lock);
        }
    }
}

/* a picture to the reader thread, when that is idle, at most twice a second: f a CPU picture (picture_out), or with
 * --hw (readback off / fallback) au / n a key frame's access unit (decode()); neither (settings_poll, once a second):
 * no new picture for a second on the CPU path, the last one again */
static void sn_post(const AVFrame* f, const uint8_t* au, size_t n)
{
    const long long now = now_ms();
    const int fresh = f || au;
    if (!g_sn.sign || now - g_sn.at < (fresh || g_sn.gap > 1000 ? g_sn.gap : 1000) ||
        (fresh ? g_sn.thread < 0 : g_sn.thread <= 0) ||
        (!fresh && (now - g_win.last_picture > 60000 || g_hw.active || g_sn.dec || g_win.shown != 1)))
        return;   /* --hw: key frames or surface frames arrive on their own, and re-reading g_sn.y would agree with
                   * itself; not on screen: no new picture is no still picture */
    if (au && !g_sn.dec && sn_decoder() < 0) {
        g_sn.thread = -1;
        say("screen-nav: no decoder for the key frames");
        return;
    }
    g_sn.at = now;
    pthread_mutex_lock(&g_sn.lock);
    const size_t need = (size_t)g_car.w * g_car.h;
    if (!g_sn.busy && need > g_sn.y_cap) {
        free(g_sn.y);
        g_sn.y_cap = (g_sn.y = (uint8_t*)malloc(need)) ? need : 0;
    }
    if (!g_sn.busy && g_sn.y) {
        if (g_sn.sign && g_sn.uv_cap < g_sn.y_cap / 2) {   /* zeroed: an old luma read again has no red */
            free(g_sn.uv);
            g_sn.uv_cap = (g_sn.uv = (uint8_t*)calloc(g_sn.y_cap / 2, 1)) ? g_sn.y_cap / 2 : 0;
        }
        g_sn.au_n = 0;
        if (f) {
            sn_luma(f);
            g_sn.work = SN_WORK_CPU;
            g_sn.busy = 1;
            pthread_cond_signal(&g_sn.go);
        } else if (au) {
            if (n + AV_INPUT_BUFFER_PADDING_SIZE > g_sn.au_cap) {
                free(g_sn.au);
                g_sn.au_cap = n + AV_INPUT_BUFFER_PADDING_SIZE + 65536;
                if (!(g_sn.au = (uint8_t*)malloc(g_sn.au_cap)))
                    g_sn.au_cap = 0;
            }
            if (g_sn.au) {
                memcpy(g_sn.au, au, n);
                memset(g_sn.au + n, 0, AV_INPUT_BUFFER_PADDING_SIZE);
                g_sn.au_n = n;
                g_sn.work = SN_WORK_AU;
                g_sn.busy = 1;
                pthread_cond_signal(&g_sn.go);
            }
        } else {
            g_sn.work = SN_WORK_CPU;
            g_sn.busy = 1;
            pthread_cond_signal(&g_sn.go);
        }
    }
    pthread_mutex_unlock(&g_sn.lock);
    if (!g_sn.thread) {
        pthread_t t;
        g_sn.thread = pthread_create(&t, 0, sn_thread, 0) == 0 ? 1 : -1;
        say("screen-nav: reader %s", g_sn.thread > 0 ? "started" : "could not start");
    }
}

/* once a second: the settings iDrive's menu changes while we run (aa_entry_plugin): the box's size,
 * the frame rate overlay, the overlays' places; a few access() / small reads, nothing else */
static void settings_poll(long long now)
{
    layout_poll();
    /* always with CarPlay unless the arrows are off (an option, decoder.screennav, until 2026-12-21) */
    const int sn_on = g_carplay && access(RT_DIR "/cluster-nav-off", F_OK) != 0;
    if (sn_on != g_sn.on)
        say("screen-nav %s", sn_on ? "on" : "off");
    static int said;
    const int sign_flag = access(RT_DIR "/decoder.speedlimit", F_OK) == 0 && access(RT_DIR "/cluster-nav-off", F_OK) != 0;
    sli_overspeed_alert = access(RT_DIR "/hud-hide-overspeed", F_OK) != 0;
    const int sign = sign_flag;   /* Both Android Auto and CarPlay (Waze / Google Maps) */
    if (sign_flag && !sign && !said) {
        said = 1;
        say("speed sign: only for Waze, with \"Show Waze arrows from the CarPlay picture\"");
    }
    if (sign != g_sn.sign)
        say("speed limit sign %s", sign ? "on" : "off");
    sn_readback_poll(sign);
    g_sn.sign = sign;
    g_sn.on = sn_on;
    pthread_mutex_lock(&g_sn.lock);
    if (!g_sn.busy)
        sn_off();
    pthread_mutex_unlock(&g_sn.lock);
    sn_post(0, 0, 0);
    char size[16] = "";
    panel_read(RT_DIR "/decoder.panelsize", size, sizeof(size));
    if (strcmp(size, g_panel_size) != 0) {
        box_take();
        panel_geometry();
        g_panel.text_at = 0;
        say("panel: size now %s", g_panel.paged ? "small" : "full");
    }
    const int fps_on = access(RT_DIR "/decoder.showfps", F_OK) == 0;
    if (fps_on != g_fps.on) {
        g_fps.on = fps_on;
        say("frame rate overlay %s", fps_on ? "on" : "off");
    }
    if (g_fps.on || g_sub.fps_in)
        fps_policy(now);
    else
        g_fps.at = 0;
}

/* every window policy round (main thread). The box: drawn every second (the short-term average speed integrates
 * there); put into the picture only while Android Auto's window is shown, it hides and shows with that window by
 * itself (it is part of the window's picture); /fs/ram3/nbt-aa-panel-off ("Show info overlay") hides it. The volume popup:
 * vol_policy. One upload for both. */
/* ---- Display Pixel & Edge Test Grid (WebUI > Settings > Display) ----------------------------------------------------- */
#define DISPLAY_GRID_FILE "/fs/ram3/nbt-display-grid"
enum { DISPLAY_GRID_TTL_S = 300 };

static void grid_px(int x, int y, uint8_t v)
{
    if (x >= 0 && x < g_sub.fw && y >= 0 && y < g_sub.fh)
        g_sub.frame[(size_t)y * g_sub.fw + x] = v;
}

static void grid_rect(int x, int y, int w, int h, uint8_t v)
{
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c)
            grid_px(x + c, y + r, v);
}

/* Compact 5x7 uppercase/digit font for crisp 1:1 pixel coordinates on any screen */
static const uint8_t* grid_glyph(char ch)
{
    static const uint8_t digits[10][7] = {
        {0x0e,0x11,0x13,0x15,0x19,0x11,0x0e}, /* 0 */
        {0x04,0x0c,0x04,0x04,0x04,0x04,0x0e}, /* 1 */
        {0x0e,0x11,0x01,0x02,0x04,0x08,0x1f}, /* 2 */
        {0x1f,0x02,0x04,0x02,0x01,0x11,0x0e}, /* 3 */
        {0x02,0x06,0x0a,0x12,0x1f,0x02,0x02}, /* 4 */
        {0x1f,0x10,0x1e,0x01,0x01,0x11,0x0e}, /* 5 */
        {0x06,0x08,0x10,0x1e,0x11,0x11,0x0e}, /* 6 */
        {0x1f,0x01,0x02,0x04,0x08,0x08,0x08}, /* 7 */
        {0x0e,0x11,0x11,0x0e,0x11,0x11,0x0e}, /* 8 */
        {0x0e,0x11,0x11,0x0f,0x01,0x02,0x0c}, /* 9 */
    };
    static const uint8_t letters[26][7] = {
        {0x0e,0x11,0x11,0x1f,0x11,0x11,0x11}, /* A */
        {0x1e,0x11,0x11,0x1e,0x11,0x11,0x1e}, /* B */
        {0x0e,0x11,0x10,0x10,0x10,0x11,0x0e}, /* C */
        {0x1c,0x12,0x11,0x11,0x11,0x12,0x1c}, /* D */
        {0x1f,0x10,0x10,0x1e,0x10,0x10,0x1f}, /* E */
        {0x1f,0x10,0x10,0x1e,0x10,0x10,0x10}, /* F */
        {0x0e,0x11,0x10,0x17,0x11,0x11,0x0f}, /* G */
        {0x11,0x11,0x11,0x1f,0x11,0x11,0x11}, /* H */
        {0x0e,0x04,0x04,0x04,0x04,0x04,0x0e}, /* I */
        {0x07,0x02,0x02,0x02,0x02,0x12,0x0c}, /* J */
        {0x11,0x12,0x14,0x18,0x14,0x12,0x11}, /* K */
        {0x10,0x10,0x10,0x10,0x10,0x10,0x1f}, /* L */
        {0x11,0x1b,0x15,0x15,0x11,0x11,0x11}, /* M */
        {0x11,0x19,0x15,0x13,0x11,0x11,0x11}, /* N */
        {0x0e,0x11,0x11,0x11,0x11,0x11,0x0e}, /* O */
        {0x1e,0x11,0x11,0x1e,0x10,0x10,0x10}, /* P */
        {0x0e,0x11,0x11,0x11,0x15,0x12,0x0d}, /* Q */
        {0x1e,0x11,0x11,0x1e,0x14,0x12,0x11}, /* R */
        {0x0f,0x10,0x10,0x0e,0x01,0x01,0x1e}, /* S */
        {0x1f,0x04,0x04,0x04,0x04,0x04,0x04}, /* T */
        {0x11,0x11,0x11,0x11,0x11,0x11,0x0e}, /* U */
        {0x11,0x11,0x11,0x11,0x11,0x0a,0x04}, /* V */
        {0x11,0x11,0x11,0x15,0x15,0x15,0x0a}, /* W */
        {0x11,0x11,0x0a,0x04,0x0a,0x11,0x11}, /* X */
        {0x11,0x11,0x0a,0x04,0x04,0x04,0x04}, /* Y */
        {0x1f,0x01,0x02,0x04,0x08,0x10,0x1f}, /* Z */
    };
    static const uint8_t comma[7] = {0x00,0x00,0x00,0x00,0x00,0x06,0x04};
    static const uint8_t colon[7] = {0x00,0x04,0x04,0x00,0x04,0x04,0x00};
    static const uint8_t dash[7]  = {0x00,0x00,0x00,0x1f,0x00,0x00,0x00};
    static const uint8_t eq[7]    = {0x00,0x00,0x1f,0x00,0x1f,0x00,0x00};
    static const uint8_t slash[7] = {0x01,0x02,0x02,0x04,0x08,0x08,0x10};
    static const uint8_t pipe[7]  = {0x04,0x04,0x04,0x04,0x04,0x04,0x04};
    static const uint8_t lparen[7]= {0x02,0x04,0x08,0x08,0x08,0x04,0x02};
    static const uint8_t rparen[7]= {0x08,0x04,0x02,0x02,0x02,0x04,0x08};
    static const uint8_t dot[7]   = {0x00,0x00,0x00,0x00,0x00,0x0c,0x0c};
    static const uint8_t blank[7] = {0,0,0,0,0,0,0};
    if (ch >= '0' && ch <= '9') return digits[ch - '0'];
    if (ch >= 'A' && ch <= 'Z') return letters[ch - 'A'];
    if (ch >= 'a' && ch <= 'z') return letters[ch - 'a'];
    if (ch == ',') return comma;
    if (ch == ':') return colon;
    if (ch == '-') return dash;
    if (ch == '=') return eq;
    if (ch == '/') return slash;
    if (ch == '|') return pipe;
    if (ch == '(') return lparen;
    if (ch == ')') return rparen;
    if (ch == '.') return dot;
    return blank;
}

static void grid_text(int x, int y, int scale, const char* s, uint8_t fg, uint8_t bg)
{
    const int len = (int)strlen(s);
    const int tw = len * 6 * scale + 4;
    const int th = 7 * scale + 4;
    if (bg)
        grid_rect(x - 2, y - 2, tw, th, bg);
    for (int i = 0; i < len; ++i) {
        const uint8_t* g = grid_glyph(s[i]);
        for (int r = 0; r < 7; ++r) {
            for (int c = 0; c < 5; ++c) {
                if (g[r] & (1 << (4 - c)))
                    grid_rect(x + (i * 6 + c) * scale, y + r * scale, scale, scale, fg);
            }
        }
    }
}

static void grid_draw(void)
{
    const int fw = g_sub.fw, fh = g_sub.fh;
    const uint8_t fg = (uint8_t)(15 << 4 | VOL_PALE);   /* solid bright white */
    const uint8_t bg = (uint8_t)(12 << 4 | VOL_DARK);   /* translucent dark backing */
    const uint8_t dim = (uint8_t)(11 << 4 | VOL_EDGE);  /* medium grey guide lines */
    char buf[96];

    memset(g_sub.frame, 0, (size_t)fw * fh);

    /* Outer edge frame: 2 px dark halo + 2 px bright white right at 0..fw-1 / 0..fh-1 */
    grid_rect(0, 0, fw, 4, bg);
    grid_rect(0, fh - 4, fw, 4, bg);
    grid_rect(0, 0, 4, fh, bg);
    grid_rect(fw - 4, 0, 4, fh, bg);
    grid_rect(0, 0, fw, 2, fg);
    grid_rect(0, fh - 2, fw, 2, fg);
    grid_rect(0, 0, 2, fh, fg);
    grid_rect(fw - 2, 0, 2, fh, fg);

    /* Corner L-brackets (28 px) */
    grid_rect(2, 2, 28, 3, fg);         grid_rect(2, 2, 3, 28, fg);
    grid_rect(fw - 30, 2, 28, 3, fg);   grid_rect(fw - 5, 2, 3, 28, fg);
    grid_rect(2, fh - 5, 28, 3, fg);    grid_rect(2, fh - 30, 3, 28, fg);
    grid_rect(fw - 30, fh - 5, 28, 3, fg); grid_rect(fw - 5, fh - 30, 3, 28, fg);

    /* Ruler ticks every 50 px, exact pixel numbers every 100 px (mapped to window coords) */
    for (int x = 50; x < fw - 20; x += 50) {
        const int major = (x % 100) == 0;
        const int len = major ? 16 : 9;
        grid_rect(x - 1, 2, 3, len, bg);
        grid_rect(x, 2, 1, len, fg);
        grid_rect(x - 1, fh - 2 - len, 3, len, bg);
        grid_rect(x, fh - 2 - len, 1, len, fg);
        if (major && x >= 100 && x <= fw - 80) {
            const int wx = (g_opt.width == fw) ? x : (x * g_opt.width + fw / 2) / fw;
            snprintf(buf, sizeof(buf), "%d", wx);
            const int lx = x - ((int)strlen(buf) * 6) / 2;
            grid_text(lx, 21, 1, buf, fg, bg);
            grid_text(lx, fh - 29, 1, buf, fg, bg);
        }
    }
    for (int y = 50; y < fh - 20; y += 50) {
        const int major = (y % 100) == 0;
        const int len = major ? 16 : 9;
        grid_rect(2, y - 1, len, 3, bg);
        grid_rect(2, y, len, 1, fg);
        grid_rect(fw - 2 - len, y - 1, len, 3, bg);
        grid_rect(fw - 2 - len, y, len, 1, fg);
        if (major && y >= 100 && y <= fh - 60) {
            const int wy = (g_opt.height == fh) ? y : (y * g_opt.height + fh / 2) / fh;
            snprintf(buf, sizeof(buf), "%d", wy);
            grid_text(21, y - 3, 1, buf, fg, bg);
            grid_text(fw - 21 - (int)strlen(buf) * 6, y - 3, 1, buf, fg, bg);
        }
    }

    /* 40 px side safe-margin dashed lines (MINI curved corners / bezel check) */
    for (int y = 36; y < fh - 36; y += 12) {
        grid_rect(40, y, 1, 6, dim);
        grid_rect(fw - 41, y, 1, 6, dim);
    }
    grid_text(44, 42, 1, "40", fg, bg);
    grid_text(fw - 58, 42, 1, "40", fg, bg);

    /* Center crosshair + true 1:1 aspect-ratio circle (r = fh/3) */
    const int cx = fw / 2, cy = fh / 2;
    const int rad = fh / 3;
    for (int x = cx - rad - 24; x <= cx + rad + 24; x += 4)
        grid_rect(x, cy, 2, 1, dim);
    for (int y = cy - rad - 24; y <= cy + rad + 24; y += 4)
        grid_rect(cx, y, 1, 2, dim);
    for (int deg = 0; deg < 720; ++deg) {
        const double a = (double)deg * 3.14159265358979 / 360.0;
        const int px = cx + (int)(cos(a) * rad + (cos(a) >= 0 ? 0.5 : -0.5));
        const int py = cy + (int)(sin(a) * rad + (sin(a) >= 0 ? 0.5 : -0.5));
        grid_rect(px - 1, py - 1, 3, 3, bg);
        grid_px(px, py, fg);
        grid_px(px + 1, py, fg);
        grid_px(px, py + 1, fg);
    }

    /* 4 corner coordinate labels */
    grid_text(8, 8, 2, "0,0", fg, bg);
    snprintf(buf, sizeof(buf), "%d,0", g_opt.width - 1);
    grid_text(fw - 8 - (int)strlen(buf) * 12, 8, 2, buf, fg, bg);
    snprintf(buf, sizeof(buf), "0,%d", g_opt.height - 1);
    grid_text(8, fh - 22, 2, buf, fg, bg);
    snprintf(buf, sizeof(buf), "%d,%d", g_opt.width - 1, g_opt.height - 1);
    grid_text(fw - 8 - (int)strlen(buf) * 12, fh - 22, 2, buf, fg, bg);

    /* Center telemetry banner */
    const int need_reboot = (g_opt.width != fw || g_opt.height != fh);
    snprintf(buf, sizeof(buf), "WIN %dX%d  BUF %dX%d%s", g_opt.width, g_opt.height, fw, fh,
             need_reboot ? " (REBOOT 1:1)" : " (1:1 NATIVE)");
    grid_text(cx - (int)strlen(buf) * 6, cy - 22, 2, buf, fg, bg);
    snprintf(buf, sizeof(buf), "CIRCLE = 1:1 ASPECT CHECK  |  EDGE = EXACT PX");
    grid_text(cx - (int)strlen(buf) * 3, cy + 8, 1, buf, fg, bg);
    snprintf(buf, sizeof(buf), "HIDE IN WEBUI > DISPLAY (AUTO-OFF 5M)");
    grid_text(cx - (int)strlen(buf) * 3, cy + 22, 1, buf, fg, bg);

    g_sub.upload = 1;
}

static void grid_policy(void)
{
    static int last_w, last_h, last_fw, last_fh;
    struct stat st;
    int want = 0;
    if (stat(DISPLAY_GRID_FILE, &st) == 0) {
        if (time(0) - st.st_mtime <= DISPLAY_GRID_TTL_S)
            want = 1;
        else
            unlink(DISPLAY_GRID_FILE);
    }
    if (want && g_win.shown == 1) {
        if (!g_sub.grid_in || last_w != g_opt.width || last_h != g_opt.height || last_fw != g_sub.fw || last_fh != g_sub.fh) {
            if (g_vol_palette) {
                g_vol_palette = 0;
                vol_palette_send();
            }
            g_sub.grid_in = 1;
            last_w = g_opt.width;
            last_h = g_opt.height;
            last_fw = g_sub.fw;
            last_fh = g_sub.fh;
            grid_draw();
            say("display: pixel test grid shown (%dx%d, buf %dx%d)", g_opt.width, g_opt.height, g_sub.fw, g_sub.fh);
        }
    } else if (g_sub.grid_in) {
        g_sub.grid_in = 0;
        memset(g_sub.frame, 0, (size_t)g_sub.fw * g_sub.fh);
        g_sub.box_in = g_sub.vol_in = g_sub.fps_in = g_sub.notice_in = 0;
        g_sub.dirty = 1;
        g_sub.upload = 1;
        say("display: pixel test grid hidden");
    }
}

static void panel_policy(void)
{
    if (!g_panel.ok)
        return;
    if (g_sub_failed) {   /* the picture first: nothing more in it for the rest of this program */
        say("panel: VideoRenderFrame failed with the subpicture in the picture, box, volume and notice off");
        g_sub.box_in = g_sub.vol_in = g_sub.fps_in = g_sub.notice_in = g_sub.cur_in = g_sub.grid_in = 0;
        g_sub.upload = 1;
        sub_commit();
        g_panel.ok = 0;
        return;
    }
    const long long now = now_ms();
    grid_policy();
    if (g_sub.grid_in) {
        if (now >= g_panel.text_at) {
            g_panel.text_at = now + 1000;
            settings_poll(now);
            grid_policy();
        }
        sub_commit();
        return;
    }
    const int want = access(PANEL_OFF_FILE, F_OK) != 0;
    if (g_panel.pages == 2) {   /* another page (page 2 file): drawn and uploaded at once */
        const int page = access(PANEL_PAGE2_FILE, F_OK) == 0 ? 2 : 1;
        if (page != g_panel.page) {
            g_panel.page = page;
            g_panel.text_at = 0;
            say("panel: page %d", page);
        }
    }
    if (now >= g_panel.text_at) {
        g_panel.text_at = now + 1000;
        settings_poll(now);
        panel_compose();
        g_sub.dirty = 1;
    }
    if (!want) {
        if (g_sub.box_in) {
            box_take();
            if (g_notice_started)   /* the stability notice stays over the box where they overlap */
                notice_on_top();
        }
    } else if (g_win.shown == 1 && g_panel.have && g_sub.dirty) {
        g_sub.dirty = 0;
        box_put();
        if (g_notice_started)
            notice_on_top();
    }
    vol_policy(now);
    vol_palette_sync();
    cursor_policy(now);
    sub_commit();
}

/* ---- the stability notice (user 2026-12-11) ----
 * While a newly installed version proves itself (the plugin's first 2 minutes with it, aa_entry_plugin.cpp
 * provenThread), the driver is asked not to cut the check short:
 *   Checking new version for stability (1:59)...
 *   Please do not turn off or reboot the system, lock the
 *   vehicle, or turn off the engine, if running!
 * in red, counting down; once it passed, for 10 s in green:
 *   Successfully validated. This message will not
 *   display again for this version.
 *   The message will auto dismiss in 0:10.
 * NOTICE_FILE (the plugin), the text and the picture: nbt_notice.h. Drawn into the subpicture as the volume popup is
 * (its dark panel VOL_DARK and outline VOL_LIGHT; the text in palette entry 0, red or green), in two looks:
 *   over the phone's picture (our window shows it): translucent (NOTICE_ALPHA), rounded corners;
 *   alone over iDrive (any screen, ours too, while the phone's picture is not shown): as the NBT project's main-menu
 *     badge (2026-12-07, car-tested after a phone connection) our window is placed at the box and its viewport set
 *     to the same rectangle of the stream's picture (setViewport), so it shows the box only, 1:1. Our window covers
 *     iDrive (it shows our picture, not iDrive's), so this look is opaque and square: dark whatever picture is
 *     under it (black at boot). The display thread presents the last picture again every NOTICE_REPEAT_MS, 30 a
 *     second (user 2026-12-11: at 4 a second iDrive drew over the box; the car
 *     fades a window out after about 5 s without a picture; the badge made iDrive lag at 20 a second) and at once
 *     when the box changed.
 * That needs the car stream, which used to come with the first phone picture: during the check native_service starts
 * nbt_decoder once iDrive is ready, and its boot picture (boot_picture) sets the stream up. Not while the camera comes
 * (reverse or the parking assistant, camera_coming): its stream needs ours silent, so the box goes at once. Only with
 * stream buffers the window's size (g_panel.ok, as the trip box). A box left over after iDrive went down without
 * ending it (15 s past the end of the check) is not shown. */
enum { NOTICE_REPEAT_MS = 33 };   /* 30 a second: at 250 ms iDrive drew over the box (user 2026-12-11) */
static int g_notice_window;   /* the display thread presents for the box alone; under g_box.lock */
static int g_notice_kick;     /* the box changed: present now; under g_box.lock */
static int g_boot_prime;      /* frames left to prime the KD stream before WAL touches window 1024; under g_box.lock */
static int g_boot_priming;    /* priming already requested for this stream */
static volatile int g_stream_primed;   /* WalServer has received at least one frame and created the type=2 window */
static long long g_notice_refresh_at;   /* next WAL place/viewport/order/visible refresh while alone over iDrive */

static int camera_coming(long long now);

/* the display thread: presenting for the box alone or not, and a present now */
static void notice_window(int on, int kick)
{
    pthread_mutex_lock(&g_box.lock);
    g_notice_window = on;
    if (kick)
        g_notice_kick = 1;
    pthread_cond_signal(&g_box.posted);
    pthread_mutex_unlock(&g_box.lock);
}

/* palette entry 0 for the state's text colour (1 red, 2 green); applies with the next upload. 1: it changed */
static int notice_palette(int colour)
{
    if (g_notice_colour == colour)
        return 0;
    g_notice_colour = colour;
    uint8_t palette[48];
    sub_palette_make(palette);
    const int nvl = nv_lock();
    const int r = ((nv_sub_palette_fn)nv_method(g_car.nv, NV_SUB_PALETTE))(g_car.nv, g_car.stream, palette);
    nv_unlock(nvl);
    say("notice: text %s (SubPicturePalette 0x%08x)", colour == 1 ? "red" : "green", r);
    return 1;
}

/* after the notice cleared its rectangle: the trip box and the volume popup (as it is now, fading or not) whole
 * again; the popup's transparent pixels (its rounded corners) leave the box's as they are */
static void notice_under_again(void)
{
    if (g_sub.box_in)
        sub_put(g_sub.x, g_sub.y, g_panel.w, g_panel.h, g_sub.last);
    if (!g_sub.vol_in)
        return;
    vol_blit(g_vol.drawn_x, g_vol.drawn_y, g_vol.drawn_w, g_vol.drawn_h, g_vol.last_alpha < 15 ? g_vol_faded : g_vol_px);
}

/* under g_ui: the box out of the window and the picture */
static void notice_out(int phone)
{
    if (g_boot_priming && !g_stream_primed) {
        g_boot_priming = 0;
        pthread_mutex_lock(&g_box.lock);
        g_boot_prime = 0;
        pthread_mutex_unlock(&g_box.lock);
    }
    if (g_notice.on) {
        notice_window(0, 0);   /* no more presents for it first */
        g_car.unview(g_car.wal, g_car.window);
        if (!phone)
            g_car.visible(g_car.wal, g_car.window, 0);
        g_notice.on = 0;
        g_notice_refresh_at = 0;
        say("notice: window hidden");
    }
    if (g_sub.notice_in) {
        sub_put(g_notice.x, g_notice.y, g_notice.w, g_notice.h, 0);
        g_sub.notice_in = 0;
        notice_under_again();   /* the trip box and the volume popup whole again where it cleared them */
        sub_commit();
        say("notice: out of the picture");
    }
}

/* under g_ui: the box into the picture and the window, or out of them, as things are now (the notice thread every
 * 20 ms, window_policy when the phone's picture comes or goes). Drawn again only when what it shows changed (each
 * second, the state, the look) or the volume popup, which overlaps it, came or went; the drawing is quick
 * (nbt_notice.h), as the main thread may be waiting for g_ui meanwhile. */
static void notice_apply(long long now)
{
    notice_read(now);
    const int phone = g_win.shown == 1;
    /* iDrive's camera display stays seconds longer than the parking assistant's "on": its stream counts too */
    const int camera = g_notice.state != NOTICE_NONE && !phone ? camera_coming(now) || g_bmw_video : 0;
    const char* why = g_notice.state == NOTICE_NONE ? 0
                      : !g_car.ready || !g_panel.ok || !g_sub.frame
                          ? "no car stream yet (the boot picture or the first phone picture) or no subpicture"
                      : phone   ? 0
                      : camera  ? "the camera is coming (reverse or the parking assistant)"
                      : !g_car.wal || !g_car.viewport
                          ? "no setViewport in the window library: over the phone's picture only"
                      : !g_box.have ? "no picture in the stream yet"
                                    : 0;
    if (why && why != g_notice.why)
        say("notice: not shown: %s", why);
    g_notice.why = why;
    if (g_notice.state == NOTICE_NONE || why) {
        notice_out(phone);
        return;
    }
    const int look = phone ? 0 : 1, secs = notice_secs(now);
    if (phone && g_notice.on) {   /* the phone's picture: window_policy places the whole window next */
        notice_window(0, 0);
        g_car.unview(g_car.wal, g_car.window);
        g_notice.on = 0;
        g_notice_refresh_at = 0;
        say("notice: over the phone's picture");
    }
    const int recolour = notice_palette(g_notice.state == NOTICE_CHECKING ? 1 : 2);
    int moved = 0;
    if (!g_sub.notice_in || g_notice.drawn_state != g_notice.state || g_notice.drawn_secs != secs ||
        g_notice.drawn_look != look || recolour) {
        const int ox = g_notice.x, oy = g_notice.y, ow = g_notice.w, oh = g_notice.h, was = g_sub.notice_in;
        g_notice.secs = secs;
        if (notice_draw(look, g_sub.fw, g_sub.fh) != 0)
            return;   /* no font: notice_font_load at the start */
        moved = ox != g_notice.x || oy != g_notice.y || ow != g_notice.w || oh != g_notice.h;
        if (was && (moved || g_notice.drawn_look != look)) {   /* the old box away first (look 1's corners are opaque) */
            sub_put(ox, oy, ow, oh, 0);
            notice_under_again();
        }
        /* laid over what is there: the trip box and the volume popup stay under it, visible through its transparent
         * corners */
        g_sub.notice_in = 1;
        notice_on_top();
        if (!was)
            say("notice: in the picture (%s), %dx%d at %d,%d", look ? "alone over iDrive" : "over the phone's picture",
                g_notice.w, g_notice.h, g_notice.x, g_notice.y);
        g_sub.notice_in = 1;
        g_notice.drawn_state = g_notice.state;
        g_notice.drawn_secs = secs;
        g_notice.drawn_look = look;
        g_notice.vol_in = g_sub.vol_in;
        sub_commit();
        if (g_notice.on)
            notice_window(1, 1);
    }
    if (!phone && !g_stream_primed) {
        /* Prime the KD stream with BUFFERS frames BEFORE calling WalHmiInterface on window 1024:
         * calling place/viewport/visible before the first VideoRenderFrame created a type=0 placeholder
         * that WalServer upgraded to type=2 with stale geometry (car 2026-12-11: invisible over iDrive). */
        if (!g_boot_priming) {
            g_boot_priming = 1;
            pthread_mutex_lock(&g_box.lock);
            g_boot_prime = BUFFERS;
            pthread_cond_signal(&g_box.posted);
            pthread_mutex_unlock(&g_box.lock);
        }
        return;
    }
    if (!phone && (!g_notice.on || moved || now >= g_notice_refresh_at)) {
        const int was_on = g_notice.on;
        const struct { uint32_t id; uint16_t z, pad; } order = {(uint32_t)g_car.window, 64, 0};
        if (!was_on)
            notice_window(1, 1);   /* start presenting right away so WalServer keeps receiving frames */
        g_car.place(g_car.wal, g_car.window, (unsigned long)g_notice.x, (unsigned long)g_notice.y,
                    (unsigned long)g_notice.w, (unsigned long)g_notice.h);
        g_car.viewport(g_car.wal, g_car.window, (unsigned long)g_notice.x, (unsigned long)g_notice.y,
                       (unsigned long)g_notice.w, (unsigned long)g_notice.h);
        g_car.order(g_car.wal, &order, 1);
        g_car.visible(g_car.wal, g_car.window, 1);
        if (!was_on || moved)
            say("notice: window %s at %d,%d, %dx%d (alone over iDrive)", was_on ? "moved" : "shown", g_notice.x,
                g_notice.y, g_notice.w, g_notice.h);
        g_notice.on = 1;
        /* refresh once 250 ms after first show, then every 2 s as window_policy_locked does */
        g_notice_refresh_at = now + (!was_on ? 250 : 2000);
        if (was_on && moved)
            notice_window(1, 1);
    }
}

static void* notice_thread(void* arg)
{
    (void)arg;
    while (!g_quit) {
        pthread_mutex_lock(&g_ui);
        notice_apply(now_ms());
        const int busy = g_notice.state != NOTICE_NONE || g_notice.on || g_sub.notice_in;
        pthread_mutex_unlock(&g_ui);
        if (!busy && access(NOTICE_FILE, F_OK) != 0) {   /* the check is over and the box gone: for good */
            pthread_mutex_lock(&g_ui);
            notice_free();
            if (g_notice_colour) {   /* palette entry 0 black again, as without the notice */
                g_notice_colour = 0;
                if (g_car.ready && g_panel.ok) {
                    uint8_t palette[48];
                    sub_palette_make(palette);
                    const int nvl = nv_lock();
                    const int r = ((nv_sub_palette_fn)nv_method(g_car.nv, NV_SUB_PALETTE))(g_car.nv, g_car.stream,
                                                                                           palette);
                    nv_unlock(nvl);
                    say("notice: palette entry 0 black again (SubPicturePalette 0x%08x)", r);
                }
            }
            g_notice_started = 0;   /* from now on nothing of the notice is looked at, the lock not taken */
            pthread_mutex_unlock(&g_ui);
            say("notice: the check is over, its thread ends");
            break;
        }
        usleep(busy ? 20000 : 250000);
    }
    return 0;
}

/* ---- display thread ---- */

/* the newest picture; with nothing new for repeat_ms while the window is shown, the last one again: the car fades the
 * window out when no picture comes for a short while (car 2026-11-19: YouTube Music, ~6 pictures/s, the picture and
 * iDrive's page alternating about twice a second; Waze at ~30/s was steady) */
static void display_pause(void)
{
    if (!g_display_started)
        return;
    pthread_mutex_lock(&g_box.lock);
    g_box.pause_req = 1;
    g_box.clear_have = 1;
    g_box.fresh = 0;
    pthread_cond_broadcast(&g_box.posted);
    while (!g_box.paused && !g_quit)
        pthread_cond_wait(&g_box.state, &g_box.lock);
    pthread_mutex_unlock(&g_box.lock);
}

static void display_resume(void)
{
    if (!g_display_started)
        return;
    pthread_mutex_lock(&g_box.lock);
    g_box.pause_req = 0;
    pthread_cond_broadcast(&g_box.posted);
    pthread_mutex_unlock(&g_box.lock);
}

/* barrier: wait once for display_thread to finish any in-flight car_present_surface() without clearing have/fresh */
static void display_sync(void)
{
    if (!g_display_started)
        return;
    pthread_mutex_lock(&g_box.lock);
    g_box.pause_req = 1;
    pthread_cond_broadcast(&g_box.posted);
    while (!g_box.paused && !g_quit)
        pthread_cond_wait(&g_box.state, &g_box.lock);
    g_box.pause_req = 0;
    pthread_cond_broadcast(&g_box.posted);
    pthread_mutex_unlock(&g_box.lock);
}

/* behind iDrive's window its popup moves at the pace of our hand-overs: the window server composes a frame at each (WalServer
 * 0x8055b34) and waits for the display, 60 a second. So an even beat just below that, the phone's pictures on it: pictures
 * plus repeats were 62 a second, the queue full, a hand-over blocked up to 77 ms and the popup jerked (car 2026-12-23) */
enum { BEHIND_BEAT_MS = 17 };

static void* display_thread(void* arg)
{
    (void)arg;
    int have = 0;
    long long due = 0;   /* the beat's next hand-over (now_ms) */
    long long notice_last = 0;   /* the last present for the notice alone (now_ms) */
    /* the notice alone over iDrive: presents and their time per 5 s, logged (no session: no stats line then) */
    long long notice_since = 0, notice_us = 0, notice_max_us = 0;
    unsigned notice_presents = 0, notice_failed = 0;
    for (;;) {
        pthread_mutex_lock(&g_box.lock);
        int repeat = 0;
        for (;;) {
            if (g_quit) {
                pthread_cond_broadcast(&g_box.state);
                pthread_mutex_unlock(&g_box.lock);
                return 0;
            }
            if (g_box.clear_have) {
                have = 0;
                if (g_notice_started)
                    g_box.have = 0;
                g_box.clear_have = 0;
            }
            if (g_box.pause_req) {
                g_box.paused = 1;
                pthread_cond_broadcast(&g_box.state);
                pthread_cond_wait(&g_box.posted, &g_box.lock);
                continue;
            }
            g_box.paused = 0;
            const int phone = g_win.shown == 1;
            const int beat = phone && g_win.behind && g_opt.repeat_ms > BEHIND_BEAT_MS;
            const long long left = due - now_ms();
            if (repeat || (g_box.fresh && (!beat || left <= 0)))
                break;
            if (g_notice_started && have && !phone && g_boot_prime > 0) {
                repeat = 1;
                break;
            }
            if ((!have && !g_box.fresh) || (phone ? g_opt.repeat_ms <= 0 : !g_notice_started || !g_notice_window)) {
                pthread_cond_wait(&g_box.posted, &g_box.lock);
                continue;
            }
            if (!phone && g_notice_kick) {   /* the notice changed: present now */
                repeat = 1;
                break;
            }
            /* on the clock g_box.posted waits on (main()): the car sets its calendar clock while it runs, and a
             * wait against that one ends far too early or, after a step back, that much too late: no repeats then,
             * and the car fades a window that gets no picture */
            const long wait_ms = !phone ? NOTICE_REPEAT_MS : !beat ? (g_cur_moving && g_opt.repeat_ms > CUR_STEP_MS ? CUR_STEP_MS : g_opt.repeat_ms) : left > 0 ? (long)left : 0;
            struct timespec until;
            clock_gettime(g_wait_clock, &until);
            until.tv_nsec += wait_ms % 1000 * 1000000;
            until.tv_sec += wait_ms / 1000 + until.tv_nsec / 1000000000;
            until.tv_nsec %= 1000000000;
            if (pthread_cond_timedwait(&g_box.posted, &g_box.lock, &until) == ETIMEDOUT && !g_box.fresh &&
                !g_box.pause_req)
                repeat = 1;
        }
        if (!repeat) {
            const int take = g_box.newest;
            g_box.newest = g_box.showing;
            g_box.showing = take;
            g_box.fresh = 0;
            have = 1;
            if (g_notice_started)
                g_box.have = 1;
            if (g_win.shown != 1)
                ++g_stat.hidden;
        }
        /* the stability notice only (g_notice_started): a present now, presents for it alone, priming its stream */
        int kick = 0, notice = 0, prime = 0;
        if (g_notice_started) {
            kick = g_notice_kick;
            notice = g_notice_window;
            prime = g_win.shown != 1 ? (g_boot_prime > 0 ? g_boot_prime-- : 0) : (g_boot_prime = 0, 0);
            g_notice_kick = 0;
        }
        const int show = g_box.showing;
        pthread_mutex_unlock(&g_box.lock);
        const long long at = now_ms();
        due = (at >= due && at - due < BEHIND_BEAT_MS ? due : at) + BEHIND_BEAT_MS;
        if (g_win.shown == 1) {
            car_present(&g_box.pic[show], repeat);
            if (g_notice_started)
                g_stream_primed = 1;
        } else if (!g_notice_started) {
            /* a picture while the window is hidden: nothing to present (without the notice, as always) */
        } else if (prime > 0 && have) {
            car_present(&g_box.pic[show], 1);
            if (prime == 1) {   /* last prime frame submitted: let WalServer create the type=2 window before WAL calls */
                usleep(150000);
                g_stream_primed = 1;
                say("notice: stream primed (%d frames)", BUFFERS);
            } else
                usleep(16000);
        } else if (notice && have) {   /* the notice's part of the last picture: every NOTICE_REPEAT_MS, or now */
            const long long now = now_ms();
            if (kick || now - notice_last >= NOTICE_REPEAT_MS - 5) {
                notice_last = now;
                if (!notice_since)
                    notice_since = now;
                const unsigned long errors = g_stat.present_errors;
                const long long t0 = now_us();
                car_present(&g_box.pic[show], 1);
                notice_failed += g_stat.present_errors > errors;
                const long long dt = now_us() - t0;
                notice_us += dt;
                notice_max_us = dt > notice_max_us ? dt : notice_max_us;
                ++notice_presents;
                if (now - notice_since >= 5000) {
                    say("notice: %u presents alone over iDrive in %.1f s (%.1f/s), %u failed, %.1f ms each (max %.1f)",
                        notice_presents, (now - notice_since) / 1000.0, notice_presents * 1000.0 / (now - notice_since),
                        notice_failed, notice_us / 1000.0 / notice_presents,
                        notice_max_us / 1000.0);
                    notice_since = notice_us = notice_max_us = 0;
                    notice_presents = notice_failed = 0;
                }
            }
        }
    }
}

static void post_picture(int w, int h)
{
    static int started;
    pthread_mutex_lock(&g_box.lock);
    const int done = g_box.writing;
    g_box.writing = g_box.newest;
    g_box.newest = done;
    if (g_box.fresh)
        ++g_stat.replaced;
    g_box.fresh = 1;
    if (w > 0 && h > 0) {
        g_fps_w = w;
        g_fps_h = h;
    }
    pthread_cond_signal(&g_box.posted);
    pthread_mutex_unlock(&g_box.lock);
    if (!started) {
        started = 1;
        if (pthread_create(&g_display, 0, display_thread, 0) != 0) {
            say("display thread could not start");
            g_quit = 1;
        } else
            g_display_started = 1;
    }
}

/* ---- window policy ---- */

static int session_running(long long now)
{
    if (now - g_win.state_read >= 500) {
        g_win.state_read = now;
        int running = 0;
        struct stat st;
        if (stat("/fs/ram3/nbt-mirror-active", &st) == 0 && time(0) - st.st_mtime <= 5) {
            running = 1;
        } else if (stat(STATE_FILE, &st) == 0 && time(0) - st.st_mtime <= 5) {
            char text[200] = "";
            const int fd = open(STATE_FILE, O_RDONLY);
            if (fd >= 0) {
                const ssize_t n = read(fd, text, sizeof(text) - 1);
                text[n > 0 ? n : 0] = 0;
                close(fd);
            }
            running = strstr(text, "state=running") != 0;
        }
        if (running) {
            g_win.stopped_since = 0;
            if (!g_win.running)
                say("session: running");
            g_win.running = 1;
        } else {
            if (!g_win.stopped_since)
                g_win.stopped_since = now;
            if (g_win.running && now - g_win.stopped_since >= 1500) {
                say("session: not running, window hidden");
                g_win.running = 0;
            }
        }
    }
    return g_win.running;
}

/* "Debug interaction" in iDrive's Advanced settings (user 2026-11-28): decoder.debuginteraction in the package keeps
 * the picture hidden (the session, sound and input go on), so what iDrive does on our pages can be seen. Looked at
 * once a second. */
static int debug_interaction(long long now)
{
    static long long at;
    static int on;
    if (now >= at) {
        at = now + 1000;
        const int v = access(RT_DIR "/decoder.debuginteraction", F_OK) == 0;
        if (v != on)
            say("debug interaction %s: picture %s", v ? "on" : "off", v ? "kept hidden" : "as usual");
        on = v;
    }
    return on;
}

/* 2: reverse just engaged (for 1 s), 1: parking assistant on, 0: neither.
 * Our picture has to stop at once: the window server needs about 0.25 s of silence from our stream before the
 * camera's stream starts, otherwise it asserts when the camera closes and the head unit resets (DECODER.md). */
static int camera_coming(long long now)
{
    static long long read_at, reverse_until;
    static int gear = -1, pdc = -1;
    if (now >= read_at) {
        read_at = now + 20;
        /* the plugin empties the file before writing: no number keeps the last value */
        const int g = car_value(GEAR_FILE), p = car_value(PDC_FILE);
        if (g >= 0) {
            if (g == GEAR_REVERSE && gear != GEAR_REVERSE && access(NO_REVERSE_VIEW, F_OK) != 0)
                reverse_until = now + 1000;
            gear = g;
        }
        if (p >= 0) {
            if (p == PDC_SIDE && pdc != PDC_SIDE && g_side != 2)   /* the car writes its own value into the file too */
                g_side = 1;
            pdc = p;
        }
    }
    return now < reverse_until ? 2 : pdc == PDC_ON || pdc == PDC_SIDE;
}

static void window_policy_locked(void);
static void window_policy(void)
{
    const int ui = ui_lock();
    window_policy_locked();
    ui_unlock(ui);
}

static void window_policy_locked(void)
{
    const long long now = now_ms();
    const int camera = camera_coming(now);   /* 2: reverse just engaged, 1: parking assistant on */
    /* a picture of this session first: the stream still holds the previous session's last one */
    const int page = access(HIDDEN_FILE, F_OK) != 0;
    const int behind = !camera && access(BEHIND_FILE, F_OK) == 0, was_behind = g_win.behind;
    int show = g_win.last_picture && (page || behind) && session_running(now) && !debug_interaction(now) && camera != 2;
    if (!page && !behind)
        g_win.away_at = now;
    /* a still screen: the phone's keep-alive (CP_ALIVE) counts as its picture once one has come */
    const long long seen = g_win.last_alive > g_win.last_picture ? g_win.last_alive : g_win.last_picture;
    /* back from the camera: BMW closes its stream a moment after our page is back, and a picture of ours before that
     * close stops the window server (buffer[curr].m_bufLock, the head unit resets; DECODER.md). 3 s at most, for a
     * video BMW leaves open */
    if (g_win.shown != 1 && g_bmw_video && now - g_win.away_at < 3000)
        show = 0;
    if (show && picture_stale(now, seen, g_win.away_at, g_opt.stale_ms)) {
        if (!g_win.stale_said)
            say("window: no picture for %ld ms, hidden", g_opt.stale_ms);
        g_win.stale_said = 1;
        show = 0;
    }
    if (show)
        g_win.hide_from = 0;
    else {
        if (!g_win.hide_from)
            g_win.hide_from = now + 400;
        if (g_win.shown == 1 && now < g_win.hide_from && !camera && !was_behind)   /* behind: iDrive's page is over it */
            show = 1;   /* not yet */
    }
    if (show)
        g_win.behind = behind;
    if (!g_car.ready || (show == g_win.shown && g_win.behind == was_behind && now < g_win.refresh_at)) {
        panel_policy();
        return;
    }
    if (show != g_win.shown || g_win.behind != was_behind)
        say("window: %s%s", !show ? "hidden" : g_win.behind ? "behind iDrive's" : "shown",
            show || !camera ? "" : camera == 2 ? " at once (reverse)" : " at once (parking assistant)");
    if (!g_notice_started)
        window_set(show);
    else {
        if (show && g_notice.on) {   /* the notice's window out first: its viewport reset before the whole window */
            g_win.shown = 1;
            notice_apply(now);
        } else if (!show) {   /* leaving the phone's picture: switch straight to the notice over iDrive */
            g_win.shown = 0;
            notice_apply(now);
        }
        if (show || !g_notice.on)   /* hidden: not while the window shows the notice alone (it hides itself) */
            window_set(show);
    }
    g_win.shown = show;
    if (show) {   /* the display thread sleeps while hidden, and a still screen sends no picture that wakes it */
        pthread_mutex_lock(&g_box.lock);
        pthread_cond_signal(&g_box.posted);
        pthread_mutex_unlock(&g_box.lock);
    }
    g_win.refresh_at = now + 2000;
    panel_policy();
}

/* ---- decoding ---- */

static void stats_maybe(void)
{
    const long long now = now_ms();
    if (!g_stat.since)
        g_stat.since = now;
    if (now - g_stat.since < 5000)
        return;
    pthread_mutex_lock(&g_box.lock);
    const double secs = (now - g_stat.since) / 1000.0;
    const unsigned long presents = g_stat.shown + g_stat.repeated + g_stat.present_errors;
    if (g_stat.received || g_stat.errors)
        say("stats %.1f s: received %lu (%.1f/s), decoded %lu (%.1f/s), shown %lu (%.1f/s) + %lu repeats, %lu replaced, "
            "%lu while hidden, %lu decode / %lu show errors; decode %.1f ms per call (max %.1f), show %.1f ms (max %.1f)",
            secs, g_stat.received, g_stat.received / secs, g_stat.decoded, g_stat.decoded / secs, g_stat.shown,
            g_stat.shown / secs, g_stat.repeated, g_stat.replaced, g_stat.hidden, g_stat.errors, g_stat.present_errors,
            g_stat.received ? g_stat.decode_us / 1000.0 / g_stat.received : 0.0, g_stat.decode_max / 1000.0,
            presents ? g_stat.upload_us / 1000.0 / presents : 0.0, g_stat.upload_max / 1000.0);
    if (g_hw.active)
        say("hw: %lu pictures decoded by the car, %lu errors so far", g_hw.pictures, g_hw.errors);
    const unsigned long total = g_stat.total;
    memset(&g_stat, 0, sizeof(g_stat));
    g_stat.total = total;
    g_stat.since = now;
    pthread_mutex_unlock(&g_box.lock);
}

/* ---- the car's hardware decoder (--hw) ---- */

/* decoding by the car does not work out after all: note it for native_service (no --hw for the next sessions) and
 * end, the session ends with us (switching to the CPU in the middle of a stream would need a new car stream) */
static void hw_give_up(const char* why)
{
    say("hw: %s, giving up: decoder.hwfail written, the next session decodes on the CPU", why);
    const int fd = open("decoder.hwfail", O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        if (write(fd, why, strlen(why)) < 0) {
        }
        close(fd);
    }
    car_close();
    _exit(3);
}

/* a reference picture's row in the reference table: its handle, once the car has a surface for it */
static int hw_row(VdpVideoSurface handle)
{
    return handle >= 1 && handle <= HW_HANDLES && g_hw.surf[handle] ? (int)handle : -1;
}

/* a picture the car did not decode; gives up when it never worked or keeps failing */
static VdpStatus hw_failed(VdpStatus status)
{
    ++g_hw.errors;
    ++g_hw.in_a_row;
    if (g_hw.in_a_row >= HW_GIVE_UP && !g_hw.pictures)
        hw_give_up("VideoDecode never worked");
    if (g_hw.in_a_row >= 10 * HW_GIVE_UP)
        hw_give_up("VideoDecode keeps failing");
    return status;
}

/* FFmpeg's VDPAU render call: one picture (its slices, each after 00 00 01) into the surface of handle target */
static VdpStatus hw_render(VdpDecoder decoder, VdpVideoSurface target, VdpPictureInfo const* info, uint32_t count,
                           VdpBitstreamBuffer const* buffers)
{
    (void)decoder;
    const VdpPictureInfoH264* pic = (const VdpPictureInfoH264*)info;
    static struct { const void* data; uint32_t size; } list[512];
    static int said_scaling;
    if (target < 1 || target > HW_HANDLES || count > 512)
        return VDP_STATUS_INVALID_HANDLE;
    if (!hw_flat_scaling(pic)) {
        if (!said_scaling)
            say("hw: the stream uses its own scaling matrices, which this hand-over does not carry");
        said_scaling = 1;
        hw_give_up("own scaling matrices");
    }
    if (hw_bsp_fill(g_hw.bsp, pic, hw_row) < 0) {
        if (g_hw.in_a_row < 3 || g_hw.in_a_row % 50 == 0)
            say("hw: a reference picture without a surface (picture %lu)", g_hw.pictures);
        return hw_failed(VDP_STATUS_INVALID_HANDLE);
    }
    for (uint32_t i = 0; i < count; ++i) {
        list[i].data = buffers[i].bitstream;
        list[i].size = buffers[i].bitstream_bytes;
    }
    for (int i = 0; i <= HW_HANDLES; ++i) {
        g_hw.table[2 * i] = g_hw.surf[i];
        g_hw.table[2 * i + 1] = 0;
    }
    void* surface = g_hw.surf[target] ? g_hw.surf[target] : (void*)-1;
    if (!g_hw.surf[target] && ++g_hw.taken > g_hw.surfaces)
        hw_give_up("no surface left after failed pictures");
    g_hw.pts += 1000000 / STREAM_FPS;
    const long long t0 = now_us();
    const int nvl = nv_lock();
    const int r = ((nv_decode_fn)nv_method(g_car.nv, NV_DECODE))(g_car.nv, g_car.stream, list, count, g_hw.pts, 0,
                                                                g_hw.bsp, g_hw.table, HW_HANDLES + 1, &surface);
    nv_unlock(nvl);
    const long long dt = now_us() - t0;
    if (r < 0 || !surface || surface == (void*)-1) {
        if (g_hw.in_a_row < 3 || g_hw.in_a_row % 50 == 0)
            say("hw: VideoDecode failed 0x%08x after %lld ms (picture %lu, handle %u, %u buffers, %d slices)", r,
                dt / 1000, g_hw.pictures, (unsigned)target, (unsigned)count, (int)pic->slice_count);
        return hw_failed(VDP_STATUS_ERROR);
    }
    if (!g_hw.pictures || g_hw.reconf_first) {
        say("hw: first picture%s decoded by the car in %lld ms (surface %p, %d slices, frame_num %u, %s)",
            g_hw.reconf_first ? " after reconfigure" : "", dt / 1000, surface, (int)pic->slice_count,
            (unsigned)pic->frame_num, pic->is_reference ? "reference" : "not a reference");
        g_hw.reconf_first = 0;
    }
    if (!g_hw.surf[target])
        say("hw: handle %u = surface %p", (unsigned)target, surface);
    g_hw.surf[target] = surface;
    g_hw.in_a_row = 0;
    ++g_hw.pictures;
    return VDP_STATUS_OK;
}

static void hw_release(void* opaque, uint8_t* data)
{
    (void)data;
    g_hw.in_use[(intptr_t)opaque] = 0;
}

/* how many surfaces the stream can need: its references, the picture being decoded, the one FFmpeg keeps against errors, three
 * between decoder and display, two for the screen reader. At least 12, a few to lose: VideoDecode takes one out of the library's
 * queue for each new handle, does not give it back when the decoding fails and waits for ever on an empty queue (OnVideoDecode
 * in libnmsdk; g_hw.taken). Always 20 until 2026-12-31, 28 MB of video memory at 1280x720: a car with no more than that left
 * refused the decoder, and with the CPU decoding the head unit restarted (discussion 537). 47 logs: 4 to 8 in use */
static int hw_surfaces(const AVCodecContext* avctx)
{
    const int n = avctx->refs + 7;
    return n < 12 ? 12 : n < HW_HANDLES ? n : HW_HANDLES;
}

static int hw_get_buffer(AVCodecContext* avctx, AVFrame* frame, int flags)
{
    if (frame->format != AV_PIX_FMT_VDPAU)
        return avcodec_default_get_buffer2(avctx, frame, flags);
    for (int h = 1; h <= g_hw.surfaces; ++h) {
        if (g_hw.in_use[h])
            continue;
        frame->buf[0] = av_buffer_create(&g_hw.token[h], 1, hw_release, (void*)(intptr_t)h, 0);
        if (!frame->buf[0])
            return AVERROR(ENOMEM);
        g_hw.in_use[h] = 1;
        frame->data[3] = (uint8_t*)(intptr_t)h;
        return 0;
    }
    say("hw: all %d surfaces in use", g_hw.surfaces);
    return AVERROR(ENOMEM);
}

/* Reconfigure the already-open hardware INvVideo stream in-place for a new coded resolution (e.g. CarPlay 1280x480
 * <-> Android Auto 1280x720) without touching the KD/WAL stream or its RGB output buffers.
 * Verified in libnmsdk.so (2014): CNvVideoKDWM::OnVideoConfigure calls CVideo::Destroy() when already configured,
 * cleanly freeing the old NVVADecoder, mixer, NV24 surfaces and subpicture surface while leaving the KD stream
 * (CVideo + 0x130), buffer map (+0x140), m_streamCreated (+0x158) and output buffers intact. OnVideoConfigure resets
 * the 8-bit KD frame sequence counter at CVideo + 0x15c (used by OnVideoRenderFrame's _NVVAOffsetAcquireRelease), so
 * we preserve it around VideoConfigure to avoid "buffer increment mismatch" in nvkdserver. */
enum { CVIDEO_SEQ_AT = 0x15c };

/* nothing of ours uses the car's surfaces any more; the display thread stands until display_resume() */
static void surfaces_drop(void)
{
    display_pause();
    sn_hw_drain();
    g_nv_lock_on = 0;
    for (int i = 0; i < 3; ++i) {
        if (g_box.pic[i].hw)
            av_frame_unref(g_box.pic[i].hw);
        g_box.pic[i].surface = 0;
    }
    memset(g_hw.surf, 0, sizeof(g_hw.surf));
    memset(g_hw.table, 0, sizeof(g_hw.table));
    g_hw.taken = 0;
    g_hw.in_a_row = 0;
}

static int car_reconfigure_hw(int w, int h, int pic_w, int pic_h)
{
    const int rows = shown_rows(pic_h);
    const struct rect source = {0, 0, (uint32_t)pic_w, (uint32_t)rows};
    const struct rect destination = {0, 0, (uint32_t)g_car.buf_w, (uint32_t)g_car.out_h};
    const struct conf_video conf = {(uint32_t)w, (uint32_t)h, 1.0f, (float)STREAM_FPS, 0, DECODER_H264, 0, 0, 0,
                                    50000000u, 0, (uint32_t)g_hw.surfaces, STREAM_ID};
    void* nv = g_car.nv;
    uint32_t* const seq_slot = (uint32_t*)((uint8_t*)g_car.stream + CVIDEO_SEQ_AT);

    const int ui = ui_lock();   /* the notice thread keeps off the subpicture and the window meanwhile */
    surfaces_drop();
    {
        int busy = 0;
        for (int i = 1; i <= HW_HANDLES; ++i)
            busy += g_hw.in_use[i] != 0;
        if (busy)
            say("hw: note: %d handle(s) still marked in_use before reconfigure", busy);
    }

    panel_reset_for_reconfigure();

    const uint32_t saved_seq = *seq_slot;
    say("hw: reconfiguring stream %dx%d -> %dx%d (picture %dx%d, %d rows shown, buffers %dx%d, seq %u)", g_car.w,
        g_car.h, w, h, pic_w, pic_h, rows, g_car.buf_w, g_car.out_h, (unsigned)saved_seq);

    int nvl = nv_lock();
    const int r = ((nv_configure_fn)nv_method(nv, NV_CONFIGURE))(nv, g_car.stream, &conf);
    *seq_slot = saved_seq;
    nv_unlock(nvl);
    if (r < 0) {
        say("hw: VideoConfigure reconfigure %dx%d -> %dx%d failed 0x%08x", g_car.w, g_car.h, w, h, r);
        g_car.ready = 0;
        g_hw.active = 0;
        display_resume();
        ui_unlock(ui);
        return -1;
    }
    sub_mixer(w, h, g_car.buf_w, g_car.out_h);
    nvl = nv_lock();
    const int rs = ((nv_rect_fn)nv_method(nv, NV_SOURCE))(nv, g_car.stream, &source);
    const int rd = ((nv_rect_fn)nv_method(nv, NV_DEST))(nv, g_car.stream, &destination);
    nv_unlock(nvl);
    g_car.w = w;
    g_car.h = h;
    panel_open();
    g_hw.reconf_first = 1;
    display_resume();
    ui_unlock(ui);
    say("hw: stream reconfigured to %dx%d (buffers %dx%d, src 0x%08x, dst 0x%08x, seq %u restored)", w, h, g_car.buf_w,
        g_car.out_h, rs, rd, (unsigned)*seq_slot);
    return 0;
}

/* FFmpeg asks for the output format once it knows the stream (SPS): the car decodes it if it takes the decoder */
static enum AVPixelFormat hw_get_format(AVCodecContext* avctx, const enum AVPixelFormat* formats)
{
    const enum AVPixelFormat* f = formats;
    while (*f != AV_PIX_FMT_NONE && *f != AV_PIX_FMT_VDPAU)
        ++f;
    if (*f == AV_PIX_FMT_VDPAU && !g_hw.failed && !g_opt.bench) {
        const int w = avctx->coded_width, h = avctx->coded_height, surfaces = hw_surfaces(avctx);
        if (g_car.ready && g_hw.active && (w != g_car.w || h != g_car.h || surfaces > g_hw.surfaces)) {
            g_hw.surfaces = surfaces;
            if (car_reconfigure_hw(w, h, avctx->width, avctx->height) != 0)
                return AV_PIX_FMT_NONE;
        }
        if (!g_car.ready) {
            g_hw.surfaces = surfaces;
            const int rows = shown_rows(avctx->height);
            const struct rect source = {0, 0, (uint32_t)avctx->width, (uint32_t)rows};
            /* only some rows shown (--rows): buffers of just those rows, so they are copied 1:1 and the window shows
             * them 1:1; with buffers of the whole coded height they are scaled up into them and down again by the
             * window (--hw-scale, and the fallback if the car refuses the smaller buffers) */
            const int direct = rows < h && !g_opt.hwscale;
            const struct rect destination = {0, 0, (uint32_t)w, (uint32_t)(direct ? rows : h)};
            const struct rect whole = {0, 0, (uint32_t)w, (uint32_t)h};
            say("hw: stream %dx%d (picture %dx%d, %d rows shown), profile %d level %d: asking the car to decode it", w, h,
                avctx->width, avctx->height, rows, avctx->profile, avctx->level);
            int r = car_stream_with(w, h, DECODER_H264, (uint32_t)surfaces, &source, &destination, direct ? rows : h);
            if (r != 0 && direct) {
                say("hw: the car refused %dx%d buffers, trying %dx%d (the rows scaled twice)", w, rows, w, h);
                r = car_stream_with(w, h, DECODER_H264, (uint32_t)surfaces, &source, &whole, h);
            }
            if (r != 0) {
                say("hw: the car did not take the decoder, decoding on the CPU");
                g_hw.failed = 1;
                g_car.ready = 0;
            } else
                g_hw.active = 1;
        }
        if (g_hw.active)
            return AV_PIX_FMT_VDPAU;
    }
    while (*formats != AV_PIX_FMT_NONE && (av_pix_fmt_desc_get(*formats)->flags & AV_PIX_FMT_FLAG_HWACCEL))
        ++formats;
    return *formats;
}

static int decoder_open(void)
{
    avcodec_register_all();
    AVCodec* codec = avcodec_find_decoder(AV_CODEC_ID_H264);
    g_dec = codec ? avcodec_alloc_context3(codec) : 0;
    g_frame = av_frame_alloc();
    if (!g_dec || !g_frame)
        return -1;
    g_dec->thread_count = 1;
    g_dec->flags |= AV_CODEC_FLAG_LOW_DELAY;   /* a picture out for every picture in */
    if (g_opt.hw) {
        g_hw.ctx = av_vdpau_alloc_context();
        if (!g_hw.ctx)
            return -1;
        g_hw.ctx->decoder = 1;   /* "created by the application": FFmpeg only calls render */
        g_hw.ctx->render = hw_render;
        g_dec->hwaccel_context = g_hw.ctx;
        g_dec->get_format = hw_get_format;
        g_dec->get_buffer2 = hw_get_buffer;
        g_dec->refcounted_frames = 1;   /* the frames we hold keep their surface (decode() unrefs g_frame) */
        for (int i = 0; i < 3; ++i)
            if (!g_box.pic[i].hw && !(g_box.pic[i].hw = av_frame_alloc()))
                return -1;
    }
    if (avcodec_open2(g_dec, codec, 0) < 0)
        return -1;
    const int cpu = av_get_cpu_flags();
    say("decoder: FFmpeg %s H.264, SIMD%s%s%s", av_version_info(), cpu & AV_CPU_FLAG_SSE2 ? " SSE2" : "",
        cpu & AV_CPU_FLAG_SSSE3 ? " SSSE3" : "", cpu & AV_CPU_FLAG_SSE4 ? " SSE4.1" : "");
    return 0;
}

static void decoder_reset(void)
{
    /* Reopen only FFmpeg's H.264 parser between sessions so switching between CarPlay (Apple VideoToolbox) and
     * Android Auto (MediaCodec) starts with clean SPS/PPS/DPB state while keeping the car's INvVideo stream and
     * hardware surfaces alive for the whole boot. */
    sn_hw_drain();
    g_nv_lock_on = 0;
    if (g_dec)
        avcodec_free_context(&g_dec);
    if (g_frame)
        av_frame_free(&g_frame);
    if (g_hw.ctx)
        av_freep(&g_hw.ctx);
    g_hw.in_a_row = 0;
    pthread_mutex_lock(&g_box.lock);
    g_fps_w = g_fps_h = 0;
    pthread_mutex_unlock(&g_box.lock);
}

static void key_wanted(void)
{
    close(open(DECODER_KEY, O_WRONLY | O_CREAT, 0644));
}

/* our stream closed while the program goes on; the next key frame sets up a new one, as the first (hw_get_format) */
static void stream_back(void)
{
    const long long t0 = now_ms();
    key_wanted();
    const int ui = ui_lock();
    surfaces_drop();
    panel_reset_for_reconfigure();
    window_set(0);
    g_win.shown = 0;
    g_win.last_picture = 0;
    car_release(2);
    g_hw.active = 0;
    g_hw.reconf_first = 1;
    display_resume();
    ui_unlock(ui);
    decoder_reset();
    say("side cameras: our stream handed back in %lld ms", now_ms() - t0);
}

/* The front side cameras. Their picture carries a number that changes about every 80 ms; BMW's window server looks at it
 * each time it draws and turns the picture grey once it stood still too often. It draws at the camera's 30 a second while
 * the camera's is the only video stream, and at 60 with ours open too, hidden or not: grey after half a second (DECODER.md).
 * So ours goes as they open, but only while BMW's stream is closed (closing ours beside it resets the head unit): it
 * comes 0.5 to 1.1 s after the opening, and one camera after another leaves a gap of 0.6 s. Kept with decoder.bgvideo:
 * the phone sends no new key frame then. Not open yet (the phone connects now, or its key frame is on the way): not opened.
 * 1: our page is back, BMW's stream still open. Nothing is read until it is closed, or the key frame would be lost */
static int side_camera(void)
{
    if (!g_side)
        return 0;
    const int page = access(HIDDEN_FILE, F_OK) != 0;
    if (g_side == 1) {
        if (page || !g_bmw_heard || access("decoder.bgvideo", F_OK) == 0)
            g_side = 0;
        else if (!g_car.ready)
            g_side = 2;
        else if (!g_bmw_video) {
            stream_back();
            g_side = 2;
        }
        return 0;
    }
    if (page && g_bmw_video && now_ms() - g_win.away_at < 3000)
        return 1;
    if (page)
        g_side = 0;
    return 0;
}

/* I420 -> NV12 into the picture being written */
static void to_nv12(const AVFrame* f, struct picture* p)
{
    const int h = shown_rows(f->height);
    for (int row = 0; row < h; ++row)
        memcpy(p->y + (size_t)row * g_car.w, f->data[0] + (size_t)row * f->linesize[0], (size_t)f->width);
    for (int row = 0; row < h / 2; ++row) {
        const uint8_t* u = f->data[1] + (size_t)row * f->linesize[1];
        const uint8_t* v = f->data[2] + (size_t)row * f->linesize[2];
        uint8_t* out = p->uv + (size_t)row * g_car.w;
        for (int x = 0; x < f->width / 2; ++x) {
            out[0] = u[x];
            out[1] = v[x];
            out += 2;
        }
    }
}

static void picture_out(const AVFrame* f);

static void decode(uint8_t* data, size_t size)
{
    if (g_side == 2) {   /* a picture now would open our stream beside the side cameras' */
        key_wanted();
        return;
    }
    if (!g_dec && decoder_open() < 0) {
        say("decoder: FFmpeg H.264 not available");
        g_quit = 1;
        return;
    }
    memset(data + size, 0, AV_INPUT_BUFFER_PADDING_SIZE);
    AVPacket pkt;
    av_init_packet(&pkt);
    pkt.data = data;
    pkt.size = (int)size;
    int got = 0;
    ++g_stat.received;
    const long long t0 = now_us();
    const int r = avcodec_decode_video2(g_dec, g_frame, &got, &pkt);
    const long long dt = now_us() - t0;
    g_stat.decode_us += dt;
    if (dt > g_stat.decode_max)
        g_stat.decode_max = dt;
    if (g_hw.active && hw_surfaces(g_dec) > g_hw.surfaces) {   /* more references at the same size: only a new parser asks */
        key_wanted();                                           /* for the format again (hw_get_format), at the next key frame */
        decoder_reset();
        return;
    }
    if (r < 0) {
        ++g_stat.errors;
        return;
    }
    if (!got)
        return;
    ++g_stat.decoded;
    ++g_stat.total;
    picture_out(g_frame);
    if (g_frame->format == AV_PIX_FMT_VDPAU) {
        if (sn_readback_active())
            sn_post_hw(g_frame);
        else if (g_frame->key_frame)
            sn_post(0, data, size);   /* --hw without readback (or fallback): the reader decodes key frames itself */
    }
    if (g_dec->refcounted_frames)
        av_frame_unref(g_frame);
}

/* a decoded picture to the display thread */
static void picture_out(const AVFrame* f)
{
    if (g_opt.bench)
        return;
    if (f->format == AV_PIX_FMT_VDPAU) {
        const int handle = (int)(intptr_t)f->data[3];
        if (handle < 1 || handle > HW_HANDLES || !g_hw.surf[handle]) {
            ++g_stat.errors;
            return;
        }
        const long long now = now_ms();
        if (g_win.last_picture && now - g_win.last_picture >= 1000)
            say("decoder: %lld ms without a picture%s", now - g_win.last_picture, g_win.stale_said ? ", shown again" : "");
        g_win.last_picture = now;
        g_win.stale_said = 0;
        struct picture* p = &g_box.pic[g_box.writing];
        av_frame_unref(p->hw);   /* its surface may be decoded into again */
        if (av_frame_ref(p->hw, f) < 0) {
            ++g_stat.errors;
            return;
        }
        p->surface = g_hw.surf[handle];
        p->number = g_stat.total;
        post_picture(f->width > 0 ? f->width : g_car.w, f->height > 0 ? f->height : g_car.h);
        return;
    }
    if (f->format != AV_PIX_FMT_YUV420P && f->format != AV_PIX_FMT_YUVJ420P) {
        ++g_stat.errors;
        return;
    }
    if (!g_car.ready) {
        say("decoder: first picture %dx%d%s", f->width, f->height, shown_rows(f->height) < f->height ? ", top rows only" : "");
        if (car_stream(f->width & ~1, shown_rows(f->height) & ~1) != 0) {
            g_quit = 1;
            return;
        }
        for (int i = 0; i < 3; ++i) {
            g_box.pic[i].y = (uint8_t*)realloc(g_box.pic[i].y, (size_t)g_car.w * g_car.h);
            g_box.pic[i].uv = (uint8_t*)realloc(g_box.pic[i].uv, (size_t)g_car.w * g_car.h / 2);
            if (!g_box.pic[i].y || !g_box.pic[i].uv) {
                say("out of memory");
                g_quit = 1;
                return;
            }
        }
    }
    if (f->width > g_car.w || shown_rows(f->height) > g_car.h) {
        ++g_stat.errors;   /* larger than the stream set up for the first picture */
        return;
    }
    const long long now = now_ms();
    if (g_win.last_picture && now - g_win.last_picture >= 1000)
        say("decoder: %lld ms without a picture%s", now - g_win.last_picture, g_win.stale_said ? ", shown again" : "");
    g_win.last_picture = now;
    g_win.stale_said = 0;
    struct picture* p = &g_box.pic[g_box.writing];
    to_nv12(f, p);
    p->number = g_stat.total;
    post_picture(f->width, f->height);
    sn_post(f, 0, 0);
}

/* ---- Annex B -> access units ---- */

enum { INPUT_SIZE = 1 << 20, AU_SIZE = 1 << 20 };
static uint8_t g_input[INPUT_SIZE];
static uint8_t g_au[AU_SIZE + AV_INPUT_BUFFER_PADDING_SIZE];
static size_t g_au_len;
static int g_au_slices;
static long g_au_mark;   /* 1 + where a marked access unit starts in g_au (SN_MARK); -1: given, its AUD to drop */

/* a key frame cp_screen read while the CarPlay page is hidden (SN_MARK up to its AUD) to the turn card reader alone;
 * g_au keeps what came before it, as if it had not come */
static void mark_out(void)
{
    sn_post(0, g_au + g_au_mark - 1, g_au_len - (size_t)(g_au_mark - 1));
    g_au_len = (size_t)(g_au_mark - 1);
}

/* a NAL unit with its start code; a new access unit starts with AUD, SPS, PPS, SEI or types 14-18 after a slice, or
 * with a slice whose first_mb_in_slice is 0 (its first bit is 1) */
static void nal_unit(const uint8_t* nal, size_t len)
{
    const size_t head = nal[2] == 1 ? 3 : 4;
    if (len <= head)
        return;
    const int type = nal[head] & 0x1f;
    if (type == 12) {   /* filler; with nothing after its header, the phone's keep-alive (CP_ALIVE) */
        if (len == head + 1 && nal[head] == (uint8_t)CP_ALIVE[4])
            g_win.last_alive = now_ms();
        return;
    }
    const int mark = len == head + 1 && nal[head] == (uint8_t)SN_MARK[4];
    if (g_au_mark > 0 && !mark && type != 9) {
        if (g_au_len + len <= AU_SIZE) {
            memcpy(g_au + g_au_len, nal, len);
            g_au_len += len;
        }
        return;
    }
    if (g_au_mark > 0)
        mark_out();
    const long marked = g_au_mark;
    g_au_mark = 0;
    if (marked && type == 9)
        return;
    const int slice = type == 1 || type == 5;
    if (g_au_slices && ((type >= 6 && type <= 9) || (type >= 14 && type <= 18) || mark ||
                        (slice && len > head + 1 && (nal[head + 1] & 0x80)))) {
        decode(g_au, g_au_len);
        g_au_len = 0;
        g_au_slices = 0;
    }
    if (mark) {
        g_au_mark = (long)g_au_len + 1;
        return;
    }
    if (g_au_len + len > AU_SIZE) {
        say("input: access unit larger than %d bytes, dropped", AU_SIZE);
        g_au_len = 0;
        g_au_slices = 0;
        return;
    }
    memcpy(g_au + g_au_len, nal, len);
    g_au_len += len;
    g_au_slices += slice;
}

/* one writer, until it closes the FIFO (0) or the program is told to stop (-1) */
static int read_session(int fd)
{
    size_t fill = 0, scan = 0;
    long start = -1;   /* the NAL unit being read */
    g_au_len = 0;
    g_au_slices = 0;
    g_au_mark = 0;
    unlink(DECODER_KEY);   /* a new session starts with a key frame */
    while (!g_quit) {
        if (!g_opt.bench) {
            window_policy();
            if (side_camera()) {
                usleep(20000);
                continue;
            }
            fd_set in;
            FD_ZERO(&in);
            FD_SET(fd, &in);
            /* 20 ms: reverse has to be seen quickly (camera_coming) */
            struct timeval wait = {0, 20000};
            if (select(fd + 1, &in, 0, 0, &wait) <= 0)
                continue;
        }
        stats_maybe();
        if (fill == INPUT_SIZE) {
            say("input: no start code in %d bytes, starting over", INPUT_SIZE);
            fill = scan = 0;
            start = -1;
        }
        const ssize_t n = read(fd, g_input + fill, INPUT_SIZE - fill);
        if (n == 0) {
            if (start >= 0)
                nal_unit(g_input + start, fill - (size_t)start);
            if (g_au_slices)
                decode(g_au, g_au_len);
            if (g_side != 1)
                return 0;
            /* no phone, and BMW's other camera still open: open() would sleep through the gap (side_camera) */
            fill = scan = g_au_len = 0;
            start = -1;
            g_au_slices = 0;
            g_au_mark = 0;
            usleep(20000);
            continue;
        }
        if (n < 0) {
            if (errno == EINTR)
                continue;
            say("input: %s", strerror(errno));
            return 0;
        }
        fill += (size_t)n;
        for (size_t i = scan; i + 3 <= fill; ++i) {
            if (g_input[i + 2] > 1) {
                i += 2;   /* no start code can end before i + 3 */
                continue;
            }
            if (g_input[i] || g_input[i + 1] || g_input[i + 2] != 1)
                continue;
            const size_t at = i && !g_input[i - 1] ? i - 1 : i;
            if (start >= 0 && at > (size_t)start)
                nal_unit(g_input + start, at - (size_t)start);
            start = (long)at;
            /* an access unit delimiter ends the picture before it: decode now, not when the next frame comes (the
             * writer puts one after each frame) */
            const size_t h = g_input[at + 2] == 1 ? at + 3 : at + 4;
            if (h < fill && (g_input[h] & 0x1f) == 9 && g_au_slices) {
                decode(g_au, g_au_len);
                g_au_len = 0;
                g_au_slices = 0;
            } else if (h < fill && (g_input[h] & 0x1f) == 9 && g_au_mark > 0) {
                mark_out();
                g_au_mark = -1;
            }
            i += 2;
        }
        if (start > 0) {
            memmove(g_input, g_input + start, fill - (size_t)start);
            fill -= (size_t)start;
            start = 0;
        }
        scan = fill > 3 ? fill - 3 : 1;
    }
    return -1;
}

/* ---- the boot picture (user 2026-12-11, the stability notice) ----
 * The notice over iDrive needs the car stream, which can be set up once per boot (a second nbt_decoder gets no
 * picture, native_service) and used to come with the phone's first picture. So while a new version is being checked
 * (NOTICE_FILE) one black 1280x480 picture (nbt_boot_picture.h) is decoded at the start, the way the phones' pictures
 * are (with --hw by the car): it sets the stream up as CarPlay's 1280x480 pictures do; Android Auto's 1280x720 ones
 * reconfigure it in place later (car_reconfigure_hw), as when the phone changes. Only once iDrive is ready
 * (native_service's "MARKER HMIReady" wait, car 2026-11-18: a stream set up before it waited 3 s per upload for good;
 * it then writes hmi.ready into the current folder and starts us), for the full 1280x480 window, and when no stream
 * existed in this boot yet (decoder.streamed). From the NBT project's main-menu badge (2026-12-07). */
static void boot_picture(void)
{
    if (access(NOTICE_FILE, F_OK) != 0)
        return;
    if (g_opt.width != 1280 || g_opt.height != 480) {
        say("boot picture: none (window %dx%d, the notice needs the whole 1280x480)", g_opt.width, g_opt.height);
        return;
    }
    if (access("decoder.streamed", F_OK) == 0) {
        say("boot picture: none (a stream already existed in this boot)");
        return;
    }
    if (access("hmi.ready", F_OK) != 0) {
        say("boot picture: none (iDrive not ready yet: no hmi.ready from native_service)");
        return;
    }
    const unsigned long before = g_stat.total;
    memcpy(g_au, g_boot_picture, sizeof(g_boot_picture));
    decode(g_au, sizeof(g_boot_picture));
    if (g_stat.total == before && g_dec) {   /* held back by the decoder: drained */
        AVPacket pkt;
        av_init_packet(&pkt);
        pkt.data = 0;
        pkt.size = 0;
        int got = 0;
        if (avcodec_decode_video2(g_dec, g_frame, &got, &pkt) >= 0 && got) {
            ++g_stat.decoded;
            ++g_stat.total;
            picture_out(g_frame);
            if (g_dec->refcounted_frames)
                av_frame_unref(g_frame);
        }
    }
    say("boot picture: %s, stream %s", g_stat.total > before ? "decoded" : "NOT decoded",
        g_car.ready ? "set up" : "none");
    g_win.last_picture = 0;   /* not a session's picture: the window stays hidden until a phone's */
    g_win.stale_said = 0;
    decoder_reset();          /* as between two sessions: the phone's stream starts with a clean parser */
}

static int run(void)
{
    /* the stability notice: only while a new version is being checked as this program starts (the plugin's first 2
     * minutes with it). A proven version: no lookups, no thread, no lock, no boot picture, nothing of the notice runs. */
    g_notice_check = !g_opt.bench && access(NOTICE_FILE, F_OK) == 0;
    if (g_notice_check) {   /* a file left over (the plugin went down in the 10 s of green): nothing to show */
        notice_read(now_ms());
        if (g_notice.state == NOTICE_NONE) {
            say("notice: %s is left over, no notice", NOTICE_FILE);
            g_notice_check = 0;
        }
    }
    if (g_notice_check) {   /* its font: in the slot's folder (boot.sh's NBT_AA_SLOT), read only now */
        const char* const slot = getenv("NBT_AA_SLOT");
        char font[200];
        snprintf(font, sizeof(font), "%s/%s/%s", RT_DIR, slot && *slot && !strchr(slot, '/') ? slot : ".",
                 NOTICE_FONT_FILE);
        if (notice_font_load(font) != 0)
            g_notice_check = 0;
    }
    if (!g_opt.bench && car_open() != 0)
        return 2;
    if (!g_opt.bench)
        sn_readback_session_reset();
    if (g_notice_check) {
        if (pthread_create(&g_notice_thread, 0, notice_thread, 0) == 0)
            g_notice_started = g_notice_ran = 1;
        else
            say("notice: thread did not start, no stability notice");
        boot_picture();
    }

    for (;;) {
        if (g_opt.ready) {
            const int r = open(g_opt.ready, O_WRONLY | O_CREAT | O_TRUNC, 0644);
            if (r >= 0)
                close(r);
        }
        say("input: waiting for a writer on %s", g_opt.input);
        int fd;
        do
            fd = open(g_opt.input, O_RDONLY);
        while (fd < 0 && errno == EINTR && !g_quit);
        if (fd < 0) {
            if (!g_quit)
                say("input: %s: %s", g_opt.input, strerror(errno));
            break;
        }
        /* the trip computer box at the start of a session (user 2026-11-23): shown only with "Show info overlay" in
         * iDrive's Settings (panel-at-start in the package, default off); ticking it also shows / hides it at once */
        if (!g_opt.bench) {
            sn_readback_session_reset();
            /* the paged box starts on its first page, on its second with decoder.panelpage2 (the cluster's overlay menu
             * keeps "Vehicle" so, nbt_knob 2026-12-03) */
            if (access(RT_DIR "/decoder.panelpage2", F_OK) == 0) {
                const int p2 = open(PANEL_PAGE2_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0644);
                if (p2 >= 0)
                    close(p2);
            } else
                unlink(PANEL_PAGE2_FILE);
            if (access(RT_DIR "/panel-at-start", F_OK) == 0)
                unlink(PANEL_OFF_FILE);
            else {
                const int off = open(PANEL_OFF_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0644);
                if (off >= 0)
                    close(off);
            }
        }
        const long long t0 = now_ms();
        const int end = read_session(fd);
        close(fd);
        if (g_opt.bench) {
            const double secs = (now_ms() - t0) / 1000.0;
            say("bench: %lu pictures in %.2f s, %.1f pictures/s, %lu errors", g_stat.total, secs,
                secs > 0 ? g_stat.total / secs : 0.0, g_stat.errors);
            return 0;
        }
        if (end < 0)
            break;
        say("input: writer closed, %lu pictures so far; window hidden until the next session", g_stat.total);
        const int ui = ui_lock();
        g_win.shown = 0;
        g_win.last_picture = 0;
        g_win.stale_said = 0;
        if (g_notice_started) {   /* the notice over iDrive at once, if it is up */
            notice_apply(now_ms());
            if (g_car.ready && !g_notice.on)
                window_set(0);
        } else if (g_car.ready)
            window_set(0);
        ui_unlock(ui);
        decoder_reset();
    }
    say("stopping: window hidden, stream closed");
    car_close();
    usleep(200000);
    return 0;
}

static int kd_main(int argc, const char* const* argv)
{
    (void)argc;
    (void)argv;
    _exit(run());
}

static int usage(void)
{
    fprintf(stderr, "usage: nbt_decoder --input FIFO [--ready FILE] [--size WxH] [--rows N] [--hw] [--hw-scale]\n"
                    "       nbt_decoder --bench FILE\n");
    return 2;
}

int main(int argc, char** argv)
{
    for (int i = 1; i < argc; ++i) {
        const char* a = argv[i];
        const char* value = i + 1 < argc ? argv[i + 1] : 0;
        if (!strcmp(a, "--input") && value)
            g_opt.input = argv[++i];
        else if (!strcmp(a, "--ready") && value)
            g_opt.ready = argv[++i];
        else if (!strcmp(a, "--bench") && value) {
            g_opt.input = argv[++i];
            g_opt.bench = 1;
        } else if (!strcmp(a, "--size") && value) {
            if (sscanf(argv[++i], "%dx%d", &g_opt.width, &g_opt.height) != 2 || g_opt.width <= 0 || g_opt.height <= 0)
                return usage();
        } else if (!strcmp(a, "--hw")) {
            g_opt.hw = 1;
        } else if (!strcmp(a, "--hw-scale")) {
            g_opt.hwscale = 1;
        } else if (!strcmp(a, "--rows") && value) {
            g_opt.rows = atoi(argv[++i]);
            if (g_opt.rows < 2)
                return usage();
        } else
            return usage();
    }
    if (!g_opt.input)
        return usage();
    {   /* as nbt_carplay's cond_init_mono() (cp_clock.h), which runs on the same head unit */
        pthread_condattr_t a;
        int made = 0;
        if (pthread_condattr_init(&a) == 0) {
            if (pthread_condattr_setclock(&a, CLOCK_MONOTONIC) == 0)
                made = pthread_cond_init(&g_box.posted, &a) == 0;
            pthread_condattr_destroy(&a);
        }
        if (!made) {   /* as it was before: the calendar clock, for the wait and for its end alike */
            g_wait_clock = CLOCK_REALTIME;
            say("nbt_decoder: no condition variable on CLOCK_MONOTONIC: the repeat timer counts on the calendar clock");
            if (pthread_cond_init(&g_box.posted, 0) != 0) {
                say("nbt_decoder: no condition variable");
                return 2;
            }
        }
    }
    g_opt.stale_ms = read_number("decoder.stale", 5000);
    g_opt.repeat_ms = read_number(RT_DIR "/decoder.repeat", 50);
    signal(SIGTERM, on_signal);
    signal(SIGINT, on_signal);
    signal(SIGPIPE, SIG_IGN);
    char timeout[16];
    snprintf(timeout, sizeof(timeout), "%ld", read_number(RT_DIR "/decoder.timeout", 3000));
    setenv("NV_NMSDK_TASK_TIMEOUT_MS", timeout, 0);
    say("nbt_decoder: %s %s, window %dx%d, stale %ld ms, repeat after %ld ms%s%s", g_opt.bench ? "bench" : "input",
        g_opt.input, g_opt.width, g_opt.height, g_opt.stale_ms, g_opt.repeat_ms,
        g_opt.rows ? ", top rows only" : "", g_opt.hw ? ", hardware decoding (test)" : "");
    if (g_opt.bench)
        _exit(run());
    /* the video calls need libKD's thread setup: run inside NvKdLaunch */
    void* kd = dlopen("libKD.so", RTLD_NOW | RTLD_GLOBAL);
    int (*launch)(int (*)(int, const char* const*), int, char**) =
        kd ? (int (*)(int (*)(int, const char* const*), int, char**))dlsym(kd, "NvKdLaunch") : 0;
    if (!launch) {
        say("libKD.so: NvKdLaunch not found");
        _exit(2);
    }
    launch(kd_main, argc, argv);
    _exit(0);
}
