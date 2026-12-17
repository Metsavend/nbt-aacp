/* nbt_wifi: what Linux's rtw88 driver (downloaded unchanged, scripts/wifi_deps.py) needs from the kernel and mac80211,
 * outside them: one process, one stick, one access point. The <linux/...>, <net/...> and <asm/...> headers rtw88
 * includes are all this file (the build writes them).
 * SPDX-License-Identifier: GPL-2.0 OR BSD-3-Clause (as rtw88)
 * Copyright (C) 2026 ghreyy59
 *
 * Locks are empty: rtw88_glue.c runs all of rtw88 under one lock of its own, and its works too (in order, when due).
 * mac80211's types are here only as far as rtw88's headers keep them by value.
 */
#ifndef NBT_RTW88_KCOMPAT_H
#define NBT_RTW88_KCOMPAT_H

#include <errno.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- types ---- */
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t s8;
typedef int16_t s16;
typedef int32_t s32;
typedef int64_t s64;
typedef u16 __le16;
typedef u32 __le32;
typedef u64 __le64;
typedef u16 __be16;
typedef u32 __be32;
typedef _Bool bool;   /* as the kernel's: any value not 0 is 1 */
#define true 1
#define false 0
typedef unsigned gfp_t;
typedef long long ktime_t;
typedef struct { int counter; } atomic_t;
typedef struct { int x; } spinlock_t;
typedef struct { int x; } wait_queue_head_t;
struct list_head { struct list_head *next, *prev; };
struct mutex { int x; };
struct work_struct;
typedef void (*work_func_t)(struct work_struct* w);
struct work_struct { work_func_t func; struct work_struct* next; long long due; bool pending; };   /* rtw88_glue.c runs them */
struct delayed_work { struct work_struct work; };
struct completion { int done; };
struct timer_list { int x; };
struct firmware { size_t size; const u8* data; };
struct device { int x; };
struct module;
struct workqueue_struct { int x; };
extern struct workqueue_struct rtw88_wq;

/* ---- compiler ---- */
#define __packed __attribute__((packed))
#define __aligned(x) __attribute__((aligned(x)))
#define __maybe_unused __attribute__((unused))
#define __always_unused __attribute__((unused))
#define __must_check
#define __iomem
#define __rcu
#define __init
#define __exit
#define __counted_by(x)
#define __nonstring
#define fallthrough do {} while (0)
#define likely(x) (x)
#define unlikely(x) (x)
#define READ_ONCE(x) (x)
#define WRITE_ONCE(x, v) ((x) = (v))
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#define BUILD_BUG_ON(c) ((void)sizeof(char[1 - 2 * !!(c)]))
#define static_assert(...)
#define EXPORT_SYMBOL(x)
#define EXPORT_SYMBOL_GPL(x)
#define MODULE_AUTHOR(x)
#define MODULE_DESCRIPTION(x)
#define MODULE_LICENSE(x)
#define MODULE_FIRMWARE(x)
#define module_param_named(name, var, type, perm) __typeof__(var)* rtw88_param_##name = &(var)   /* as modprobe's */
#define MODULE_PARM_DESC(...)
#define container_of(p, t, m) ((t*)((char*)(p) - offsetof(t, m)))
#define offsetofend(t, m) (offsetof(t, m) + sizeof(((t*)0)->m))
#undef min   /* QNX's stdlib.h has them too */
#undef max
#define min(a, b) ((a) < (b) ? (a) : (b))
#define max(a, b) ((a) > (b) ? (a) : (b))
#define min_t(t, a, b) ((t)(a) < (t)(b) ? (t)(a) : (t)(b))
#define max_t(t, a, b) ((t)(a) > (t)(b) ? (t)(a) : (t)(b))
#define clamp(v, lo, hi) min(max(v, lo), hi)
#define clamp_t(t, v, lo, hi) min_t(t, max_t(t, v, lo), hi)
#define abs(x) ((x) < 0 ? -(x) : (x))
#define DIV_ROUND_UP(n, d) (((n) + (d) - 1) / (d))
#define roundup(x, y) ((((x) + ((y) - 1)) / (y)) * (y))
#define IS_ALIGNED(x, a) (((x) & ((a) - 1)) == 0)
#define swap(a, b) do { __typeof__(a) _t = (a); (a) = (b); (b) = _t; } while (0)
#define lockdep_assert_held(l) ((void)0)
#define might_sleep() ((void)0)

