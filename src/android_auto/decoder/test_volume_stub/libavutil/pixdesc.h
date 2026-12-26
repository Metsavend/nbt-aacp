#ifndef TEST_VOLUME_STUB_PIXDESC_H
#define TEST_VOLUME_STUB_PIXDESC_H
#include "libavcodec/avcodec.h"
enum { AV_PIX_FMT_FLAG_HWACCEL = 1 };
typedef struct AVPixFmtDescriptor { uint64_t flags; } AVPixFmtDescriptor;
static inline const AVPixFmtDescriptor* av_pix_fmt_desc_get(enum AVPixelFormat f)
{
    static const AVPixFmtDescriptor d = {0};
    (void)f;
    return &d;
}
#endif
