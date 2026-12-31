/* Minimal FFmpeg stub for host tests of nbt_decoder.c's overlay logic (no libavcodec needed). */
#ifndef TEST_VOLUME_STUB_AVCODEC_H
#define TEST_VOLUME_STUB_AVCODEC_H
#include <stddef.h>
#include <stdint.h>

enum AVCodecID { AV_CODEC_ID_H264 = 1 };
enum AVPixelFormat { AV_PIX_FMT_NONE = -1, AV_PIX_FMT_YUV420P = 0, AV_PIX_FMT_YUVJ420P = 1, AV_PIX_FMT_VDPAU = 2 };
enum { AV_CODEC_FLAG_LOW_DELAY = 1 << 19, AV_INPUT_BUFFER_PADDING_SIZE = 32 };
#define AVERROR(e) (-(e))

typedef struct AVBufferRef { int unused; } AVBufferRef;
typedef struct AVCodec { int unused; } AVCodec;
typedef struct AVFrame {
    uint8_t* data[8];
    int linesize[8];
    int width, height, format, key_frame;
    AVBufferRef* buf[8];
} AVFrame;
typedef struct AVPacket { uint8_t* data; int size; } AVPacket;
typedef struct AVCodecContext {
    int width, height, coded_width, coded_height, profile, level, refs, thread_count, flags, refcounted_frames;
    void* hwaccel_context;
    enum AVPixelFormat (*get_format)(struct AVCodecContext*, const enum AVPixelFormat*);
    int (*get_buffer2)(struct AVCodecContext*, AVFrame*, int);
} AVCodecContext;

static inline void avcodec_register_all(void) {}
static inline AVCodec* avcodec_find_decoder(enum AVCodecID id) { (void)id; return 0; }
static inline AVCodecContext* avcodec_alloc_context3(const AVCodec* c) { (void)c; return 0; }
static inline int avcodec_open2(AVCodecContext* ctx, const AVCodec* c, void* opts) { (void)ctx; (void)c; (void)opts; return -1; }
static inline void avcodec_free_context(AVCodecContext** ctx) { (void)ctx; }
static inline void avcodec_flush_buffers(AVCodecContext* ctx) { (void)ctx; }
static inline int avcodec_decode_video2(AVCodecContext* ctx, AVFrame* f, int* got, const AVPacket* p) { (void)ctx; (void)f; (void)got; (void)p; return -1; }
static inline int avcodec_default_get_buffer2(AVCodecContext* ctx, AVFrame* f, int flags) { (void)ctx; (void)f; (void)flags; return -1; }
static inline void av_init_packet(AVPacket* p) { p->data = 0; p->size = 0; }
static inline AVFrame* av_frame_alloc(void) { return 0; }
static inline void av_frame_free(AVFrame** f) { (void)f; }
static inline int av_frame_ref(AVFrame* dst, const AVFrame* src) { (void)dst; (void)src; return -1; }
static inline void av_frame_move_ref(AVFrame* dst, AVFrame* src) { (void)dst; (void)src; }
static inline void av_frame_unref(AVFrame* f) { (void)f; }
static inline AVBufferRef* av_buffer_create(uint8_t* d, int s, void (*cb)(void*, uint8_t*), void* o, int fl) { (void)d; (void)s; (void)cb; (void)o; (void)fl; return 0; }
static inline void av_freep(void* p) { (void)p; }
static inline const char* av_version_info(void) { return "stub"; }
#endif
