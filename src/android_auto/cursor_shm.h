/* The touchpad cursor's place, from nbt_knob (it moves it) to nbt_decoder (it draws it): one 32-bit word in shared
 * memory, stored and read at once, so no lock and no half-written place. 25 changes a second while a finger moves: a
 * file in /fs/ram3 would cost its driver as much each time.
 * SPDX-License-Identifier: GPL-3.0-only */
#ifndef NBT_CURSOR_SHM_H
#define NBT_CURSOR_SHM_H
#include <fcntl.h>
#include <stdint.h>
#include <sys/mman.h>
#include <unistd.h>

#define NBT_CURSOR_NAME "/nbt-aa-cursor"   /* /dev/shmem/nbt-aa-cursor */
enum { NBT_CURSOR_HIDDEN = 0, NBT_CURSOR_SHOWN = 1, NBT_CURSOR_PRESSED = 2 };

/* x 0..2047, y 0..1023 in the picture's pixels */
static inline uint32_t nbt_cursor_word(int look, int x, int y)
{
    return look ? (uint32_t)look << 21 | (uint32_t)(y & 1023) << 11 | (uint32_t)(x & 2047) : 0;
}
static inline int nbt_cursor_look(uint32_t w) { return (int)(w >> 21 & 3); }
static inline int nbt_cursor_x(uint32_t w) { return (int)(w & 2047); }
static inline int nbt_cursor_y(uint32_t w) { return (int)(w >> 11 & 1023); }

/* the word, or 0: write = nbt_knob (makes it), else nbt_decoder (0 until nbt_knob has made it) */
static inline volatile uint32_t* nbt_cursor_open(int write)
{
    void* p;
    int ok = 1;
    const int fd = shm_open(NBT_CURSOR_NAME, write ? O_RDWR | O_CREAT : O_RDONLY, 0644);
    if (fd < 0)
        return 0;
    if (write)
        ok = ftruncate(fd, sizeof(uint32_t)) == 0;
    else
        ok = lseek(fd, 0, SEEK_END) >= (off_t)sizeof(uint32_t);
    p = ok ? mmap(0, sizeof(uint32_t), write ? PROT_READ | PROT_WRITE : PROT_READ, MAP_SHARED, fd, 0) : MAP_FAILED;
    close(fd);
    return p == MAP_FAILED ? 0 : (volatile uint32_t*)p;
}
#endif
