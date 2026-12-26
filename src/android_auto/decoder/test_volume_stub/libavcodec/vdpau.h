#ifndef TEST_VOLUME_STUB_VDPAU_H
#define TEST_VOLUME_STUB_VDPAU_H
#include <vdpau/vdpau.h>

typedef struct AVVDPAUContext {
    VdpDecoder decoder;
    VdpDecoderRender* render;
} AVVDPAUContext;

static inline AVVDPAUContext* av_vdpau_alloc_context(void) { return 0; }
#endif
