/* SPDX-License-Identifier: GPL-3.0-or-later
 * QNX's USB server, for a PC. Orders come from the pipe named by FAKE_USB:
 *   plug <path> <vendor> <product> <class> <sub> <proto> [report descriptor]
 *   send <path> <bytes>      unplug <path>      stall <path>      busy
 * (numbers and bytes in hex). One thread delivers every event, as on the car.
 * Wrong use (freeing what is in flight, letting a device go with open pipes)
 * aborts. What is sent to a pad goes to stderr. */
#include <sys/usbdi.h>

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { DEVICES = 8 };
struct usbd_urb { uint8_t *buf; uint32_t flags, want, got; int busy, ok;
                  void (*done)(struct usbd_urb *, struct usbd_pipe *, void *); void *arg; };
struct usbd_pipe { struct usbd_device *dev; int in; struct usbd_urb *urb; };
struct usbd_device { int used, attached, gone, pipes; usbd_device_instance_t where;
                     uint8_t report[1024], hid[9]; size_t report_len; struct usbd_pipe *in; };
struct usbd_connection { usbd_funcs_t funcs; int open; };

static struct usbd_device dev[DEVICES];
static struct usbd_connection con;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_t reader;
static int busy_next, started, urbs, bufs;
static usbd_endpoint_descriptor_t ep[2] = { { 7, 5, 0x81, 3, { 64, 0 }, 4 }, { 7, 5, 0x02, 3, { 64, 0 }, 4 } };
static struct usbd_urb *sent[64];
static struct usbd_pipe *sent_pipe[64];
static int sent_n;

static void bad(const char *what)
{
    fprintf(stderr, "fake_usb=ABUSE %s\n", what);
    abort();
}

static struct usbd_device *at(int path)
{
    int i;

    for (i = 0; i < DEVICES; i++)
        if (dev[i].used && !dev[i].gone && dev[i].where.path == path)
            return &dev[i];
    return NULL;
}

static void finish(struct usbd_pipe *p, const uint8_t *data, uint32_t n, int ok)
{
    struct usbd_urb *u = NULL;

    pthread_mutex_lock(&lock);
    if (p != NULL && p->urb != NULL) {
        u = p->urb;
        p->urb = NULL;
        if (n > u->want)
            n = u->want;
        if (n > 0)
            memcpy(u->buf, data, n);
        u->got = n;
        u->ok = ok;
        u->busy = 0;
    }
    pthread_mutex_unlock(&lock);
    if (u != NULL)
        u->done(u, p, u->arg);
}

static size_t bytes(const char *t, uint8_t *out, size_t max)
{
    size_t n = 0;
    unsigned v;
    int used;

    while (n < max && sscanf(t, " %2x%n", &v, &used) == 1) {
        out[n++] = (uint8_t)v;
        t += used;
    }
    return n;
}

static void order(char *line)
{
    unsigned path, v, p, c, s, r;
    int used = 0, i;
    uint8_t data[64];
    struct usbd_device *d;

    if (sscanf(line, "plug %u %x %x %x %x %x%n", &path, &v, &p, &c, &s, &r, &used) == 6) {
        for (i = 0; i < DEVICES && dev[i].used; i++)
            ;
        if (i == DEVICES || at((int)path) != NULL)      /* one device per socket */
            return;
        d = &dev[i];
        memset(d, 0, sizeof(*d));
        d->used = 1;
        d->where.path = (uint8_t)path;
        d->where.devno = (uint8_t)(i + 1);
        d->where.config = 1;
        d->where.ident = (usbd_device_ident_t){ v, p, c, s, r };
        d->report_len = bytes(line + used, d->report, sizeof(d->report));
        d->hid[0] = 9;
        d->hid[7] = (uint8_t)d->report_len;
        d->hid[8] = (uint8_t)(d->report_len >> 8);
        if (con.open)
            con.funcs.insertion(&con, &d->where);
    } else if (sscanf(line, "send %u%n", &path, &used) == 1) {
        if ((d = at((int)path)) != NULL)
            finish(d->in, data, (uint32_t)bytes(line + used, data, sizeof(data)), 1);
    } else if (sscanf(line, "stall %u", &path) == 1) {
        if ((d = at((int)path)) != NULL)
            finish(d->in, NULL, 0, 0);
    } else if (sscanf(line, "unplug %u", &path) == 1) {
        if ((d = at((int)path)) != NULL) {
            usbd_device_instance_t where = d->where;

            d->gone = 1;
            finish(d->in, NULL, 0, 0);
            con.funcs.removal(&con, &where);
            if (!d->attached)
                d->used = 0;
        }
    } else if (strncmp(line, "busy", 4) == 0) {
        busy_next = 1;
    }
}

