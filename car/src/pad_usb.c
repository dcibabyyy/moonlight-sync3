/* SPDX-License-Identifier: GPL-3.0-or-later
 * Gamepads on the car's USB ports, read straight from QNX's USB server.
 *
 * What the SyncPlay car runs taught: the insertion callback comes once per
 * interface and is the moment to attach; its thread needs a real priority;
 * pipes are closed and transfers freed before the device is let go; and when
 * the car wakes up the USB server is a new one, so an idle connection is
 * renewed every 20 s. Nothing of Ford's is stopped or paused. */
#include "app.h"
#include "pad.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include <sys/usbdi.h>
#include "usb_load.h"

#ifndef ML_PAD_RENEW_S
#define ML_PAD_RENEW_S 20
#endif
enum { EVENT_PRIORITY = 21, REPORT_MAX = 64, DESCRIPTOR_MAX = 1024, HELLO_GAP_MS = 100 };

struct slot {
    enum { FREE, ATTACHED, READY } use;
    int gone, errors, reading, writing, announced, hello_step;
    unsigned long reports;
    long long hello_at;
    usbd_device_instance_t where;
    struct usbd_device *device;
    struct usbd_pipe *in, *out;
    struct usbd_urb *urb_in, *urb_out;
    uint8_t *buf_in, *buf_out;
    struct pad pad;
    uint16_t low, high;
    int rumble;                         /* low/high not sent yet */
    uint8_t reply[64];
    size_t reply_len;
};

static struct slot slot[MAX_PADS];
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t wake;
static pthread_t worker;
static int running, stopping, in_use, connected;

static int mask_locked(void)
{
    int i, mask = 0;

    for (i = 0; i < MAX_PADS; i++)
        if (slot[i].use == READY && slot[i].announced)
            mask |= 1 << i;
    return mask;
}

int pads_mask(void)
{
    int mask;

    pthread_mutex_lock(&lock);
    mask = mask_locked();
    pthread_mutex_unlock(&lock);
    return mask;
}

static void wait_ms(int ms)             /* with the lock held */
{
    struct timespec until;

    clock_gettime(CLOCK_MONOTONIC, &until);
    until.tv_sec += ms / 1000;
    until.tv_nsec += (long)(ms % 1000) * 1000000L;
    if (until.tv_nsec >= 1000000000L) {
        until.tv_sec++;
        until.tv_nsec -= 1000000000L;
    }
    (void)pthread_cond_timedwait(&wake, &lock, &until);
}

/* ---- called by the USB library's thread ---- */

/* Pads another program held when they were plugged in: asked for again. */
enum { RETRY_MS = 2000, RETRY_MAX = 30 };
static struct { int tries; usbd_device_instance_t where; enum pad_kind kind; } held[MAX_PADS];
static long long retry_at;

static int same_device(const usbd_device_instance_t *a, const usbd_device_instance_t *b)
{
    return a->path == b->path && a->devno == b->devno;
}

/* With the lock held. EOK also when there is nothing to do. */
static int claim(struct usbd_connection *connection, usbd_device_instance_t *instance,
                 enum pad_kind kind, int quiet)
{
    struct usbd_device *device = NULL;
    struct slot *s = NULL;
    int i, status;

    for (i = 0; i < MAX_PADS; i++) {
        if (slot[i].use != FREE && !slot[i].gone && same_device(&slot[i].where, instance))
            return EOK;                 /* another interface of a pad we have */
        if (slot[i].use == FREE && s == NULL)
            s = &slot[i];
    }
    if (s == NULL || stopping)
        return EOK;
    status = usbd_attach(connection, instance, 0, &device);
    if (status == EOK && device != NULL) {
        memset(s, 0, sizeof(*s));
        s->use = ATTACHED;
        s->where = *instance;
        s->device = device;
        s->pad.kind = kind;
        pthread_cond_broadcast(&wake);
    }
    if (status == EOK || !quiet)
        say("pad_attach=%s kind:%s id:%04x:%04x iface:%u errno:%d", status == EOK ? "ok" : "failed",
            pad_kind_name(kind), (unsigned)instance->ident.vendor, (unsigned)instance->ident.device,
            (unsigned)instance->iface, status);
    return status;
}

