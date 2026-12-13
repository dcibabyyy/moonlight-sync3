/* SPDX-License-Identifier: GPL-3.0-or-later
 * The picture: the car's hardware H.264 decoder (TI DCE) into a QNX Screen
 * window above SYNC. The sequence of calls is the one SyncPlay's player
 * proved on a 2016 Edge (diagnostics/dce-test.c, GPL-3.0-or-later).
 *
 * Moonlight's thread decodes every frame, since later ones depend on it. A
 * second thread copies only the newest finished picture to the window: a
 * picture that comes late replaces the one that is waiting, so the delay
 * never grows. */
#include "app.h"
#include "dce_api.h"
#include "screen_api.h"

#include <dlfcn.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef __QNXNTO__
#include <arm/cpu.h>
#include <sys/syspage.h>
#endif

#ifndef ML_DCE_LIBRARY
#define ML_DCE_LIBRARY "libdce.so.1"
#define ML_MEMMGR_LIBRARY "libmemmgr.so.1"
#define ML_SCREEN_LIBRARY "libscreen.so.1"
#endif

enum {
    POOL = 12, INPUT_MAX = 1024 * 1024, PACE = 128,
    BY_CODEC = 1, BY_SCREEN = 2         /* who still needs a picture */
};

void copy_row_neon(uint8_t *to, const uint8_t *from, int n);

/* TI's MemMgr block (memmgr.h, BSD): 20 bytes on the car. */
struct tiler_block {
    uint32_t format;                    /* 1: 8 bit, 2: 16 bit */
    struct { uint16_t width, height; } area;
    uint32_t stride;
    void *ptr;
    uint32_t reserved;
};
#if defined(__arm__)
typedef char tiler_block_is_20_bytes[sizeof(struct tiler_block) == 20 ? 1 : -1];
#endif

static struct dce_api dce;
static struct {
    void *(*alloc)(struct tiler_block *blocks, int count);
    int (*free)(void *ptr);
    uint32_t (*stride)(void *ptr);
} mm;
static struct screen_api scr;

static struct {
    Engine_Handle engine;
    VIDDEC3_Handle codec;
    IVIDDEC3_Params *params;
    IVIDDEC3_DynamicParams *dyn;
    IVIDDEC3_Status *status;
    XDM2_BufDesc *in_bufs, *out_bufs;
    IVIDDEC3_InArgs *in_args;
    IVIDDEC3_OutArgs *out_args;
    uint8_t *input;
    XDM2_BufSize tile[2];
    long pitch[2];
    struct { uint8_t *plane[2]; int held, x, y; } pic[POOL];
    int wait_idr, fatal;
} dec;

static struct {
    screen_context_t ctx;
    screen_window_t win;
    screen_buffer_t buf[2];
    uint8_t *ptr[2];
    int stride, offset[3], next, visible, wanted;
    int w, h, cut_x, cut_y;             /* its size, and where it starts in a bigger picture */
} win;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;    /* pic[].held, mailbox, stats, win */
static pthread_cond_t ready = PTHREAD_COND_INITIALIZER;
static pthread_t shower;
static int opened, quitting, waiting = -1;
static struct video_stats stats;
static int pace[PACE], pace_n;
static long long last_post;

static int load(const char *library, const char *const *names, void **const *slots, unsigned count,
                char *err, size_t n)
{
    void *lib = dlopen(library, RTLD_NOW | RTLD_LOCAL);
    unsigned i;

    if (lib == NULL) {
        const char *why = dlerror();

        say("library=unavailable name:%s reason:%s", library, why != NULL ? why : "?");
        snprintf(err, n, "The car's %s is missing.", library);
        return -1;
    }
    for (i = 0; i < count; i++) {
        *slots[i] = dlsym(lib, names[i]);
        if (*slots[i] == NULL) {
            say("symbol=missing name:%s", names[i]);
            snprintf(err, n, "The car's %s is different from the one expected.", library);
            return -1;
        }
    }
    return 0;
}

