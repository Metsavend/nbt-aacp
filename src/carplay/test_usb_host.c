/* nbt_carplay host test: cp_usb.c's transfers against a pretend usbdi (test_usb_stub/sys/usbdi.h). Checks the reads
 * of a full-speed link (at most 4096 bytes asked for, so one OHCI transfer descriptor; high speed as before), that a
 * read which times out stays with the stack and is not given again, that an odd completion status is logged (5 times
 * at most) and that usb_close() ends a read that is still with the stack.
 * Build and run on a PC (Linux or macOS):
 *   gcc -std=gnu99 -Wall -Wextra -pthread -Isrc/carplay/test_usb_stub -Isrc/carplay src/carplay/test_usb_host.c \
 *       -o test_usb && ./test_usb
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 */
#include <stdarg.h>
#include "cp_usb.c"

struct cp_options g_opt;
volatile int g_stop;

static char g_log[8192];
static unsigned g_logged;   /* say() lines */

void say(const char* fmt, ...)
{
    va_list a;
    const size_t n = strlen(g_log);
    va_start(a, fmt);
    vsnprintf(g_log + n, sizeof(g_log) - n, fmt, a);
    va_end(a);
    if (strlen(g_log) + 1 < sizeof(g_log))
        strcat(g_log, "\n");
    ++g_logged;
}
void cp_step(int rank, const char* fmt, ...) { (void)rank; (void)fmt; }
void cp_random(void* out, size_t n) { memset(out, 0x5a, n); }
unsigned get16le(const unsigned char* p) { return (unsigned)p[0] | (unsigned)p[1] << 8; }
unsigned get32le(const unsigned char* p) { return get16le(p) | get16le(p + 2) << 16; }
void put32le(unsigned char* p, unsigned v)
{
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16);
    p[3] = (unsigned char)(v >> 24);
}
void cond_init_mono(pthread_cond_t* c) { pthread_cond_init(c, 0); }   /* the test's clock: CLOCK_REALTIME */
void deadline_mono(struct timespec* t, unsigned ms)
{
    clock_gettime(CLOCK_REALTIME, t);
    t->tv_sec += ms / 1000;
    t->tv_nsec += (long)(ms % 1000) * 1000000L;
    if (t->tv_nsec >= 1000000000L) {
        t->tv_nsec -= 1000000000L;
        ++t->tv_sec;
    }
}

/* ---- the pretend USB stack: one transfer at a time, completed at once or held until fake_complete() ---- */

struct usbd_urb {
    unsigned flags, len, status, actual;
    void* buf;
};
struct usbd_pipe {
    int id;
};
static struct usbd_pipe g_pipes[8];
static unsigned g_npipes;
static struct {
    struct usbd_urb* urb;
    struct usbd_pipe* pipe;
    usbd_cbf_t f;
    void* h;
} g_held;
static unsigned g_submits, g_last_len, g_last_flags, g_aborts;
static int g_hold;                                  /* the next transfers stay with the "stack" */
static unsigned g_next_status = USBD_STATUS_CMP;    /* how the next one ends */
static unsigned char g_next[20000];
static unsigned g_next_n;
static unsigned g_packet = 64;                      /* wMaxPacketSize of the endpoints open_bulk finds */

static void finish(struct usbd_urb* u, struct usbd_pipe* p, usbd_cbf_t f, void* h, unsigned status, unsigned n)
{
    if (n > u->len)
        n = u->len;
    if ((u->flags & URB_DIR_IN) && n)
        memcpy(u->buf, g_next, n);
    u->status = status;
    u->actual = (u->flags & URB_DIR_IN) ? n : u->len;
    if (f)
        f(u, p, h);
}

static void fake_complete(void)
{
    struct usbd_urb* u = g_held.urb;
    g_held.urb = 0;
    finish(u, g_held.pipe, g_held.f, g_held.h, g_next_status, g_next_n);
}