/* ---- bits ---- */
#define BITS_PER_LONG (8 * (int)sizeof(long))
#define BIT(n) (1UL << (n))
#define BIT_ULL(n) (1ULL << (n))
#define GENMASK(h, l) (((~0UL) << (l)) & (~0UL >> (BITS_PER_LONG - 1 - (h))))
#define GENMASK_ULL(h, l) (((~0ULL) << (l)) & (~0ULL >> (63 - (h))))
#define BITS_TO_LONGS(n) DIV_ROUND_UP(n, BITS_PER_LONG)
#define DECLARE_BITMAP(name, bits) unsigned long name[BITS_TO_LONGS(bits)]
#define __bf_shf(x) (__builtin_ffsll(x) - 1)
#define FIELD_PREP(m, v) (((__typeof__(m))(v) << __bf_shf(m)) & (m))
#define FIELD_GET(m, v) ((__typeof__(m))(((v) & (m)) >> __bf_shf(m)))
#define FIELD_FIT(m, v) (!((((__typeof__(m))(v)) << __bf_shf(m)) & ~(m)))
#define u8_encode_bits(v, m) ((u8)FIELD_PREP(m, v))
#define u16_encode_bits(v, m) ((u16)FIELD_PREP(m, v))
#define u32_encode_bits(v, m) ((u32)FIELD_PREP(m, v))
#define le16_encode_bits(v, m) ((__le16)FIELD_PREP(m, v))
#define le32_encode_bits(v, m) ((__le32)FIELD_PREP(m, v))
#define u8_get_bits(v, m) ((u8)FIELD_GET(m, v))
#define u16_get_bits(v, m) ((u16)FIELD_GET(m, v))
#define u32_get_bits(v, m) ((u32)FIELD_GET(m, v))
#define le16_get_bits(v, m) ((u16)FIELD_GET(m, v))
#define le32_get_bits(v, m) ((u32)FIELD_GET(m, v))
#define u32p_replace_bits(p, v, m) (*(p) = (*(p) & ~(u32)(m)) | (u32)FIELD_PREP(m, v))
#define le32p_replace_bits(p, v, m) u32p_replace_bits(p, v, m)
#define u8p_replace_bits(p, v, m) (*(p) = (u8)((*(p) & ~(m)) | FIELD_PREP(m, v)))
static __inline int fls(unsigned x) { return x ? 32 - __builtin_clz(x) : 0; }
static __inline int __ffs(unsigned long x) { return __builtin_ctzl(x); }
static __inline int ilog2(unsigned long x) { return (int)(8 * sizeof(long)) - 1 - __builtin_clzl(x); }
static __inline int hweight32(u32 x) { return __builtin_popcount(x); }
static __inline int hweight8(u8 x) { return __builtin_popcount(x); }
static __inline void set_bit(int n, unsigned long* a) { a[n / BITS_PER_LONG] |= 1UL << (n % BITS_PER_LONG); }
static __inline void clear_bit(int n, unsigned long* a) { a[n / BITS_PER_LONG] &= ~(1UL << (n % BITS_PER_LONG)); }
static __inline int test_bit(int n, const unsigned long* a) { return (a[n / BITS_PER_LONG] >> (n % BITS_PER_LONG)) & 1; }
static __inline int test_and_clear_bit(int n, unsigned long* a) { int o = test_bit(n, a); clear_bit(n, a); return o; }
static __inline int test_and_set_bit(int n, unsigned long* a) { int o = test_bit(n, a); set_bit(n, a); return o; }
#define bitmap_zero(a, n) memset(a, 0, BITS_TO_LONGS(n) * sizeof(long))
unsigned long rtw88_find_bit(const unsigned long* a, unsigned long n, unsigned long from, int set);
#define find_first_bit(a, n) rtw88_find_bit(a, n, 0, 1)
#define find_first_zero_bit(a, n) rtw88_find_bit(a, n, 0, 0)
#define find_next_bit(a, n, from) rtw88_find_bit(a, n, from, 1)
#define find_next_zero_bit(a, n, from) rtw88_find_bit(a, n, from, 0)