static int load_all(char *err, size_t n)
{
    static const char *const dce_names[] = {
        "Engine_open", "Engine_close", "VIDDEC3_create", "VIDDEC3_control", "VIDDEC3_process",
        "VIDDEC3_delete", "dce_alloc", "dce_free", "memplugin_alloc", "memplugin_free"
    };
    static void **const dce_slots[] = {
        (void **)&dce.Engine_open, (void **)&dce.Engine_close, (void **)&dce.VIDDEC3_create,
        (void **)&dce.VIDDEC3_control, (void **)&dce.VIDDEC3_process,
        (void **)&dce.VIDDEC3_delete, (void **)&dce.dce_alloc, (void **)&dce.dce_free,
        (void **)&dce.memplugin_alloc, (void **)&dce.memplugin_free
    };
    static const char *const mm_names[] = { "MemMgr_Alloc", "MemMgr_Free", "MemMgr_GetStride" };
    static void **const mm_slots[] = {
        (void **)&mm.alloc, (void **)&mm.free, (void **)&mm.stride
    };
    static const char *const scr_names[] = {
        "screen_create_context", "screen_destroy_context", "screen_create_window",
        "screen_destroy_window", "screen_set_window_property_iv", "screen_set_window_property_cv",
        "screen_get_window_property_pv", "screen_create_window_buffers",
        "screen_get_buffer_property_pv", "screen_get_buffer_property_iv", "screen_post_window",
        "screen_flush_context"
    };
    static void **const scr_slots[] = {
        (void **)&scr.create_context, (void **)&scr.destroy_context, (void **)&scr.create_window,
        (void **)&scr.destroy_window, (void **)&scr.set_window_property_iv,
        (void **)&scr.set_window_property_cv, (void **)&scr.get_window_property_pv,
        (void **)&scr.create_window_buffers, (void **)&scr.get_buffer_property_pv,
        (void **)&scr.get_buffer_property_iv, (void **)&scr.post_window,
        (void **)&scr.flush_context
    };
    static int done;

    if (done)
        return 0;
    if (load(ML_DCE_LIBRARY, dce_names, dce_slots, 10, err, n) != 0 ||
        load(ML_MEMMGR_LIBRARY, mm_names, mm_slots, 3, err, n) != 0 ||
        load(ML_SCREEN_LIBRARY, scr_names, scr_slots, 12, err, n) != 0)
        return -1;
    done = 1;
    return 0;
}

/* ---- decoder ---- */

static void codec_close(void)
{
    Engine_Handle engine = dec.engine;
    int i;

    if (dec.codec != NULL)
        dce.VIDDEC3_delete(dec.codec);
    for (i = 0; i < POOL; i++)
        if (dec.pic[i].plane[0] != NULL)
            mm.free(dec.pic[i].plane[0]);
    if (dec.input != NULL)
        dce.memplugin_free(dec.input);
    if (dec.params != NULL)
        dce.dce_free(dec.params);
    if (dec.dyn != NULL)
        dce.dce_free(dec.dyn);
    if (dec.status != NULL)
        dce.dce_free(dec.status);
    if (dec.in_bufs != NULL)
        dce.dce_free(dec.in_bufs);
    if (dec.out_bufs != NULL)
        dce.dce_free(dec.out_bufs);
    if (dec.in_args != NULL)
        dce.dce_free(dec.in_args);
    if (dec.out_args != NULL)
        dce.dce_free(dec.out_args);
    memset(&dec, 0, sizeof(dec));
    if (engine != NULL)
        dce.Engine_close(engine);
}