int usbd_io(struct usbd_urb* urb, struct usbd_pipe* pipe, usbd_cbf_t func, void* handle, _Uint32t timeout)
{
    (void)timeout;
    ++g_submits;
    g_last_len = urb->len;
    g_last_flags = urb->flags;
    if (g_hold) {
        g_held.urb = urb;
        g_held.pipe = pipe;
        g_held.f = func;
        g_held.h = handle;
        return EOK;
    }
    finish(urb, pipe, func, handle, g_next_status, g_next_n);
    return EOK;
}
int usbd_abort_pipe(struct usbd_pipe* pipe)
{
    (void)pipe;
    ++g_aborts;
    if (g_held.urb) {
        struct usbd_urb* u = g_held.urb;
        g_held.urb = 0;
        finish(u, g_held.pipe, g_held.f, g_held.h, USBD_STATUS_CMP_ERR | USBD_STATUS_ABORTED, 0);
    }
    return EOK;
}
int usbd_setup_bulk(struct usbd_urb* urb, _Uint32t flags, void* addr, _Uint32t len)
{
    urb->flags = flags;
    urb->buf = addr;
    urb->len = len;
    return EOK;
}
int usbd_setup_interrupt(struct usbd_urb* urb, _Uint32t flags, void* addr, _Uint32t len)
{
    return usbd_setup_bulk(urb, flags, addr, len);
}
int usbd_urb_status(struct usbd_urb* urb, _Uint32t* status, _Uint32t* len)
{
    *status = urb->status;
    *len = urb->actual;
    return EOK;
}
struct usbd_urb* usbd_alloc_urb(struct usbd_urb* link)
{
    (void)link;
    return (struct usbd_urb*)calloc(1, sizeof(struct usbd_urb));
}
struct usbd_urb* usbd_free_urb(struct usbd_urb* urb)
{
    free(urb);
    return 0;
}
void* usbd_alloc(size_t size) { return calloc(1, size); }
void usbd_free(void* p) { free(p); }

/* one interface with a bulk IN (0x85) and a bulk OUT (0x04) endpoint of g_packet bytes */
static usbd_interface_descriptor_t g_ifc;
static usbd_descriptors_t g_eps[2];
usbd_interface_descriptor_t* usbd_interface_descriptor(struct usbd_device* dev, _Uint8t cfg, _Uint8t ifc, _Uint8t alt,
                                                       struct usbd_desc_node** node)
{
    (void)dev, (void)cfg, (void)ifc, (void)alt;
    *node = (struct usbd_desc_node*)&g_ifc;
    return &g_ifc;
}
usbd_descriptors_t* usbd_parse_descriptors(struct usbd_device* dev, struct usbd_desc_node* in, _Uint8t type, int index,
                                           struct usbd_desc_node** out)
{
    (void)dev, (void)in;
    if (type != USB_DESC_ENDPOINT || index < 0 || index > 1)
        return 0;
    g_eps[0].endpoint.bEndpointAddress = 0x85;
    g_eps[1].endpoint.bEndpointAddress = 0x04;
    g_eps[0].endpoint.bmAttributes = g_eps[1].endpoint.bmAttributes = 2;
    g_eps[0].endpoint.wMaxPacketSize = g_eps[1].endpoint.wMaxPacketSize = (_Uint16t)g_packet;
    *out = 0;
    return &g_eps[index];
}
int usbd_open_pipe(struct usbd_device* dev, usbd_descriptors_t* desc, struct usbd_pipe** pipe)
{
    (void)dev, (void)desc;
    *pipe = &g_pipes[g_npipes++ % 8];
    return EOK;
}

/* the rest of the usbdi cp_usb.c calls: not reached by this test */
int usbd_connect(usbd_connect_parm_t* parm, struct usbd_connection** conn) { (void)parm, (void)conn; return ENODEV; }
int usbd_disconnect(struct usbd_connection* conn) { (void)conn; return EOK; }
int usbd_attach(struct usbd_connection* c, usbd_device_instance_t* i, size_t e, struct usbd_device** d)
{
    (void)c, (void)i, (void)e, (void)d;
    return ENODEV;
}
int usbd_detach(struct usbd_device* dev) { (void)dev; return EOK; }
usbd_configuration_descriptor_t* usbd_configuration_descriptor(struct usbd_device* d, _Uint8t c, struct usbd_desc_node** n)
{
    (void)d, (void)c, (void)n;
    return 0;
}
char* usbd_string(struct usbd_device* dev, _Uint8t index, int langid) { (void)dev, (void)index, (void)langid; return 0; }
int usbd_select_config(struct usbd_device* dev, _Uint8t cfg) { (void)dev, (void)cfg; return EOK; }
int usbd_select_interface(struct usbd_device* dev, _Uint8t ifc, _Uint8t alt) { (void)dev, (void)ifc, (void)alt; return EOK; }
int usbd_close_pipe(struct usbd_pipe* pipe) { (void)pipe; return EOK; }
int usbd_setup_vendor(struct usbd_urb* urb, _Uint32t flags, _Uint16t request, _Uint16t rtype, _Uint16t value,
                      _Uint16t index, void* addr, _Uint32t len)
{
    (void)request, (void)rtype, (void)value, (void)index;
    return usbd_setup_bulk(urb, flags, addr, len);
}

/* ---- the checks ---- */

static int g_fail;
#define CHECK(c)                                                                                                    \
    do {                                                                                                            \
        if (!(c)) {                                                                                                 \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                                                     \
            g_fail = 1;                                                                                             \
        }                                                                                                           \
    } while (0)

static void open_pair(unsigned packet, unsigned size, struct usb_pipe* in, struct usb_pipe* out)
{
    memset(in, 0, sizeof(*in));
    memset(out, 0, sizeof(*out));
    g_packet = packet;
    CHECK(open_bulk((struct usbd_device*)1, 6, 1, 0, in, out, size) == 0);
}

