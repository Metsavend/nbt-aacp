/* nbt_carplay host test: a pretend QNX <sys/usbdi.h>, only what cp_usb.c uses, for test_usb_host.c. The names are
 * QNX's; the values of the constants are this file's own (cp_usb.c compares them, never prints them as QNX's), except
 * the status values, which are the ones seen in the car logs (01000000 complete, 0a000000 aborted).
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 */
#ifndef TEST_USB_STUB_USBDI_H
#define TEST_USB_STUB_USBDI_H

#include <stddef.h>

#ifndef EOK
#define EOK 0   /* QNX has it in <errno.h> */
#endif

typedef unsigned int _Uint32t;
typedef unsigned short _Uint16t;
typedef unsigned char _Uint8t;

#define USB_VERSION 0x0100
#define USBD_VERSION 0x0100
#define USBD_CONNECT_WILDCARD 0xffffffffu
#define _USBDI_NFUNCS 4
#define USBD_TIME_INFINITY 0xffffffffu
#define USBD_STATUS_CMP 0x01000000u
#define USBD_STATUS_CMP_ERR 0x02000000u
#define USBD_STATUS_ABORTED 0x08000000u
#define USBD_URB_STATUS_MASK 0xff000000u
#define URB_DIR_IN 0x01u
#define URB_DIR_OUT 0x02u
#define URB_SHORT_XFER_OK 0x04u
#define USB_DESC_DEVICE 0x01
#define USB_DESC_ENDPOINT 0x05
#define USB_TYPE_VENDOR 0x40
#define USB_RECIPIENT_DEVICE 0x00
#define USB_DIRECTION_HOST 0x00

struct usbd_connection;
struct usbd_device;
struct usbd_pipe;
struct usbd_urb;
struct usbd_desc_node;

typedef struct {
    _Uint32t vendor, device, dclass, subclass, protocol;
} usbd_device_ident_t;

typedef struct {
    usbd_device_ident_t ident;
    _Uint32t path, devno, generation, config, iface, alternate;
} usbd_device_instance_t;

typedef struct {
    _Uint32t nentries;
    void (*insertion)(struct usbd_connection*, usbd_device_instance_t*);
    void (*removal)(struct usbd_connection*, usbd_device_instance_t*);
    void (*event)(struct usbd_connection*, usbd_device_instance_t*, _Uint16t);
} usbd_funcs_t;

typedef struct {
    const char* path;
    _Uint16t vusb, vusbd;
    _Uint32t flags;
    int argc;
    char** argv;
    _Uint32t evtbufsz;
    usbd_device_ident_t* ident;
    usbd_funcs_t* funcs;
    _Uint16t connect_wait;
} usbd_connect_parm_t;

typedef struct {
    _Uint8t bLength, bDescriptorType, bEndpointAddress, bmAttributes;
    _Uint16t wMaxPacketSize;
    _Uint8t bInterval;
} usbd_endpoint_descriptor_t;

typedef struct {
    _Uint8t bLength, bDescriptorType, bInterfaceNumber, bAlternateSetting, bNumEndpoints, bInterfaceClass,
        bInterfaceSubClass, bInterfaceProtocol, iInterface;
} usbd_interface_descriptor_t;

typedef struct {
    _Uint8t bLength, bDescriptorType;
} usbd_configuration_descriptor_t;

typedef union {
    struct {
        _Uint8t bLength, bDescriptorType;
    } generic;
    usbd_endpoint_descriptor_t endpoint;
} usbd_descriptors_t;

typedef void (*usbd_cbf_t)(struct usbd_urb*, struct usbd_pipe*, void*);

int usbd_connect(usbd_connect_parm_t* parm, struct usbd_connection** conn);
int usbd_disconnect(struct usbd_connection* conn);
int usbd_attach(struct usbd_connection* conn, usbd_device_instance_t* inst, size_t extra, struct usbd_device** dev);
int usbd_detach(struct usbd_device* dev);
usbd_descriptors_t* usbd_parse_descriptors(struct usbd_device* dev, struct usbd_desc_node* in, _Uint8t type, int index,
                                           struct usbd_desc_node** out);
usbd_configuration_descriptor_t* usbd_configuration_descriptor(struct usbd_device* dev, _Uint8t cfg,
                                                               struct usbd_desc_node** node);
usbd_interface_descriptor_t* usbd_interface_descriptor(struct usbd_device* dev, _Uint8t cfg, _Uint8t ifc, _Uint8t alt,
                                                       struct usbd_desc_node** node);
char* usbd_string(struct usbd_device* dev, _Uint8t index, int langid);
int usbd_select_config(struct usbd_device* dev, _Uint8t cfg);
int usbd_select_interface(struct usbd_device* dev, _Uint8t ifc, _Uint8t alt);
int usbd_open_pipe(struct usbd_device* dev, usbd_descriptors_t* desc, struct usbd_pipe** pipe);
int usbd_close_pipe(struct usbd_pipe* pipe);
int usbd_abort_pipe(struct usbd_pipe* pipe);
struct usbd_urb* usbd_alloc_urb(struct usbd_urb* link);
struct usbd_urb* usbd_free_urb(struct usbd_urb* urb);
void* usbd_alloc(size_t size);
void usbd_free(void* p);
int usbd_setup_bulk(struct usbd_urb* urb, _Uint32t flags, void* addr, _Uint32t len);
int usbd_setup_interrupt(struct usbd_urb* urb, _Uint32t flags, void* addr, _Uint32t len);
int usbd_setup_vendor(struct usbd_urb* urb, _Uint32t flags, _Uint16t request, _Uint16t rtype, _Uint16t value,
                      _Uint16t index, void* addr, _Uint32t len);
int usbd_io(struct usbd_urb* urb, struct usbd_pipe* pipe, usbd_cbf_t func, void* handle, _Uint32t timeout);
int usbd_urb_status(struct usbd_urb* urb, _Uint32t* status, _Uint32t* len);

#endif