static const char *codec_make(void)     /* NULL when ready, else the step that failed */
{
    const XDM1_AlgBufInfo *info;
    Engine_Error ec = 0;
    int i;

    dec.engine = dce.Engine_open("ivahd_vidsvr", NULL, &ec);
    if (dec.engine == NULL)
        return "engine";
    dec.params = dce.dce_alloc(sizeof(*dec.params));
    dec.dyn = dce.dce_alloc(sizeof(*dec.dyn));
    dec.status = dce.dce_alloc(sizeof(*dec.status));
    dec.in_bufs = dce.dce_alloc(sizeof(*dec.in_bufs));
    dec.out_bufs = dce.dce_alloc(sizeof(*dec.out_bufs));
    dec.in_args = dce.dce_alloc(sizeof(*dec.in_args));
    dec.out_args = dce.dce_alloc(sizeof(*dec.out_args));
    if (dec.params == NULL || dec.dyn == NULL || dec.status == NULL || dec.in_bufs == NULL ||
        dec.out_bufs == NULL || dec.in_args == NULL || dec.out_args == NULL)
        return "memory";
    memset(dec.params, 0, sizeof(*dec.params));
    dec.params->size = sizeof(*dec.params);
    dec.params->maxWidth = ML_WIDTH;
    dec.params->maxHeight = ML_HEIGHT;
    dec.params->maxFrameRate = 30000;
    dec.params->maxBitRate = 10000000;
    dec.params->dataEndianness = XDM_BYTE;
    dec.params->forceChromaFormat = XDM_YUV_420SP;
    dec.params->operatingMode = IVIDEO_DECODE_ONLY;
    dec.params->displayDelay = IVIDDEC3_DECODE_ORDER;
    dec.params->inputDataMode = IVIDEO_ENTIREFRAME;
    dec.params->outputDataMode = IVIDEO_ENTIREFRAME;
    dec.params->errorInfoMode = IVIDEO_ERRORINFO_OFF;
    dec.params->displayBufsMode = IVIDDEC3_DISPLAYBUFS_EMBEDDED;
    for (i = 0; i < IVIDEO_MAX_NUM_METADATA_PLANES; i++)
        dec.params->metadataType[i] = IVIDEO_METADATAPLANE_NONE;
    dec.codec = dce.VIDDEC3_create(dec.engine, "ivahd_h264dec", dec.params);
    if (dec.codec == NULL)
        return "codec";
    memset(dec.dyn, 0, sizeof(*dec.dyn));
    dec.dyn->size = sizeof(*dec.dyn);
    dec.dyn->decodeHeader = XDM_DECODE_AU;
    dec.dyn->frameSkipMode = IVIDEO_NO_SKIP;
    dec.dyn->newFrameFlag = XDAS_TRUE;
    dec.dyn->lateAcquireArg = -1;
    memset(dec.status, 0, sizeof(*dec.status));
    dec.status->size = sizeof(*dec.status);
    if (dce.VIDDEC3_control(dec.codec, XDM_SETPARAMS, dec.dyn, dec.status) != IVIDDEC3_EOK)
        return "setparams";
    if (dce.VIDDEC3_control(dec.codec, XDM_GETBUFINFO, dec.dyn, dec.status) != IVIDDEC3_EOK)
        return "bufinfo";
    info = &dec.status->bufInfo;
    for (i = 0; i < 2; i++) {
        dec.tile[i] = info->minOutBufSize[i];
        if (dec.tile[i].tileMem.width < ML_WIDTH || dec.tile[i].tileMem.width > 4096 ||
            dec.tile[i].tileMem.height < ML_HEIGHT / (i + 1) || dec.tile[i].tileMem.height > 4096)
            return "bufinfo_values";
    }
    dec.input = dce.memplugin_alloc(INPUT_MAX, 1, DCE_MEM_TILER_1D, 0, DCE_CORE_IPU);
    if (dec.input == NULL)
        return "input_memory";
    for (i = 0; i < POOL; i++) {
        struct tiler_block b[2];

        memset(b, 0, sizeof(b));
        b[0].format = 1;
        b[0].area.width = (uint16_t)dec.tile[0].tileMem.width;
        b[0].area.height = (uint16_t)dec.tile[0].tileMem.height;
        b[1].format = 2;
        b[1].area.width = (uint16_t)(dec.tile[1].tileMem.width / 2);
        b[1].area.height = (uint16_t)dec.tile[1].tileMem.height;
        dec.pic[i].plane[0] = mm.alloc(b, 2);
        dec.pic[i].plane[1] = dec.pic[i].plane[0] != NULL ? b[1].ptr : NULL;
        if (dec.pic[i].plane[1] == NULL)
            return "picture_memory";
    }
    dec.pitch[0] = (long)mm.stride(dec.pic[0].plane[0]);
    dec.pitch[1] = (long)mm.stride(dec.pic[0].plane[1]);
    if (dec.pitch[0] < dec.tile[0].tileMem.width || dec.pitch[1] < dec.tile[1].tileMem.width)
        return "stride";
    dec.wait_idr = 1;
    return NULL;
}

static int codec_open(void)
{
    long long t = now_us();
    const char *failed = codec_make();

    say("decoder=%s step:%s ms:%d stride:%ld/%ld", failed == NULL ? "ready" : "failed",
        failed == NULL ? "all" : failed, (int)((now_us() - t) / 1000), dec.pitch[0], dec.pitch[1]);
    if (failed != NULL)
        codec_close();
    return failed == NULL ? 0 : -1;
}

