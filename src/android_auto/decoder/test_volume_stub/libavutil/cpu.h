#ifndef TEST_VOLUME_STUB_CPU_H
#define TEST_VOLUME_STUB_CPU_H
enum { AV_CPU_FLAG_SSE2 = 1, AV_CPU_FLAG_SSSE3 = 2, AV_CPU_FLAG_SSE4 = 4 };
static inline int av_get_cpu_flags(void) { return 0; }
#endif
