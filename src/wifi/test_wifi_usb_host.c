/* nbt_wifi host test: wifi_usb.c against a pretend usbdi (src/carplay/test_usb_stub/sys/usbdi.h). The stick is read all the
 * time: when wusb_in() has something, the next read is already with the stack; nothing is lost, doubled or mixed up; a read
 * that brings nothing stays, but one the stack has lost is given again; errors and refusals do not end it; wusb_close() ends what is under way and frees everything.
 * Build and run on a PC (Linux):
 *   gcc -std=gnu99 -D_GNU_SOURCE -Wall -Wextra -g -fsanitize=address -pthread -Isrc/carplay/test_usb_stub -Isrc/wifi \
 *       src/wifi/test_wifi_usb_host.c -o test_wifi_usb && ./test_wifi_usb
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 */
#include <stdarg.h>
void nanospin_ns(unsigned long ns);   /* QNX's <time.h> */
#include "wifi_usb.c"

static int g_failed, g_checks;
static void check(const char* what, int ok)
{
    ++g_checks;
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    g_failed |= !ok;
}
void say(const char* fmt, ...)
{
    va_list a;
    va_start(a, fmt);
    printf("     ");
    vprintf(fmt, a);
    printf("\n");
    va_end(a);
}
void nanospin_ns(unsigned long ns) { (void)ns; }
const struct wusb_id WUSB_IDS[] = {{0x2c4e, 0x0102, "the stick", 0}, {0, 0, 0, 0}};   /* nbt_wifi.c */

/* ---- the pretend stack: one device with a bulk pipe in and two out; the reads stay until wire() has something ---- */

struct usbd_urb {
    unsigned flags, len, status, actual;
    void* buf;
};
struct usbd_pipe {
    int in;
    struct usbd_urb* urb;   /* with the stack */
    usbd_cbf_t f;
    void* h;
};
static pthread_mutex_t w_m = PTHREAD_MUTEX_INITIALIZER;
static struct usbd_pipe* w_in;
static int w_refuse, w_hold_out, w_aborts, w_open, w_allocs, w_double, w_reads;
static usbd_descriptors_t w_ep[3];
static usbd_interface_descriptor_t w_ifc;