static void flush_sent(void)            /* OUT transfers complete in this thread too */
{
    struct usbd_urb *u;
    struct usbd_pipe *p;

    for (;;) {
        pthread_mutex_lock(&lock);
        u = sent_n > 0 ? sent[0] : NULL;
        p = sent_pipe[0];
        if (u != NULL) {
            sent_n--;
            memmove(sent, sent + 1, (size_t)sent_n * sizeof(sent[0]));
            memmove(sent_pipe, sent_pipe + 1, (size_t)sent_n * sizeof(sent_pipe[0]));
            u->busy = 0;
            u->ok = 1;
        }
        pthread_mutex_unlock(&lock);
        if (u == NULL)
            return;
        u->done(u, p, u->arg);
    }
}

#include <fcntl.h>
#include <poll.h>
static void *events(void *unused)
{
    const char *name = getenv("FAKE_USB");
    static char line[4096];
    int n = 0, i, fd = name != NULL ? open(name, O_RDWR | O_NONBLOCK) : -1;

    (void)unused;
    for (;;) {
        struct pollfd p = { fd, POLLIN, 0 };

        flush_sent();
        if (con.open == 2) {            /* just connected: announce what is there */
            con.open = 1;
            for (i = 0; i < DEVICES; i++)
                if (dev[i].used && !dev[i].gone && !dev[i].attached)
                    con.funcs.insertion(&con, &dev[i].where);
        }
        if (poll(&p, fd >= 0 ? 1 : 0, 2) <= 0)
            continue;
        while (n < (int)sizeof(line) - 1 && read(fd, line + n, 1) == 1) {
            if (line[n] == '\n') {
                line[n] = '\0';
                order(line);
                n = 0;
                flush_sent();
            } else {
                n++;
            }
        }
    }
    return NULL;
}

int usbd_connect(usbd_connect_parm_t *p, struct usbd_connection **c)
{
    if (p->evtprio == 0 || p->funcs->nentries != 3)
        bad("event priority");
    if (getenv("FAKE_USB") == NULL)
        return ENOENT;
    con.funcs = *p->funcs;
    con.open = 2;
    if (!started)
        pthread_create(&reader, NULL, events, NULL);
    started = 1;
    *c = &con;
    return EOK;
}

int usbd_disconnect(struct usbd_connection *c)
{
    int i;

    for (i = 0; i < DEVICES; i++)
        if (dev[i].attached)
            bad("disconnect with a device attached");
    c->open = 0;
    fprintf(stderr, "fake_usb=disconnected urbs:%d buffers:%d\n", urbs, bufs);
    return EOK;
}

int usbd_attach(struct usbd_connection *c, usbd_device_instance_t *w, size_t extra, struct usbd_device **d)
{
    int i;

    (void)c;
    (void)extra;
    if (busy_next) {
        busy_next = 0;
        return EBUSY;
    }
    for (i = 0; i < DEVICES; i++)
        if (dev[i].used && dev[i].where.devno == w->devno) {
            dev[i].attached = 1;
            *d = &dev[i];
            return EOK;
        }
    return ENODEV;
}

int usbd_detach(struct usbd_device *d)
{
    if (!d->attached || d->pipes != 0)
        bad("detach with pipes open");
    d->attached = 0;
    if (d->gone)
        d->used = 0;
    return EOK;
}

int usbd_select_config(struct usbd_device *d, _Uint8t c) { (void)d; (void)c; return EOK; }
int usbd_select_interface(struct usbd_device *d, _Uint8t i, _Uint8t a) { (void)d; (void)i; (void)a; return EOK; }