/* ---- byte order (x86: little endian) ---- */
#ifndef __LITTLE_ENDIAN
#define __LITTLE_ENDIAN 1234
#endif
#ifndef __LITTLE_ENDIAN_BITFIELD
#define __LITTLE_ENDIAN_BITFIELD
#endif
#define cpu_to_le16(x) ((__le16)(x))
#define cpu_to_le32(x) ((__le32)(x))
#define cpu_to_le64(x) ((__le64)(x))
#define le16_to_cpu(x) ((u16)(x))
#define le32_to_cpu(x) ((u32)(x))
#define le64_to_cpu(x) ((u64)(x))
#define le16_to_cpus(p) ((void)0)
#define le32_to_cpus(p) ((void)0)
#define cpu_to_be16(x) ((u16)((u16)(x) << 8 | (u16)(x) >> 8))
#define be16_to_cpu(x) cpu_to_be16(x)
#define le32_add_cpu(p, v) (*(p) += (v))
static __inline u16 get_unaligned_le16(const void* p) { const u8* b = (const u8*)p; return (u16)(b[0] | b[1] << 8); }
static __inline u32 get_unaligned_le32(const void* p)
{
    const u8* b = (const u8*)p;
    return (u32)b[0] | (u32)b[1] << 8 | (u32)b[2] << 16 | (u32)b[3] << 24;
}

/* ---- time ---- */
void rtw88_udelay(unsigned us);
void rtw88_msleep(unsigned ms);
#define udelay(us) rtw88_udelay(us)
#define ndelay(ns) rtw88_udelay(1)
#define mdelay(ms) rtw88_msleep(ms)
#define msleep(ms) rtw88_msleep(ms)
#define usleep_range(a, b) rtw88_udelay(a)
#define fsleep(us) rtw88_udelay(us)
#define HZ 1000
#define jiffies ((unsigned long)rtw88_ms())
#define msecs_to_jiffies(m) ((unsigned long)(m))
#define usecs_to_jiffies(u) ((unsigned long)((u) + 999) / 1000)
#define time_before(a, b) ((long)((a) - (b)) < 0)
#define time_after(a, b) time_before(b, a)
long long rtw88_ms(void);
/* linux/iopoll.h's read_poll_timeout (poll_timeout_us) */
#define read_poll_timeout(op, val, cond, sleep_us, timeout_us, sleep_before, ...)                                     \
    ({                                                                                                              \
        long long _end = rtw88_ms() + ((timeout_us) + 999) / 1000;                                                  \
        int _r = 0;                                                                                                 \
        if (sleep_before && (sleep_us))                                                                             \
            rtw88_udelay(sleep_us);                                                                                 \
        for (;;) {                                                                                                  \
            (val) = op(__VA_ARGS__);                                                                                \
            if (cond)                                                                                               \
                break;                                                                                              \
            if ((timeout_us) && rtw88_ms() > _end) {                                                                \
                (val) = op(__VA_ARGS__);                                                                            \
                _r = (cond) ? 0 : -ETIMEDOUT;                                                                       \
                break;                                                                                              \
            }                                                                                                       \
            if (sleep_us)                                                                                           \
                rtw88_udelay(sleep_us);                                                                             \
        }                                                                                                           \
        _r;                                                                                                         \
    })
/* linux/iopoll.h's poll_timeout_us_atomic: its budget counts the delays only (and 1 ns a round), not the time op
 * takes (a USB register read here) */
#define read_poll_timeout_atomic(op, val, cond, delay_us, timeout_us, delay_before, ...)                            \
    ({                                                                                                              \
        long long _left = (long long)(timeout_us) * 1000;                                                           \
        int _r;                                                                                                     \
        if ((delay_before) && (delay_us)) {                                                                         \
            rtw88_udelay(delay_us);                                                                                 \
            _left -= (delay_us) * 1000LL;                                                                           \
        }                                                                                                           \
        for (;;) {                                                                                                  \
            const int _expired = (timeout_us) && _left < 0;                                                         \
            (val) = op(__VA_ARGS__);                                                                                \
            if (cond) {                                                                                             \
                _r = 0;                                                                                             \
                break;                                                                                              \
            }                                                                                                       \
            if (_expired) {                                                                                         \
                _r = -ETIMEDOUT;                                                                                    \
                break;                                                                                              \
            }                                                                                                       \
            if (delay_us)                                                                                           \
                rtw88_udelay(delay_us);                                                                             \
            _left -= (delay_us) * 1000LL + 1;                                                                       \
        }                                                                                                           \
        _r;                                                                                                         \
    })