int usbd_connect(usbd_connect_parm_t* parm, struct usbd_connection** conn)
{
    usbd_device_instance_t d;
    memset(&d, 0, sizeof(d));
    d.ident.vendor = 0x2c4e;
    d.ident.device = 0x0102;
    d.devno = 2;
    *conn = (struct usbd_connection*)&w_ifc;
    parm->funcs->insertion(*conn, &d);
    return EOK;
}
int usbd_disconnect(struct usbd_connection* c) { (void)c; return EOK; }
int usbd_attach(struct usbd_connection* c, usbd_device_instance_t* i, size_t e, struct usbd_device** d)
{
    (void)c; (void)i; (void)e;
    *d = (struct usbd_device*)&w_ifc;
    return EOK;
}
int usbd_detach(struct usbd_device* d) { (void)d; return EOK; }
usbd_descriptors_t* usbd_parse_descriptors(struct usbd_device* d, struct usbd_desc_node* in, _Uint8t type, int k,
                                           struct usbd_desc_node** out)
{
    (void)d; (void)in; (void)out;
    if (type == USB_DESC_DEVICE)
        return &w_ep[0];
    if (k > 2)
        return 0;
    w_ep[k].endpoint.bmAttributes = 2;
    w_ep[k].endpoint.bEndpointAddress = k ? 1 + k : 0x81;
    return &w_ep[k];
}
usbd_interface_descriptor_t* usbd_interface_descriptor(struct usbd_device* d, _Uint8t c, _Uint8t i, _Uint8t a,
                                                       struct usbd_desc_node** n)
{
    (void)d; (void)c; (void)i; (void)a; (void)n;
    return &w_ifc;
}
int usbd_open_pipe(struct usbd_device* d, usbd_descriptors_t* e, struct usbd_pipe** p)
{
    (void)d;
    *p = calloc(1, sizeof(**p));
    (*p)->in = e->endpoint.bEndpointAddress == 0x81;
    if ((*p)->in)
        w_in = *p;
    ++w_open;
    return EOK;
}
int usbd_close_pipe(struct usbd_pipe* p) { --w_open; free(p); return EOK; }
struct usbd_urb* usbd_alloc_urb(struct usbd_urb* l) { (void)l; ++w_allocs; return calloc(1, sizeof(struct usbd_urb)); }
struct usbd_urb* usbd_free_urb(struct usbd_urb* u) { --w_allocs; free(u); return 0; }
void* usbd_alloc(size_t n) { ++w_allocs; return malloc(n); }
void usbd_free(void* p) { --w_allocs; free(p); }
int usbd_setup_bulk(struct usbd_urb* u, _Uint32t f, void* a, _Uint32t n)
{
    u->flags = f;
    u->buf = a;
    u->len = n;
    return EOK;
}
int usbd_setup_vendor(struct usbd_urb* u, _Uint32t f, _Uint16t r, _Uint16t t, _Uint16t v, _Uint16t i, void* a, _Uint32t n)
{
    (void)r; (void)t; (void)v; (void)i;
    return usbd_setup_bulk(u, f, a, n);
}
int usbd_urb_status(struct usbd_urb* u, _Uint32t* s, _Uint32t* n)
{
    *s = u->status;
    *n = u->actual;
    return EOK;
}
static void end(struct usbd_pipe* p, unsigned status, const void* data, unsigned n)
{
    struct usbd_urb* u;
    pthread_mutex_lock(&w_m);
    u = p->urb;
    p->urb = 0;
    pthread_mutex_unlock(&w_m);
    if (!u)
        return;
    if (data)
        memcpy(u->buf, data, n);
    u->status = status;
    u->actual = data ? n : 0;
    p->f(u, p, p->h);
}
int usbd_io(struct usbd_urb* u, struct usbd_pipe* p, usbd_cbf_t f, void* h, _Uint32t timeout)
{
    (void)timeout;
    if (p->in && w_refuse && w_refuse--)
        return EBUSY;
    pthread_mutex_lock(&w_m);
    w_double |= p->urb != 0;
    w_reads += p->in;
    p->urb = u;
    p->f = f;
    p->h = h;
    pthread_mutex_unlock(&w_m);
    if (!p->in && !w_hold_out) {
        static unsigned char none[1];
        u->status = USBD_STATUS_CMP;
        u->actual = u->len;
        p->urb = 0;
        (void)none;
        f(u, p, h);
    }
    return EOK;
}
int usbd_abort_pipe(struct usbd_pipe* p)
{
    ++w_aborts;
    end(p, USBD_STATUS_CMP_ERR | USBD_STATUS_ABORTED, 0, 0);
    return EOK;
}

/* the stick: numbered transfers of 4 to 12000 bytes, given only to a read that waits */
enum { WIRE_N = 20000 };
static volatile int wire_sent, wire_run;
static long long wire_none;   /* us in all without a read with the stack */
static long long us(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000000LL + t.tv_nsec / 1000;
}
static void* wire(void* a)
{
    static unsigned char b[12000];
    (void)a;
    while (wire_run && wire_sent < WIRE_N) {
        const long long t = us();
        const unsigned n = 4 + (unsigned)(wire_sent * 7919 % 11996);
        int k = wire_sent;
        while (wire_run && !w_in->urb)
            sched_yield();
        wire_none += us() - t;
        memset(b, k & 0xff, n);
        memcpy(b, &k, 4);
        ++wire_sent;
        end(w_in, USBD_STATUS_CMP, b, n);
    }
    return 0;
}