int usbd_open_pipe(struct usbd_device *d, usbd_descriptors_t *e, struct usbd_pipe **p)
{
    *p = calloc(1, sizeof(**p));
    (*p)->dev = d;
    (*p)->in = e->endpoint.bEndpointAddress >> 7;
    d->pipes++;
    if ((*p)->in)
        d->in = *p;
    return EOK;
}

int usbd_close_pipe(struct usbd_pipe *p)
{
    if (p->urb != NULL)
        bad("close with a transfer in flight");
    if (p->in)
        p->dev->in = NULL;
    p->dev->pipes--;
    free(p);
    return EOK;
}

int usbd_abort_pipe(struct usbd_pipe *p)
{
    finish(p, NULL, 0, 0);
    return EOK;
}

int usbd_reset_pipe(struct usbd_pipe *p) { (void)p; return EOK; }
struct usbd_urb *usbd_alloc_urb(struct usbd_urb *l) { (void)l; urbs++; return calloc(1, sizeof(struct usbd_urb)); }
struct usbd_urb *usbd_free_urb(struct usbd_urb *u)
{
    if (u->busy)
        bad("free of a busy URB");
    urbs--;
    free(u);
    return NULL;
}
void *usbd_alloc(size_t n) { bufs++; return malloc(n); }
void usbd_free(void *p) { bufs--; free(p); }

int usbd_descriptor(struct usbd_device *d, int set, _Uint8t type, _Uint16t rtype, _Uint8t index,
                    _Uint16t lang, _Uint8t *out, size_t n)
{
    (void)index;
    (void)lang;
    if (set || type != USB_DESC_REPORT || rtype != 0x81)
        bad("descriptor request");
    memcpy(out, d->report, n < d->report_len ? n : d->report_len);
    return EOK;
}

int usbd_setup_interrupt(struct usbd_urb *u, _Uint32t flags, void *buf, _Uint32t n)
{
    if (u->busy)
        bad("setup of a busy URB");
    u->flags = flags;
    u->buf = buf;
    u->want = n;
    u->got = 0;
    return EOK;
}

int usbd_io(struct usbd_urb *u, struct usbd_pipe *p,
            void (*done)(struct usbd_urb *, struct usbd_pipe *, void *), void *arg, _Uint32t timeout)
{
    uint32_t i;

    (void)timeout;
    if (p->dev->gone)
        return ENODEV;
    if (p->in != ((u->flags & URB_DIR_IN) != 0) || u->busy)
        bad("transfer on the wrong pipe");
    pthread_mutex_lock(&lock);
    u->busy = 1;
    u->done = done;
    u->arg = arg;
    if (p->in) {
        p->urb = u;
    } else {
        fprintf(stderr, "fake_usb=out %u:", p->dev->where.path);
        for (i = 0; i < u->want && i < 16; i++)
            fprintf(stderr, " %02x", u->buf[i]);
        fprintf(stderr, " (%u)\n", u->want);
        sent[sent_n] = u;
        sent_pipe[sent_n++] = p;
    }
    pthread_mutex_unlock(&lock);
    return EOK;
}

int usbd_urb_status(struct usbd_urb *u, _Uint32t *status, _Uint32t *n)
{
    *status = u->ok ? 0x01000000 : 0x02000000;
    *n = u->got;
    return u->ok ? EOK : EIO;
}

usbd_interface_descriptor_t *usbd_interface_descriptor(struct usbd_device *d, _Uint8t c, _Uint8t i, _Uint8t a,
                                                       struct usbd_desc_node **node)
{
    static usbd_interface_descriptor_t it = { 9 };

    (void)c; (void)i; (void)a;
    *node = (struct usbd_desc_node *)d;
    return &it;
}

usbd_descriptors_t *usbd_parse_descriptors(struct usbd_device *d, struct usbd_desc_node *n, _Uint8t type,
                                           int index, struct usbd_desc_node **node)
{
    (void)n;
    (void)node;
    if (type == USB_DESC_HID)
        return (usbd_descriptors_t *)(void *)d->hid;
    return type == USB_DESC_ENDPOINT && index < 2 ? (usbd_descriptors_t *)(void *)&ep[index] : NULL;
}
