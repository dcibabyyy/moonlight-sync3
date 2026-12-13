/* SPDX-License-Identifier: GPL-3.0-or-later
 * QNX's USB library, found in the car while running. The SDK's own copy
 * (libusbdi.a) may not be given to other people, so it is never linked in: a
 * car without libusbdi.so.2 simply has no gamepads, and all the rest works.
 * Include after <sys/usbdi.h>. Built with USB=static, this file does nothing. */
#ifndef ML_USB_LOAD_H
#define ML_USB_LOAD_H
#ifdef ML_USB_STATIC
static int usb_load(void) { return 0; }
#else
#include <dlfcn.h>

#define USB_CALLS(X) \
    X(usbd_connect) X(usbd_disconnect) X(usbd_attach) X(usbd_detach) X(usbd_select_config) \
    X(usbd_select_interface) X(usbd_open_pipe) X(usbd_close_pipe) X(usbd_abort_pipe) \
    X(usbd_reset_pipe) X(usbd_alloc_urb) X(usbd_free_urb) X(usbd_alloc) X(usbd_free) \
    X(usbd_descriptor) X(usbd_setup_interrupt) X(usbd_io) X(usbd_urb_status) \
    X(usbd_parse_descriptors) X(usbd_interface_descriptor)

#define X(name) __typeof__(&name) name;
static struct { USB_CALLS(X) } usb;
#undef X

/* 0 when every call was found. Asked once: the library does not appear later. */
static int usb_load(void)
{
    static const char *const names[] = {
#define X(name) #name,
        USB_CALLS(X)
#undef X
    };
    static int result = 1;
    void *lib, **slot = (void **)&usb;
    size_t i;

    if (result <= 0)
        return result;
    result = -1;
    lib = dlopen("libusbdi.so.2", RTLD_NOW | RTLD_LOCAL);
    if (lib == NULL)
        lib = dlopen("libusbdi.so", RTLD_NOW | RTLD_LOCAL);
    if (lib == NULL) {
        say("pad_usb=no_library");
        return result;
    }
    for (i = 0; i < sizeof(names) / sizeof(names[0]); i++)
        if ((slot[i] = dlsym(lib, names[i])) == NULL) {
            say("pad_usb=missing %s", names[i]);
            dlclose(lib);
            return result;
        }
    return result = 0;
}

#define usbd_connect usb.usbd_connect
#define usbd_disconnect usb.usbd_disconnect
#define usbd_attach usb.usbd_attach
#define usbd_detach usb.usbd_detach
#define usbd_select_config usb.usbd_select_config
#define usbd_select_interface usb.usbd_select_interface
#define usbd_open_pipe usb.usbd_open_pipe
#define usbd_close_pipe usb.usbd_close_pipe
#define usbd_abort_pipe usb.usbd_abort_pipe
#define usbd_reset_pipe usb.usbd_reset_pipe
#define usbd_alloc_urb usb.usbd_alloc_urb
#define usbd_free_urb usb.usbd_free_urb
#define usbd_alloc usb.usbd_alloc
#define usbd_free usb.usbd_free
#define usbd_descriptor usb.usbd_descriptor
#define usbd_setup_interrupt usb.usbd_setup_interrupt
#define usbd_io usb.usbd_io
#define usbd_urb_status usb.usbd_urb_status
#define usbd_parse_descriptors usb.usbd_parse_descriptors
#define usbd_interface_descriptor usb.usbd_interface_descriptor
#endif
#endif