/* ---- window ---- */

static void place(int full)
{
    /* Until the owner has seen the reverse camera come up over the full
     * screen, the picture stays below SYNC's title bar, as SyncPlay's did. */
    int size[2] = { win.w, win.h };
    int pos[2] = { full ? 0 : ML_SMALL_X, full ? 0 : ML_SMALL_Y };

    (void)scr.set_window_property_iv(win.win, SCREEN_PROPERTY_POSITION, pos);
    (void)scr.set_window_property_iv(win.win, SCREEN_PROPERTY_SIZE, size);
}

static void window_close(void)
{
    if (win.win != NULL)
        scr.destroy_window(win.win);
    if (win.ctx != NULL)
        scr.destroy_context(win.ctx);
    memset(&win, 0, sizeof(win));
}

static int window_open(int full)
{
    static const char id[] = "moonlight";
    int usage = SCREEN_USAGE_WRITE | SCREEN_USAGE_NATIVE, format = SCREEN_FORMAT_NV12;
    int size[2] = { win.w, win.h }, zorder = 0x7fffffff, none = SCREEN_TRANSPARENCY_NONE;
    int interval = 1, never = SCREEN_SENSITIVITY_NEVER, hidden = 0, i;
    struct { const char *name; int property; const int *value; } step[] = {
        { "usage", SCREEN_PROPERTY_USAGE, &usage },
        { "format", SCREEN_PROPERTY_FORMAT, &format },
        { "buffer_size", SCREEN_PROPERTY_BUFFER_SIZE, size },
        { "size", SCREEN_PROPERTY_SIZE, size },
        { "zorder", SCREEN_PROPERTY_ZORDER, &zorder },
        { "transparency", SCREEN_PROPERTY_TRANSPARENCY, &none },
        { "swap_interval", SCREEN_PROPERTY_SWAP_INTERVAL, &interval },
        { "sensitivity", SCREEN_PROPERTY_SENSITIVITY, &never },  /* touches reach the app below */
        { "visible", SCREEN_PROPERTY_VISIBLE, &hidden }
    };
    const char *failed = NULL;

    if (scr.create_context(&win.ctx, SCREEN_WINDOW_MANAGER_CONTEXT) != 0) {
        win.ctx = NULL;
        failed = "context";
    } else if (scr.create_window(&win.win, win.ctx) != 0) {
        win.win = NULL;
        failed = "window";
    }
    for (i = 0; failed == NULL && i < (int)(sizeof(step) / sizeof(step[0])); i++)
        if (scr.set_window_property_iv(win.win, step[i].property, step[i].value) != 0)
            failed = step[i].name;
    if (failed == NULL) {
        place(full);
        (void)scr.set_window_property_cv(win.win, SCREEN_PROPERTY_ID_STRING, (int)sizeof(id) - 1,
                                         id);
        if (scr.create_window_buffers(win.win, 2) != 0 ||
            scr.get_window_property_pv(win.win, SCREEN_PROPERTY_RENDER_BUFFERS,
                                       (void **)win.buf) != 0)
            failed = "buffers";
    }
    for (i = 0; i < 2 && failed == NULL; i++) {
        void *p = NULL;

        if (win.buf[i] == NULL ||
            scr.get_buffer_property_pv(win.buf[i], SCREEN_PROPERTY_POINTER, &p) != 0 ||
            scr.get_buffer_property_iv(win.buf[i], SCREEN_PROPERTY_STRIDE, &win.stride) != 0 ||
            scr.get_buffer_property_iv(win.buf[i], SCREEN_PROPERTY_PLANAR_OFFSETS, win.offset) != 0)
            failed = "buffer_properties";
        win.ptr[i] = p;
        if (failed == NULL && win.offset[1] == 0)
            win.offset[1] = win.stride * win.h;
        if (failed == NULL && (p == NULL || win.stride < win.w || win.stride > 16384 ||
                               win.offset[0] < 0 ||
                               win.offset[1] < win.offset[0] + win.stride * win.h))
            failed = "buffer_values";
    }
    say("window=%s step:%s stride:%d offset:%d errno:%d", failed == NULL ? "ready" : "failed",
        failed == NULL ? "all" : failed, win.stride, win.offset[1], failed == NULL ? 0 : errno);
    if (failed != NULL)
        window_close();
    return failed == NULL ? 0 : -1;
}

