/* SPDX-License-Identifier: GPL-3.0-or-later
 * The names pad_usb.c uses from QNX's <sys/usbdi.h>, for PC builds only.
 * The car build uses the SDK's own header. */
#ifndef FAKE_USBDI_H
#define FAKE_USBDI_H
#include <errno.h>
#include <stddef.h>
#include <stdint.h>

#define EOK 0
typedef uint8_t _Uint8t;
typedef uint16_t _Uint16t;
typedef uint32_t _Uint32t;

enum { USB_VERSION = 0x200, USBD_VERSION = 0x101, USB_DESC_ENDPOINT = 5, USB_DESC_HID = 0x21,
       USB_DESC_REPORT = 0x22, USB_DIRECTION_HOST = 0x80, USB_TYPE_STANDARD = 0,
       USB_RECIPIENT_INTERFACE = 1, URB_DIR_IN = 1, URB_DIR_OUT = 2, URB_SHORT_XFER_OK = 4 };
#define USBD_CONNECT_WILDCARD 0xffffffffu
#define USBD_TIME_INFINITY 0xffffffffu

struct usbd_connection;
struct usbd_device;
struct usbd_pipe;
struct usbd_urb;
struct usbd_desc_node;
typedef struct { _Uint32t vendor, device, dclass, subclass, protocol; } usbd_device_ident_t;
typedef struct { _Uint8t path, devno; _Uint16t generation; usbd_device_ident_t ident;
                 _Uint32t config, iface, alternate; } usbd_device_instance_t;
typedef struct {
    _Uint32t nentries;
    void (*insertion)(struct usbd_connection *, usbd_device_instance_t *);
    void (*removal)(struct usbd_connection *, usbd_device_instance_t *);
    void (*event)(struct usbd_connection *, usbd_device_instance_t *, _Uint16t);
} usbd_funcs_t;
#define _USBDI_NFUNCS 3
typedef struct { const char *path; _Uint16t vusb, vusbd; _Uint32t flags; int argc; char **argv;
                 _Uint32t evtbufsz; usbd_device_ident_t *ident; usbd_funcs_t *funcs;
                 _Uint16t connect_wait; _Uint8t evtprio; } usbd_connect_parm_t;
typedef struct { _Uint8t bLength, bDescriptorType, bEndpointAddress, bmAttributes;
                 _Uint8t wMaxPacketSize[2], bInterval; } usbd_endpoint_descriptor_t;
typedef struct { _Uint8t bLength; } usbd_interface_descriptor_t;
typedef union { usbd_endpoint_descriptor_t endpoint; } usbd_descriptors_t;

int usbd_connect(usbd_connect_parm_t *, struct usbd_connection **);
int usbd_disconnect(struct usbd_connection *);
int usbd_attach(struct usbd_connection *, usbd_device_instance_t *, size_t, struct usbd_device **);
int usbd_detach(struct usbd_device *);
int usbd_select_config(struct usbd_device *, _Uint8t);
int usbd_select_interface(struct usbd_device *, _Uint8t, _Uint8t);
int usbd_open_pipe(struct usbd_device *, usbd_descriptors_t *, struct usbd_pipe **);
int usbd_close_pipe(struct usbd_pipe *);
int usbd_abort_pipe(struct usbd_pipe *);
int usbd_reset_pipe(struct usbd_pipe *);
struct usbd_urb *usbd_alloc_urb(struct usbd_urb *);
struct usbd_urb *usbd_free_urb(struct usbd_urb *);
void *usbd_alloc(size_t);
void usbd_free(void *);
int usbd_descriptor(struct usbd_device *, int, _Uint8t, _Uint16t, _Uint8t, _Uint16t, _Uint8t *, size_t);
int usbd_setup_interrupt(struct usbd_urb *, _Uint32t, void *, _Uint32t);
int usbd_io(struct usbd_urb *, struct usbd_pipe *,
            void (*)(struct usbd_urb *, struct usbd_pipe *, void *), void *, _Uint32t);
int usbd_urb_status(struct usbd_urb *, _Uint32t *, _Uint32t *);
usbd_descriptors_t *usbd_parse_descriptors(struct usbd_device *, struct usbd_desc_node *, _Uint8t, int,
                                           struct usbd_desc_node **);
usbd_interface_descriptor_t *usbd_interface_descriptor(struct usbd_device *, _Uint8t, _Uint8t, _Uint8t,
                                                       struct usbd_desc_node **);
#endif