int main(void)
{
    static unsigned char b[12288];
    struct wusb* u;
    pthread_t t;
    long long t0;
    int k, n, ok = 1, pending = 1;
    check("the stick is found and opened", !wusb_start() && wusb_present() && (u = wusb_open()) != 0 && wusb_nout(u) == 2);
    for (n = 0; n < 5; ++n)
        wusb_out(u, 1, b, 100, 100);   /* the firmware */
    t0 = us();
    n = wusb_in(u, b, sizeof(b), 30);
    check("nothing comes: 0 after the time given, the read stays with the stack", !n && us() - t0 > 25000 && w_in->urb);
    n = wusb_in(u, b, sizeof(b), 10);
    check("asked again: no second read is given, what went out before does not count", !n && !w_double && !w_aborts);
    wire_run = 1;
    pthread_create(&t, 0, wire, 0);
    for (k = 0; k < WIRE_N && ok; ) {
        n = wusb_in(u, b, sizeof(b), 1000);
        if (!n)
            continue;
        {
            int got;
            memcpy(&got, b, 4);
            pending &= w_reads == k + 2;   /* the next one was given to the stack before this one is looked at */
            ok = got == k && n == 4 + k * 7919 % 11996 && (n < 5 || b[n - 1] == (unsigned char)k);
            ++k;
        }
    }
    pthread_join(t, 0);
    printf("     %d transfers; %lld us in all without a read with the stack\n", k, wire_none);
    check("20000 transfers: each once, in order, whole", ok && k == WIRE_N && !w_double);
    check("the next read is with the stack before one is looked at", pending);
    /* an error, a refusal: it goes on */
    end(w_in, USBD_STATUS_CMP_ERR, 0, 0);
    ok = wusb_in(u, b, sizeof(b), 10) == 0 && !w_in->urb;
    ok &= wusb_in(u, b, sizeof(b), 10) == 0 && w_in->urb;
    check("a read that ended with an error: the next one after a moment", ok);
    w_refuse = 2;
    end(w_in, USBD_STATUS_CMP, "abc", 3);
    ok = wusb_in(u, b, sizeof(b), 10) == 3 && !memcmp(b, "abc", 3) && !w_in->urb;
    ok &= wusb_in(u, b, sizeof(b), 10) == 0 && !w_in->urb && wusb_in(u, b, sizeof(b), 10) == 0 && w_in->urb;
    end(w_in, USBD_STATUS_CMP, "defg", 4);
    check("the stack refuses a read: what came is there, and it goes on", ok && wusb_in(u, b, sizeof(b), 10) == 4 &&
          !memcmp(b, "defg", 4));
    /* sending */
    check("a frame out", !wusb_out(u, 1, b, 100, 100));
    w_hold_out = 1;
    check("a frame that is not taken: given up after its time", wusb_out(u, 1, b, 100, 20) == ETIMEDOUT && !wusb_wedged(u));
    w_hold_out = 0;
    check("and the next one goes", !wusb_out(u, 1, b, 100, 100));
    /* the stack has lost the read (mecombat's log, 2026-12-27): sending goes on, nothing comes in any more */
    w_aborts = 0;
    for (t0 = us(); us() - t0 < 3200000; )
        wusb_in(u, b, sizeof(b), 100);
    check("quiet for 3 s and nothing sent: the read stays", !w_aborts && w_in->urb);
    end(w_in, USBD_STATUS_CMP, "abc", 3);
    ok = wusb_in(u, b, sizeof(b), 10) == 3;
    k = w_reads;
    for (n = 0; n < 5; ++n)
        ok &= !wusb_out(u, 1, b, 100, 100);
    for (t0 = us(); us() - t0 < 2500000; )
        wusb_in(u, b, sizeof(b), 100);
    check("sent, no answer for 2.5 s: the read stays", ok && !w_aborts && w_reads == k);
    for (; us() - t0 < 3500000; )
        wusb_in(u, b, sizeof(b), 100);
    check("after 3 s it is taken back and given again, once", w_aborts == 1 && w_reads == k + 1 && w_in->urb && !w_double);
    end(w_in, USBD_STATUS_CMP, "defg", 4);
    check("and what comes then is there", wusb_in(u, b, sizeof(b), 10) == 4 && !memcmp(b, "defg", 4) && !wusb_wedged(u));
    /* the end, with a read under way, and with one that is over but was not fetched */
    check("closed with a read under way", w_in->urb && !wusb_close(u) && !w_open && !w_allocs);
    u = wusb_open();
    wusb_in(u, b, sizeof(b), 1);
    end(w_in, USBD_STATUS_CMP, "x", 1);
    check("closed with one that nobody fetched", !wusb_close(u) && !w_open && !w_allocs);
    wusb_stop();
    printf("%d checks: %s\n", g_checks, g_failed ? "FAILED" : "all passed");
    return g_failed;
}