/* ---- logs ---- */
void rtw88_log(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
#define dev_err(d, ...) rtw88_log(__VA_ARGS__)
#define dev_warn(d, ...) rtw88_log(__VA_ARGS__)
#define dev_info(d, ...) rtw88_log(__VA_ARGS__)
#define dev_dbg(d, ...) ((void)0)
#define pr_err(...) rtw88_log(__VA_ARGS__)
#define pr_warn(...) rtw88_log(__VA_ARGS__)
#define pr_info(...) rtw88_log(__VA_ARGS__)
#define WARN_ON(c) ({ int _w = !!(c); _w; })
#define WARN_ON_ONCE(c) WARN_ON(c)
#define WARN(c, ...) WARN_ON(c)
#define WARN_ONCE(c, ...) WARN_ON(c)

/* ---- memory, locks, work: one thread ---- */
#define GFP_KERNEL 0
#define GFP_ATOMIC 0
#define kmalloc(n, f) malloc(n)
#define kzalloc(n, f) calloc(1, n)
#define kcalloc(n, s, f) calloc(n, s)
#define kmemdup(p, n, f) memcpy(malloc(n), p, n)
#define kfree(p) free((void*)(p))
#define vmalloc(n) malloc(n)
#define vzalloc(n) calloc(1, n)
#define vfree(p) free(p)
#define mutex_lock(m) ((void)0)
#define mutex_unlock(m) ((void)0)
#define mutex_init(m) ((void)0)
#define spin_lock_init(l) ((void)0)
#define spin_lock(l) ((void)0)
#define spin_unlock(l) ((void)0)
#define spin_lock_bh(l) ((void)0)
#define spin_unlock_bh(l) ((void)0)
#define spin_lock_irqsave(l, f) ((void)(f))
#define spin_unlock_irqrestore(l, f) ((void)(f))
#define rcu_read_lock() ((void)0)
#define rcu_read_unlock() ((void)0)
#define INIT_LIST_HEAD(h) ((h)->next = (h)->prev = (h))
#define init_completion(c) ((c)->done = 0)
#define reinit_completion(c) ((c)->done = 0)
#define complete(c) ((c)->done = 1)
#define complete_all(c) ((c)->done = 1)
#define wait_for_completion(c) ((void)(c)->done)   /* the firmware is there before rtw88 waits (request_firmware_nowait) */
#define mutex_destroy(m) ((void)0)
#define init_waitqueue_head(q) ((void)0)
#define atomic_inc_return(a) (++(a)->counter)
#define devm_kmemdup(d, p, n, f) kmemdup(p, n, f)
#define devm_kmemdup_array(d, p, n, s, f) kmemdup(p, (n) * (s), f)
#define dev_coredumpv(d, p, n, f) vfree(p)
#define u64_encode_bits(v, m) ((u64)FIELD_PREP(m, (u64)(v)))
#define round_jiffies_relative(j) (j)
/* the purge timer of tx reports: no frame asks for a report (IEEE80211_TX_CTL_REQ_TX_STATUS) */
#define timer_setup(t, f, flags) ((void)0)
#define mod_timer(t, e) 0
#define timer_delete_sync(t) 0
/* linux/workqueue.h: one queue, works run in order by rtw88_run_works() */
#define alloc_workqueue(...) (&rtw88_wq)
#define create_singlethread_workqueue(n) (&rtw88_wq)
#define destroy_workqueue(q) ((void)0)
#define INIT_WORK(w, f) ((w)->func = (f), (w)->pending = 0)
#define INIT_DELAYED_WORK(d, f) INIT_WORK(&(d)->work, f)
void rtw88_queue_work(struct work_struct* w, unsigned long delay_ms);
bool rtw88_cancel_work(struct work_struct* w);
#define queue_work(q, w) (rtw88_queue_work(w, 0), true)
#define cancel_work_sync(w) rtw88_cancel_work(w)
#define cancel_delayed_work_sync(d) rtw88_cancel_work(&(d)->work)
#define to_delayed_work(w) container_of(w, struct delayed_work, work)
/* linux/firmware.h: the file nbt_wifi loaded */
int request_firmware_nowait(struct module* m, bool uevent, const char* name, struct device* dev, gfp_t gfp, void* ctx,
                            void (*cont)(const struct firmware* fw, void* ctx));
#define release_firmware(fw) ((void)0)
#define THIS_MODULE NULL
#define atomic_read(a) ((a)->counter)
#define atomic_set(a, v) ((a)->counter = (v))
#define atomic_inc(a) (++(a)->counter)

/* ---- linux/usb.h: the one stick, over nbt_wifi's wifi_usb.h (rtw88_glue.c). Endpoints as rtw88's usb.c reads them:
 * bulk out 1..n in descriptor order (wusb_out's index + 1), bulk in 1 ---- */
enum usb_device_speed { USB_SPEED_UNKNOWN, USB_SPEED_LOW, USB_SPEED_FULL, USB_SPEED_HIGH, USB_SPEED_WIRELESS,
                        USB_SPEED_SUPER, USB_SPEED_SUPER_PLUS };
enum usb_device_state { USB_STATE_NOTATTACHED };
struct usb_device { enum usb_device_speed speed; enum usb_device_state state; };
struct usb_endpoint_descriptor { u8 bEndpointAddress, bmAttributes; };
struct usb_host_endpoint { struct usb_endpoint_descriptor desc; };
struct usb_interface_descriptor { u8 bNumEndpoints; };
struct usb_host_interface { struct usb_interface_descriptor desc; struct usb_host_endpoint* endpoint; };
struct usb_interface { struct usb_host_interface* altsetting; struct device dev; struct usb_device* udev; void* data; };
struct usb_device_id { unsigned long driver_info; };
struct urb;
typedef void (*usb_complete_t)(struct urb* urb);
struct urb { struct usb_device* dev; unsigned pipe; void* transfer_buffer; u32 transfer_buffer_length, actual_length,
             transfer_flags; int status; void* context; usb_complete_t complete; struct urb* next; };
#define URB_ZERO_PACKET 0x0040
#define USB_DIR_IN 0x80
#define usb_sndctrlpipe(d, ep) 0u
#define usb_rcvctrlpipe(d, ep) (unsigned)USB_DIR_IN
#define usb_sndbulkpipe(d, ep) (unsigned)(ep)
#define usb_rcvbulkpipe(d, ep) (unsigned)(USB_DIR_IN | (ep))
#define usb_endpoint_num(e) ((e)->bEndpointAddress & 0x0f)
#define usb_endpoint_dir_in(e) (((e)->bEndpointAddress & USB_DIR_IN) != 0)
#define usb_endpoint_dir_out(e) (((e)->bEndpointAddress & USB_DIR_IN) == 0)
#define usb_endpoint_xfer_bulk(e) (((e)->bmAttributes & 3) == 2)
#define usb_endpoint_xfer_int(e) (((e)->bmAttributes & 3) == 3)
#define interface_to_usbdev(i) ((i)->udev)
#define usb_set_intfdata(i, p) ((i)->data = (p))
#define usb_get_intfdata(i) ((i)->data)
#define usb_alloc_urb(n, f) ((struct urb*)calloc(1, sizeof(struct urb)))
#define usb_free_urb(u) free(u)
#define usb_fill_bulk_urb(u, d, p, b, n, cb, ctx)                                                                         ((u)->dev = (d), (u)->pipe = (p), (u)->transfer_buffer = (b), (u)->transfer_buffer_length = (n),                    (u)->complete = (cb), (u)->context = (ctx))
#define usb_reset_device(d) 0   /* the stick stays as it is when nbt_wifi stops; the next start powers it on again */
int usb_control_msg(struct usb_device* d, unsigned pipe, u8 request, u8 type, u16 value, u16 index, void* data, u16 size,
                    int timeout_ms);
int usb_submit_urb(struct urb* u, gfp_t f);
void usb_kill_urb(struct urb* u);
#define dev_dbg_ratelimited(d, ...) ((void)0)
#define ALIGN(x, a) (((x) + (a) - 1) & ~((__typeof__(x))(a) - 1))
#define round_up(x, y) ALIGN(x, y)

#include "kcompat_mac80211.h"

#endif