static void on_insertion(struct usbd_connection *connection, usbd_device_instance_t *instance)
{
    enum pad_kind kind = pad_kind_of(instance->ident.vendor, instance->ident.device,
                                     instance->ident.dclass, instance->ident.subclass,
                                     instance->ident.protocol);
    int i;

    if (kind == PAD_NONE || (kind == PAD_XONE && instance->iface != 0))
        return;
    pthread_mutex_lock(&lock);
    if (claim(connection, instance, kind, 0) == EBUSY) {
        if (kind != PAD_HID)
            in_use = 1;
        for (i = 0; i < MAX_PADS && held[i].tries > 0; i++)
            ;
        if (i < MAX_PADS) {
            held[i].tries = RETRY_MAX;
            held[i].where = *instance;
            held[i].kind = kind;
            retry_at = now_us() + RETRY_MS * 1000LL;
        }
    }
    pthread_mutex_unlock(&lock);
}

static void claim_held(struct usbd_connection *connection)      /* lock held */
{
    int i;

    if (connection == NULL || now_us() < retry_at)
        return;
    retry_at = now_us() + RETRY_MS * 1000LL;
    for (i = 0; i < MAX_PADS; i++)
        if (held[i].tries > 0) {
            held[i].tries--;
            if (claim(connection, &held[i].where, held[i].kind, 1) != EBUSY) {
                held[i].tries = 0;
                in_use = 0;
            }
        }
}

static void on_removal(struct usbd_connection *connection, usbd_device_instance_t *instance)
{
    int i;

    (void)connection;
    pthread_mutex_lock(&lock);
    for (i = 0; i < MAX_PADS; i++) {
        if (slot[i].use != FREE && same_device(&slot[i].where, instance))
            slot[i].gone = 1;
        if (held[i].tries > 0 && same_device(&held[i].where, instance))
            held[i].tries = 0;
    }
    in_use = 0;
    pthread_cond_broadcast(&wake);
    pthread_mutex_unlock(&lock);
}

static int read_again(struct slot *s);

static void on_report(struct usbd_urb *urb, struct usbd_pipe *pipe, void *handle)
{
    struct slot *s = handle;
    struct pad_state before, now = { 0 };
    _Uint32t status = 0, length = 0;
    int changed = 0, arrived = 0, mask = 0, n = (int)(s - slot);
    enum pad_kind kind;

    (void)pipe;
    pthread_mutex_lock(&lock);
    s->reading = 0;
    kind = s->pad.kind;
    if (s->use != READY || s->gone || stopping) {
        pthread_cond_broadcast(&wake);
        pthread_mutex_unlock(&lock);
        return;
    }
    (void)usbd_urb_status(urb, &status, &length);
    if (length > REPORT_MAX)
        length = 0;
    if (length > 0) {
        before = s->pad.state;
        s->errors = 0;
        s->reports++;
        if (pad_parse(&s->pad, s->buf_in, length)) {
            changed = memcmp(&before, &s->pad.state, sizeof(before)) != 0;
            if (!s->announced)
                s->announced = arrived = 1;
        }
        if (s->reply_len == 0)
            s->reply_len = pad_reply(&s->pad, s->buf_in, length, s->reply);
        if (s->reply_len > 0)
            pthread_cond_broadcast(&wake);
        now = s->pad.state;
        mask = mask_locked();
    } else {
        s->errors++;
    }
    if (length == 0 || read_again(s) != 0)
        pthread_cond_broadcast(&wake);  /* the worker mends the pipe */
    pthread_mutex_unlock(&lock);
    if (arrived)
        say("pad=ready slot:%d kind:%s", n, pad_kind_name(kind));
    if (changed || arrived)
        pads_changed(n, mask, arrived, kind, &now);
}

static void on_sent(struct usbd_urb *urb, struct usbd_pipe *pipe, void *handle)
{
    struct slot *s = handle;

    (void)urb;
    (void)pipe;
    pthread_mutex_lock(&lock);
    s->writing = 0;
    pthread_cond_broadcast(&wake);
    pthread_mutex_unlock(&lock);
}

/* ---- the worker ---- */

static int read_again(struct slot *s)   /* with the lock held */
{
    memset(s->buf_in, 0, REPORT_MAX);
    if (usbd_setup_interrupt(s->urb_in, URB_DIR_IN | URB_SHORT_XFER_OK, s->buf_in,
                             REPORT_MAX) != EOK)
        return -1;
    s->reading = 1;
    if (usbd_io(s->urb_in, s->in, on_report, s, USBD_TIME_INFINITY) == EOK)
        return 0;
    s->reading = 0;
    return -1;
}