int main(void)
{
    static unsigned char b[20000];
    struct usb_pipe in, out;
    unsigned actual, i, before;
    int rc;

    /* the size rule alone */
    CHECK(usb_fs_read(64, 16384) == 4096);
    CHECK(usb_fs_read(64, 18432) == 4096);
    CHECK(usb_fs_read(64, 4096) == 4096);
    CHECK(usb_fs_read(64, 100) == 100);
    CHECK(usb_fs_read(512, 18432) == 18432);
    CHECK(usb_fs_read(0, 18432) == 18432);   /* not known: as before */

    /* full speed (64-byte packets): one read asks for 4096 bytes at most, whatever the caller asks for */
    g_log[0] = 0;
    open_pair(64, 18432, &in, &out);
    CHECK(in.packet == 64 && in.ep == 0x85 && out.ep == 0x04);
    CHECK(in.max_in == 4096);
    CHECK(strstr(g_log, "full-speed link (64-byte packets") != 0);
    for (i = 0; i < 3000; ++i)
        g_next[i] = (unsigned char)i;
    g_next_n = 3000;
    rc = usb_xfer(&in, b, 18432, 100, &actual);
    CHECK(rc == EOK && actual == 3000 && g_last_len == 4096 && (g_last_flags & URB_DIR_IN));
    CHECK(b[0] == 0 && b[2999] == (unsigned char)2999);
    g_next_n = 20000;   /* the stack never hands back more than was asked for */
    rc = usb_xfer(&in, b, 18432, 100, &actual);
    CHECK(rc == EOK && actual == 4096 && g_last_len == 4096);
    /* writes are not cut */
    rc = usb_xfer(&out, b, 10000, 100, &actual);
    CHECK(rc == EOK && actual == 10000 && g_last_len == 10000 && (g_last_flags & URB_DIR_OUT));

    /* high speed (512-byte packets): as before */
    g_log[0] = 0;
    open_pair(512, 16384, &in, &out);
    CHECK(in.max_in == 16384 && strstr(g_log, "full-speed") == 0);
    g_next_n = 3000;
    rc = usb_xfer(&in, b, 16384, 100, &actual);
    CHECK(rc == EOK && actual == 3000 && g_last_len == 16384);

    /* a read that brings nothing in time stays with the stack: the next call waits for the same one */
    open_pair(64, 16384, &in, &out);
    g_hold = 1;
    before = g_submits;
    rc = usb_xfer(&in, b, 16384, 50, &actual);
    CHECK(rc == ETIMEDOUT && actual == 0 && g_submits == before + 1 && in.pending);
    rc = usb_xfer(&in, b, 16384, 50, &actual);
    CHECK(rc == ETIMEDOUT && g_submits == before + 1);   /* not given again */
    g_next_n = 700;
    fake_complete();
    rc = usb_xfer(&in, b, 16384, 50, &actual);
    CHECK(rc == EOK && actual == 700 && g_submits == before + 1 && !in.pending);
    g_hold = 0;

    /* an odd status: logged, 5 times at most; a read that ends so with nothing counts as "nothing came" */
    g_log[0] = 0;
    g_logged = 0;
    g_next_status = USBD_STATUS_CMP_ERR | 0x04;
    g_next_n = 0;
    for (i = 0; i < 7; ++i) {
        rc = usb_xfer(&in, b, 16384, 50, &actual);
        CHECK(rc == ETIMEDOUT && actual == 0);
    }
    CHECK(g_logged == 5);
    CHECK(strstr(g_log, "usb: pipe 85: a transfer ended with status 02000004, 0 bytes moved\n") != 0);
    CHECK(strstr(g_log, "(not logged any more)") != 0);
    g_next_status = USBD_STATUS_CMP;
    g_logged = 0;
    g_next_n = 10;
    rc = usb_xfer(&in, b, 16384, 50, &actual);
    CHECK(rc == EOK && actual == 10 && g_logged == 0);   /* a complete one: nothing logged */

    /* usb_close ends a read that is still with the stack before it disconnects, and logs nothing for its abort */
    {
        struct usb u;
        memset(&u, 0, sizeof(u));
        open_pair(64, 16384, &u.mux_in, &u.mux_out);
        u.conn = (struct usbd_connection*)1;
        g_hold = 1;
        rc = usb_xfer(&u.mux_in, b, 16384, 20, &actual);
        CHECK(rc == ETIMEDOUT && u.mux_in.pending);
        g_logged = 0;
        before = g_aborts;
        usb_close(&u);
        CHECK(g_aborts == before + 1 && u.mux_in.done && g_logged == 0 && !u.conn);
        g_hold = 0;
    }

    puts(g_fail ? "test_usb_host: FAILED" : "test_usb_host: all passed");
    return g_fail;
}
