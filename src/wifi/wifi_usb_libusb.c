/* nbt_wifi on a PC: wifi_usb.h over libusb-1.0 instead of QNX usbdi, so the real nbt_wifi runs on the real stick
 * (Linux; on WSL through usbipd). Never in the head unit's build. Not thread-hungry: one claimed interface, synchronous
 * transfers (libusb's are thread-safe; Rx runs on nbt_wifi's own thread).
 * SPDX-License-Identifier: GPL-3.0-only
 *
 *   gcc -std=gnu99 -Isrc/wifi ... src/wifi/wifi_usb_libusb.c ... -lusb-1.0
 */
#include <errno.h>
#include <libusb-1.0/libusb.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "wifi_usb.h"

void say(const char* fmt, ...) __attribute__((format(printf, 1, 2)));

struct wusb {
    libusb_device_handle* h;
    unsigned char in, out[4];
    unsigned nout;
    volatile int gone;
};

static libusb_context* g_ctx;

static const struct wusb_id* known(libusb_device* d)
{
    struct libusb_device_descriptor dd;
    const struct wusb_id* i;
    if (libusb_get_device_descriptor(d, &dd))
        return 0;
    for (i = WUSB_IDS; i->vendor; ++i)
        if (dd.idVendor == i->vendor && dd.idProduct == i->product)
            return i;
    return 0;
}

int wusb_start(void)
{
    return libusb_init(&g_ctx) ? -1 : 0;
}

void wusb_stop(void)
{
    libusb_exit(g_ctx);
    g_ctx = 0;
}

static const struct wusb_id* find(libusb_device** found)
{
    libusb_device** list;
    const struct wusb_id* id = 0;
    ssize_t n = libusb_get_device_list(g_ctx, &list), i;
    for (i = 0; i < n && !id; ++i)
        if ((id = known(list[i])) != 0 && found)
            *found = libusb_ref_device(list[i]);
    if (n >= 0)
        libusb_free_device_list(list, 1);
    return id;
}

const struct wusb_id* wusb_present(void)
{
    return find(0);
}

struct wusb* wusb_open(void)
{
    static struct wusb u;
    libusb_device* d = 0;
    struct libusb_config_descriptor* c;
    const struct libusb_interface_descriptor* ifc;
    int i;
    memset(&u, 0, sizeof(u));
    if (!find(&d))
        return 0;
    i = libusb_open(d, &u.h);
    libusb_unref_device(d);
    if (i) {
        say("usb: open: %s", libusb_strerror(i));
        return 0;
    }
    libusb_set_auto_detach_kernel_driver(u.h, 1);   /* rtw88_8822bu / rtw88_8821au, if Linux took it */
    if ((i = libusb_claim_interface(u.h, 0)) != 0 || libusb_get_active_config_descriptor(libusb_get_device(u.h), &c)) {
        say("usb: interface 0: %s", libusb_strerror(i));
        libusb_close(u.h);
        return 0;
    }
    ifc = &c->interface[0].altsetting[0];
    for (i = 0; i < ifc->bNumEndpoints; ++i) {   /* in descriptor order, as wifi_usb.c takes them */
        const struct libusb_endpoint_descriptor* e = &ifc->endpoint[i];
        if ((e->bmAttributes & 3) != LIBUSB_TRANSFER_TYPE_BULK)
            continue;
        if (e->bEndpointAddress & 0x80)
            u.in = e->bEndpointAddress;
        else if (u.nout < 4)
            u.out[u.nout++] = e->bEndpointAddress;
    }
    libusb_free_config_descriptor(c);
    say("usb: stick: bulk in %02x, %u bulk out", u.in, u.nout);
    return &u;
}

int wusb_gone(const struct wusb* u)
{
    return u->gone;
}

int wusb_wedged(const struct wusb* u)
{
    (void)u;
    return 0;
}

unsigned wusb_nout(const struct wusb* u)
{
    return u->nout;
}

static int err(struct wusb* u, int r)
{
    if (r == LIBUSB_ERROR_NO_DEVICE)
        u->gone = 1;
    return u->gone ? ENXIO : r == LIBUSB_ERROR_TIMEOUT ? ETIMEDOUT : EIO;
}

int wusb_reg(struct wusb* u, int in, unsigned addr, void* buf, unsigned n)
{
    int r, tries;
    if (u->gone)
        return ENXIO;
    for (tries = 0; tries < 10; ++tries) {
        r = libusb_control_transfer(u->h, in ? 0xc0 : 0x40, 0x05, (uint16_t)addr, 0, (unsigned char*)buf,
                                    (uint16_t)n, 250);
        if (r == (int)n)
            return 0;
        if (r == LIBUSB_ERROR_NO_DEVICE)
            break;
        usleep(10000);
    }
    say("usb: register %04x %s failed: %s", addr, in ? "read" : "write", r < 0 ? libusb_strerror(r) : "short");
    return err(u, r < 0 ? r : LIBUSB_ERROR_IO);
}

int wusb_out(struct wusb* u, unsigned i, const void* buf, unsigned n, unsigned ms)
{
    int got = 0, r;
    if (i >= u->nout)
        return EINVAL;
    r = libusb_bulk_transfer(u->h, u->out[i], (unsigned char*)buf, (int)n, &got, ms);
    return r ? err(u, r) : 0;
}

int wusb_in(struct wusb* u, void* buf, unsigned n, unsigned ms)
{
    int got = 0;
    const int r = libusb_bulk_transfer(u->h, u->in, (unsigned char*)buf, (int)n, &got, ms);
    if (r == LIBUSB_ERROR_TIMEOUT)
        return got;
    if (r) {
        err(u, r);
        return u->gone ? -1 : 0;
    }
    return got;
}

int wusb_close(struct wusb* u)
{
    if (!u)
        return 0;
    libusb_release_interface(u->h, 0);
    libusb_close(u->h);
    return 0;
}

void wusb_spin_us(unsigned us)
{
    struct timespec t, now;
    clock_gettime(CLOCK_MONOTONIC, &t);
    do
        clock_gettime(CLOCK_MONOTONIC, &now);
    while ((now.tv_sec - t.tv_sec) * 1000000L + (now.tv_nsec - t.tv_nsec) / 1000 < (long)us);
}