static int write_packet(struct slot *s, const uint8_t *data, size_t len)    /* lock held */
{
    memcpy(s->buf_out, data, len);
    if (usbd_setup_interrupt(s->urb_out, URB_DIR_OUT, s->buf_out, (_Uint32t)len) != EOK)
        return -1;
    s->writing = 1;
    if (usbd_io(s->urb_out, s->out, on_sent, s, 1000) == EOK)
        return 0;
    s->writing = 0;
    return -1;
}

static int open_pipe(struct slot *s, usbd_descriptors_t *endpoint, struct usbd_pipe **pipe)
{
    int status = usbd_open_pipe(s->device, endpoint, pipe);

    if (status != EOK) {
        int a = usbd_select_config(s->device, (_Uint8t)s->where.config);
        int b = usbd_select_interface(s->device, (_Uint8t)s->where.iface,
                                      (_Uint8t)s->where.alternate);

        status = usbd_open_pipe(s->device, endpoint, pipe);
        say("pad_pipe=retried config:%d interface:%d open:%d", a, b, status);
    }
    return status == EOK ? 0 : -1;
}

/* Is this HID device a gamepad, and where are its buttons? */
static int learn_hid(struct slot *s, struct usbd_desc_node *interface)
{
    static uint8_t desc[DESCRIPTOR_MAX];
    struct usbd_desc_node *node = NULL;
    const uint8_t *hid = (const uint8_t *)usbd_parse_descriptors(s->device, interface,
                                                                 USB_DESC_HID, 0, &node);
    unsigned len = hid != NULL && hid[0] >= 9 ? hid[7] | (unsigned)hid[8] << 8 : 512;
    uint8_t *dma;
    int status;

    if (len > DESCRIPTOR_MAX)
        len = DESCRIPTOR_MAX;
    dma = usbd_alloc(len);
    if (dma == NULL)
        return -1;
    memset(dma, 0, len);
    status = usbd_descriptor(s->device, 0, USB_DESC_REPORT,
                             USB_DIRECTION_HOST | USB_TYPE_STANDARD | USB_RECIPIENT_INTERFACE, 0,
                             (_Uint16t)s->where.iface, dma, len);
    memcpy(desc, dma, len);
    usbd_free(dma);
    if (status != EOK || pad_hid_map(desc, len, &s->pad.hid) != 0) {
        say("pad_hid=not_a_gamepad status:%d bytes:%u", status, len);
        return -1;
    }
    say("pad_hid=gamepad buttons:%u", s->pad.hid.buttons);
    return 0;
}

static int prepare(struct slot *s)      /* without the lock: control transfers wait */
{
    struct usbd_desc_node *interface = NULL, *node;
    usbd_endpoint_descriptor_t *ep;
    int i;

    if (usbd_interface_descriptor(s->device, (_Uint8t)s->where.config, (_Uint8t)s->where.iface,
                                  (_Uint8t)s->where.alternate, &interface) == NULL) {
        say("pad_setup=no_interface");
        return -1;
    }
    if (s->pad.kind == PAD_HID && learn_hid(s, interface) != 0)
        return -1;
    for (i = 0; i < 8; i++) {
        ep = (usbd_endpoint_descriptor_t *)usbd_parse_descriptors(s->device, interface,
                                                                  USB_DESC_ENDPOINT, i, &node);
        if (ep == NULL)
            break;
        if ((ep->bmAttributes & 3) != 3)
            continue;
        if ((ep->bEndpointAddress & 0x80) != 0 && s->in == NULL &&
            open_pipe(s, (usbd_descriptors_t *)ep, &s->in) != 0)
            return -1;
        if ((ep->bEndpointAddress & 0x80) == 0 && s->out == NULL &&
            open_pipe(s, (usbd_descriptors_t *)ep, &s->out) != 0)
            s->out = NULL;              /* no rumble, but it plays */
    }
    s->urb_in = usbd_alloc_urb(NULL);
    s->buf_in = usbd_alloc(REPORT_MAX);
    if (s->out != NULL) {
        s->urb_out = usbd_alloc_urb(NULL);
        s->buf_out = usbd_alloc(REPORT_MAX);
    }
    if (s->in == NULL || s->urb_in == NULL || s->buf_in == NULL ||
        (s->out != NULL && (s->urb_out == NULL || s->buf_out == NULL))) {
        say("pad_setup=failed in:%d out:%d", s->in != NULL, s->out != NULL);
        return -1;
    }
    return 0;
}