static void window_apply(void)          /* lock held */
{
    /* Nothing to see before the first picture. */
    int on = win.wanted && stats.shown > 0;

    if (win.win == NULL || on == win.visible)
        return;
    (void)scr.set_window_property_iv(win.win, SCREEN_PROPERTY_VISIBLE, &on);
    (void)scr.flush_context(win.ctx, 0);
    win.visible = on;
    say("window=%s", on ? "shown" : "hidden");
}

void video_show(int on)
{
    pthread_mutex_lock(&lock);
    win.wanted = on;
    window_apply();
    if (on)
        pthread_cond_broadcast(&ready);
    pthread_mutex_unlock(&lock);
}

static void copy_rows(uint8_t *to, long to_pitch, const uint8_t *from, long from_pitch, int rows)
{
    for (; rows > 0; rows--, to += to_pitch, from += from_pitch)
        if (stats.neon)
            copy_row_neon(to, from, win.w);
        else
            memcpy(to, from, (size_t)win.w);
}

static void average(int *value, long long sample)
{
    *value = *value == 0 ? (int)sample : (int)((*value * 15LL + sample) / 16);
}

static void *show_pictures(void *unused)
{
    const int dirty[4] = { 0, 0, win.w, win.h };

    (void)unused;
    pthread_mutex_lock(&lock);
    for (;;) {
        uint8_t *to;
        long long t0, t1, t2;
        int id, b, rc;

        while (!quitting && (waiting < 0 || (!win.wanted && stats.shown > 0)))
            pthread_cond_wait(&ready, &lock);
        if (quitting)
            break;
        id = waiting;
        waiting = -1;
        b = win.next;
        to = win.ptr[b];
        pthread_mutex_unlock(&lock);
        t0 = now_us();
        copy_rows(to + win.offset[0], win.stride,
                  dec.pic[id].plane[0] + dec.pic[id].y * dec.pitch[0] + dec.pic[id].x,
                  dec.pitch[0], win.h);
        copy_rows(to + win.offset[1], win.stride,
                  dec.pic[id].plane[1] + dec.pic[id].y / 2 * dec.pitch[1] + dec.pic[id].x,
                  dec.pitch[1], win.h / 2);
        t1 = now_us();
        rc = scr.post_window(win.win, win.buf[b], 1, dirty, 0);
        t2 = now_us();
        pthread_mutex_lock(&lock);
        dec.pic[id].held &= ~BY_SCREEN;
        if (rc != 0) {
            if (stats.errors++ == 0)
                say("post=failed errno:%d", errno);
            continue;
        }
        win.next ^= 1;
        if (stats.shown++ == 0)
            say("picture=first copy_us:%d post_us:%d", (int)(t1 - t0), (int)(t2 - t1));
        average(&stats.copy_us, t1 - t0);
        average(&stats.post_us, t2 - t1);
        if (last_post != 0 && win.visible)
            pace[pace_n++ % PACE] = (int)((t2 - last_post) / 1000);
        last_post = t2;
        window_apply();
    }
    pthread_mutex_unlock(&lock);
    return NULL;
}

/* ---- what Moonlight calls ---- */

int video_open(int width, int height, int fps, int full, char *err, size_t n)
{
    int w = full ? ML_WIDTH : ML_SMALL_W, h = full ? ML_HEIGHT : ML_SMALL_H;

    /* The test video is always 800x480: the small window shows its middle. */
    if ((width != w || height != h) && (width != ML_WIDTH || height != ML_HEIGHT)) {
        snprintf(err, n, "The PC sends %dx%d instead of %dx%d.", width, height, w, h);
        return -1;
    }
    if (opened)
        video_close();
    memset(&stats, 0, sizeof(stats));
#ifdef __QNXNTO__
    stats.neon = (SYSPAGE_ENTRY(cpuinfo)->flags & ARM_CPU_FLAG_NEON) != 0;
#endif
    pace_n = 0;
    last_post = 0;
    waiting = -1;
    quitting = 0;
    if (load_all(err, n) != 0)
        return -1;
    if (codec_open() != 0) {
        snprintf(err, n, "The car's video decoder did not start.");
        return -1;
    }
    win.w = w;
    win.h = h;
    win.cut_x = (width - w) / 2 & ~1;
    win.cut_y = (height - h) / 2 & ~1;
    if (window_open(full) != 0) {
        codec_close();
        snprintf(err, n, "The picture could not be put on the screen.");
        return -1;
    }
    stats.window = 1;
    if (pthread_create(&shower, NULL, show_pictures, NULL) != 0) {
        window_close();
        codec_close();
        snprintf(err, n, "The car is out of memory.");
        return -1;
    }
    opened = 1;
    say("video=open %dx%d in:%dx%d fps:%d neon:%d full:%d", width, height, w, h, fps, stats.neon, full);
    return 0;
}

