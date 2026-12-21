#ifndef NBT_AA_VIDEO_CAPTURE_H
#define NBT_AA_VIDEO_CAPTURE_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
/* the protobuf reader of aa_video_capture.cpp, also for aa_bt.c (wireless Android Auto's RFCOMM messages) */
int pb_field(const unsigned char* p, size_t len, unsigned num, unsigned long long* v, const unsigned char** d,
             size_t* n);
/* One reader and one writer run concurrently. Transfer must bound its waits
 * and use separate buffers/URBs for each direction. Returns 1 on success. */
typedef int (*nbt_capture_transfer)(void*, int input, unsigned char*, unsigned*);
int nbt_video_capture_run(nbt_capture_transfer transfer, void* context, const char* prefix);
#ifdef __cplusplus
}
#endif
#endif