static void let_go(struct slot *s)      /* called with the lock, returns with it */
{
    int n = (int)(s - slot), tries, told = s->announced, mask;
    struct pad_state none = { 0 };

    s->gone = 1;
    s->announced = 0;
    s->use = ATTACHED;
    mask = mask_locked();
    if (s->in != NULL || s->out != NULL) {
        pthread_mutex_unlock(&lock);
        if (s->in != NULL)
            usbd_abort_pipe(s->in);
        if (s->out != NULL)
            usbd_abort_pipe(s->out);
        pthread_mutex_lock(&lock);
        for (tries = 0; tries < 20 && (s->reading || s->writing); tries++)
            wait_ms(25);
    }
    pthread_mutex_unlock(&lock);
    if (s->in != NULL)
        usbd_close_pipe(s->in);
    if (s->out != NULL)
        usbd_close_pipe(s->out);
    if (s->urb_in != NULL)
        usbd_free_urb(s->urb_in);
    if (s->urb_out != NULL)
        usbd_free_urb(s->urb_out);
    if (s->buf_in != NULL)
        usbd_free(s->buf_in);
    if (s->buf_out != NULL)
        usbd_free(s->buf_out);
    if (s->device != NULL)
        usbd_detach(s->device);
    if (told) {
        say("pad=gone slot:%d", n);
        pads_changed(n, mask, -1, PAD_NONE, &none);
    }
    pthread_mutex_lock(&lock);
    memset(s, 0, sizeof(*s));
}

/* Something to send? One packet at a time for each pad. */
static void send_next(struct slot *s)
{
    uint8_t out[64];
    size_t n;

    if (s->out == NULL || s->writing)
        return;
    if (s->hello_step >= 0) {
        if (now_us() < s->hello_at)
            return;
        n = pad_hello(&s->pad, s->hello_step, (int)(s - slot), out);
        s->hello_step = n > 0 ? s->hello_step + 1 : -1;
        s->hello_at = now_us() + HELLO_GAP_MS * 1000;
        if (n > 0)
            (void)write_packet(s, out, n);
    } else if (s->reply_len > 0) {
        (void)write_packet(s, s->reply, s->reply_len);
        s->reply_len = 0;
    } else if (s->rumble) {
        s->rumble = 0;
        n = pad_rumble_packet(&s->pad, s->low, s->high, out);
        if (n > 0)
            (void)write_packet(s, out, n);
    }
}

static void serve(struct slot *s)       /* lock held */
{
    if (s->use == FREE)
        return;
    if (s->gone || stopping) {
        let_go(s);
    } else if (s->use == ATTACHED) {
        int ok;

        pthread_mutex_unlock(&lock);
        ok = prepare(s) == 0;
        pthread_mutex_lock(&lock);
        if (ok)
            s->use = READY;
        if (!ok || s->gone || read_again(s) != 0)
            let_go(s);
    } else if (!s->reading) {
        /* A failed read: mend the pipe, and give up after ten in a row. */
        if (s->errors > 10) {
            let_go(s);
            return;
        }
        pthread_mutex_unlock(&lock);
        sleep_ms(20);
        (void)usbd_reset_pipe(s->in);
        pthread_mutex_lock(&lock);
        if (!s->gone && read_again(s) != 0)
            s->errors++;
    }
    if (s->use == READY)
        send_next(s);
}