void video_close(void)
{
    struct video_stats s;

    if (!opened)
        return;
    video_get_stats(&s);
    video_show(0);
    pthread_mutex_lock(&lock);
    quitting = 1;
    pthread_cond_broadcast(&ready);
    pthread_mutex_unlock(&lock);
    pthread_join(shower, NULL);
    pthread_mutex_lock(&lock);
    window_close();
    pthread_mutex_unlock(&lock);
    codec_close();
    opened = 0;
    say("video=closed received:%u decoded:%u shown:%u skipped:%u errors:%u decode_us:%d copy_us:%d "
        "post_us:%d pace_p95_ms:%d", s.received, s.decoded, s.shown, s.skipped, s.errors,
        s.decode_us, s.copy_us, s.post_us, s.pace_p95_ms);
}

/* After repeated failures: a new codec, with the pictures still on their way
 * to the screen finished first. */
static int codec_restart(void)
{
    int i, busy;

    pthread_mutex_lock(&lock);
    if (waiting >= 0)
        dec.pic[waiting].held &= ~BY_SCREEN;
    waiting = -1;
    do {
        for (i = busy = 0; i < POOL; i++)
            busy |= dec.pic[i].held & BY_SCREEN;
        if (busy) {
            pthread_mutex_unlock(&lock);
            sleep_ms(5);
            pthread_mutex_lock(&lock);
        }
    } while (busy);
    pthread_mutex_unlock(&lock);
    say("decoder=restart");
    codec_close();
    return codec_open();
}