static void *work(void *unused)
{
    usbd_device_ident_t any = { USBD_CONNECT_WILDCARD, USBD_CONNECT_WILDCARD,
                                USBD_CONNECT_WILDCARD, USBD_CONNECT_WILDCARD,
                                USBD_CONNECT_WILDCARD };
    usbd_funcs_t funcs = { _USBDI_NFUNCS, on_insertion, on_removal, NULL };
    struct usbd_connection *connection = NULL;
    long long renew = 0;
    int i, busy, last = -1;

    (void)unused;
    if (usb_load() != 0)
        return NULL;                    /* no gamepads, and nothing else missing */
    pthread_mutex_lock(&lock);
    for (;;) {
        claim_held(connection);
        for (i = 0; i < MAX_PADS; i++)
            serve(&slot[i]);
        for (i = busy = 0; i < MAX_PADS; i++)
            busy |= slot[i].use != FREE;
        if (stopping && !busy)
            break;
        if (busy)
            renew = now_us() + ML_PAD_RENEW_S * 1000000LL;
        if (!busy && !stopping && now_us() >= renew) {
            usbd_connect_parm_t parameters;
            int status;

            pthread_mutex_unlock(&lock);
            if (connection != NULL)
                usbd_disconnect(connection);
            connection = NULL;
            memset(held, 0, sizeof(held));  /* the new connection announces them again */
            memset(&parameters, 0, sizeof(parameters));
            parameters.vusb = USB_VERSION;
            parameters.vusbd = USBD_VERSION;
            parameters.ident = &any;
            parameters.funcs = &funcs;
            parameters.connect_wait = 5;
            parameters.evtprio = EVENT_PRIORITY;
            status = usbd_connect(&parameters, &connection);
            if (status != EOK)
                connection = NULL;
            if (status != last)
                say("pad_usb=%s errno:%d", status == EOK ? "listening" : "unavailable", status);
            last = status;
            pthread_mutex_lock(&lock);
            connected = status == EOK;
            renew = now_us() + ML_PAD_RENEW_S * 1000000LL;
            continue;
        }
        wait_ms(busy ? 50 : 500);
    }
    connected = 0;
    pthread_mutex_unlock(&lock);
    if (connection != NULL)
        usbd_disconnect(connection);
    return NULL;
}

void pads_run(int on)
{
    static int ready;

    if (!ready) {
        pthread_condattr_t attr;

        pthread_condattr_init(&attr);
        (void)pthread_condattr_setclock(&attr, CLOCK_MONOTONIC);
        pthread_cond_init(&wake, &attr);
        pthread_condattr_destroy(&attr);
        ready = 1;
    }
    if (on && !running) {
        stopping = in_use = 0;
        running = pthread_create(&worker, NULL, work, NULL) == 0;
        if (running)
            say("pads=on");
    } else if (!on && running) {
        pthread_mutex_lock(&lock);
        stopping = 1;
        pthread_cond_broadcast(&wake);
        pthread_mutex_unlock(&lock);
        pthread_join(worker, NULL);
        running = 0;
        say("pads=off");
    }
}

void pads_rumble(int n, uint16_t low, uint16_t high)
{
    if (n < 0 || n >= MAX_PADS)
        return;
    pthread_mutex_lock(&lock);
    if (slot[n].use == READY) {
        slot[n].low = low;
        slot[n].high = high;
        slot[n].rumble = 1;
        pthread_cond_broadcast(&wake);
    }
    pthread_mutex_unlock(&lock);
}

void pads_announce(void)
{
    struct pad_state state[MAX_PADS];
    enum pad_kind kind[MAX_PADS];
    int i, mask;

    pthread_mutex_lock(&lock);
    mask = mask_locked();
    for (i = 0; i < MAX_PADS; i++) {
        state[i] = slot[i].pad.state;
        kind[i] = slot[i].pad.kind;
    }
    pthread_mutex_unlock(&lock);
    for (i = 0; i < MAX_PADS; i++)
        if (mask >> i & 1)
            pads_changed(i, mask, 1, kind[i], &state[i]);
}

void pads_json(struct buf *out)
{
    int i, first = 1;

    pthread_mutex_lock(&lock);
    (void)buf_printf(out, "\"usb\":%d,\"pad_in_use\":%d,\"pads\":[", connected, in_use);
    for (i = 0; i < MAX_PADS; i++) {
        const struct pad_state *s = &slot[i].pad.state;

        if (slot[i].use != READY)
            continue;
        (void)buf_printf(out, "%s{\"n\":%d,\"name\":\"%s\",\"live\":%d,\"b\":%lu,\"lt\":%d,"
                         "\"rt\":%d,\"lx\":%d,\"ly\":%d,\"rx\":%d,\"ry\":%d,\"reports\":%lu}",
                         first ? "" : ",", i + 1, pad_kind_name(slot[i].pad.kind),
                         slot[i].announced, (unsigned long)s->buttons, s->lt, s->rt, s->lx, s->ly,
                         s->rx, s->ry, slot[i].reports);
        first = 0;
    }
    (void)buf_printf(out, "]");
    pthread_mutex_unlock(&lock);
}