int video_decode(const uint8_t *const *part, const int *len, int parts, int idr)
{
    static const uint8_t delimiter[6] = { 0, 0, 0, 1, 9, 0xf0 };
    const IVIDEO2_BufDesc *d;
    XDAS_Int32 rc;
    long long t;
    size_t at;
    int i, id = -1, out;

    if (!opened)
        return 0;
    pthread_mutex_lock(&lock);
    stats.received++;
    pthread_mutex_unlock(&lock);
    if (dec.codec == NULL && codec_restart() != 0) {
        sleep_ms(200);
        return -1;
    }
    if (dec.wait_idr && !idr)
        return -1;
    /* One frame in one piece, beginning with a delimiter like every stream
     * this decoder has been seen to play. */
    at = 0;
    if (parts > 0 && !(len[0] > 4 && (part[0][2] == 1 ? part[0][3] : part[0][4]) % 32 == 9)) {
        memcpy(dec.input, delimiter, sizeof(delimiter));
        at = sizeof(delimiter);
    }
    for (i = 0; i < parts; i++) {
        if (at + (size_t)len[i] > INPUT_MAX) {
            say("frame=too_big");
            dec.wait_idr = 1;
            return -1;
        }
        memcpy(dec.input + at, part[i], (size_t)len[i]);
        at += (size_t)len[i];
    }
    pthread_mutex_lock(&lock);
    for (i = 0; i < POOL && id < 0; i++)
        if (dec.pic[i].held == 0)
            id = i;
    if (id >= 0)
        dec.pic[id].held = BY_CODEC;
    pthread_mutex_unlock(&lock);
    if (id < 0) {
        say("pool=full");
        (void)codec_restart();
        return -1;
    }
    memset(dec.in_bufs, 0, sizeof(*dec.in_bufs));
    dec.in_bufs->numBufs = 1;
    dec.in_bufs->descs[0].buf = (XDAS_Int8 *)dec.input;
    dec.in_bufs->descs[0].memType = XDM_MEMTYPE_TILEDPAGE;
    dec.in_bufs->descs[0].bufSize.bytes = (XDAS_Int32)at;
    memset(dec.out_bufs, 0, sizeof(*dec.out_bufs));
    dec.out_bufs->numBufs = 2;
    for (i = 0; i < 2; i++) {
        dec.out_bufs->descs[i].buf = (XDAS_Int8 *)dec.pic[id].plane[i];
        dec.out_bufs->descs[i].memType = i == 0 ? XDM_MEMTYPE_TILED8 : XDM_MEMTYPE_TILED16;
        dec.out_bufs->descs[i].bufSize = dec.tile[i];
    }
    memset(dec.in_args, 0, sizeof(*dec.in_args));
    dec.in_args->size = sizeof(*dec.in_args);
    dec.in_args->numBytes = (XDAS_Int32)at;
    dec.in_args->inputID = id + 1;
    memset(dec.out_args, 0, sizeof(*dec.out_args));
    dec.out_args->size = sizeof(*dec.out_args);
    t = now_us();
    rc = dce.VIDDEC3_process(dec.codec, dec.in_bufs, dec.out_bufs, dec.in_args, dec.out_args);
    t = now_us() - t;
    if (XDM_ISFATALERROR(dec.out_args->extendedError) || rc < -1) {
        pthread_mutex_lock(&lock);
        stats.errors++;
        pthread_mutex_unlock(&lock);
        if (dec.fatal < 5)
            say("decode=fatal rc:%d ext:0x%x bytes:%u", (int)rc,
                (unsigned)dec.out_args->extendedError, (unsigned)at);
        dec.fatal++;
        /* Who owns this picture is unknown now: only a new codec frees it. */
        dec.wait_idr = 1;
        if (dec.fatal % 3 == 0)
            (void)codec_restart();
        return -1;
    }
    dec.wait_idr = 0;
    out = (int)dec.out_args->outputID[0];
    d = &dec.out_args->displayBufs.bufDesc[0];
    pthread_mutex_lock(&lock);
    stats.decoded++;
    if (rc != IVIDDEC3_EOK || dec.out_args->extendedError != 0)
        if (stats.errors++ < 5)
            say("decode=flawed rc:%d ext:0x%x", (int)rc, (unsigned)dec.out_args->extendedError);
    average(&stats.decode_us, t);
    for (i = 0; i < IVIDEO2_MAX_IO_BUFFERS && dec.out_args->freeBufID[i] != 0; i++)
        if (dec.out_args->freeBufID[i] >= 1 && dec.out_args->freeBufID[i] <= POOL)
            dec.pic[dec.out_args->freeBufID[i] - 1].held &= ~BY_CODEC;
    if (out >= 1 && out <= POOL) {
        int x = d->activeFrameRegion.topLeft.x, y = d->activeFrameRegion.topLeft.y;

        if (stats.decoded == 1)
            say("layout=at:%d,%d to:%d,%d", x, y, (int)d->activeFrameRegion.bottomRight.x,
                (int)d->activeFrameRegion.bottomRight.y);
        x += win.cut_x;
        y += win.cut_y;
        if (x < 0 || y < 0 || x + win.w > dec.pitch[0] || x + win.w > dec.pitch[1] ||
            y + win.h > dec.tile[0].tileMem.height ||
            y / 2 + win.h / 2 > dec.tile[1].tileMem.height) {
            stats.errors++;
        } else {
            if (waiting >= 0) {
                dec.pic[waiting].held &= ~BY_SCREEN;
                stats.skipped++;
            }
            waiting = out - 1;
            dec.pic[waiting].x = x;
            dec.pic[waiting].y = y;
            dec.pic[waiting].held |= BY_SCREEN;
            pthread_cond_signal(&ready);
        }
    }
    pthread_mutex_unlock(&lock);
    return 0;
}

static int by_value(const void *a, const void *b)
{
    return *(const int *)a - *(const int *)b;
}

void video_get_stats(struct video_stats *s)
{
    int sorted[PACE], n;

    pthread_mutex_lock(&lock);
    *s = stats;
    n = pace_n < PACE ? pace_n : PACE;
    memcpy(sorted, pace, (size_t)n * sizeof(int));
    s->window = win.visible;
    pthread_mutex_unlock(&lock);
    qsort(sorted, (size_t)n, sizeof(int), by_value);
    s->pace_p95_ms = n > 0 ? sorted[(n * 95 + 99) / 100 - 1] : 0;
}
