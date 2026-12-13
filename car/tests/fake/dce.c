/* SPDX-License-Identifier: GPL-3.0-or-later
 * The car's libdce.so.1 and libmemmgr.so.1, for a PC. It checks what video.c
 * hands over the way the real ones need it (after SyncPlay's
 * tests/fake-libdce.c), and really decodes, with FFmpeg, into padded buffers
 * at a TILER stride, the visible picture at 32,24 as on the car.
 * FAKE_DCE_FATAL=n: every n-th picture is a fatal error.
 * FAKE_DCE_MS=n: each picture takes n ms.
 * Built with FAKE_PATTERN (for the emulated QNX) it draws instead of decoding. */
#include "dce_api.h"

#ifndef FAKE_PATTERN
#include <libavcodec/avcodec.h>
#endif
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { STRIDE = 4096, PITCH = 896, ROWS = 576, X0 = 32, Y0 = 24, BLOCKS = 32, MAGIC = 0x44434521 };

struct header { uint32_t magic; int size, region, pad; };
struct block {
    uint32_t format;
    struct { uint16_t width, height; } area;
    uint32_t stride;
    void *ptr;
    uint32_t reserved;
};
static struct { uint8_t *base; int luma; } tiled[BLOCKS];
static int live, calls, previous, engine, codec_open;
#ifndef FAKE_PATTERN
static AVCodecContext *ctx;
static AVFrame *frame;
static AVPacket *packet;
#endif

static void bad(const char *what)
{
    fprintf(stderr, "fake_dce=ABUSE %s\n", what);
    abort();
}

static void *get(int size, int region)
{
    struct header *h = size > 0 ? calloc(1, sizeof(*h) + (size_t)size) : NULL;

    if (h == NULL)
        return NULL;
    h->magic = MAGIC;
    h->size = size;
    h->region = region;
    __sync_fetch_and_add(&live, 1);
    return h + 1;
}

static struct header *head(void *p)
{
    struct header *h = p != NULL ? (struct header *)p - 1 : NULL;

    if (h == NULL || h->magic != MAGIC)
        bad("pointer not from the codec's allocator");
    return h;
}

static void put(void *p)
{
    struct header *h = head(p);

    h->magic = 0;
    live--;
    free(h);
}

void *dce_alloc(int size) { return get(size, DCE_MEM_SHARED); }
void dce_free(void *p) { put(p); }
void memplugin_free(void *p) { put(p); }
void *memplugin_alloc(int size, int height, int region, int align, int flags)
{
    (void)align;
    return height == 1 && flags == DCE_CORE_IPU ? get(size, region) : NULL;
}

void *MemMgr_Alloc(struct block *b, int count)
{
    int i;

    if (count != 2 || b[0].format != 1 || b[1].format != 2 || b[0].area.width != PITCH ||
        b[1].area.width != PITCH / 2 || b[0].stride != 0 || b[1].stride != 0)
        return NULL;
    for (i = 0; i < BLOCKS && tiled[i].base != NULL; i++)
        ;
    if (i == BLOCKS)
        return NULL;
    tiled[i].luma = STRIDE * b[0].area.height;
    tiled[i].base = calloc(1, (size_t)tiled[i].luma * 3 / 2);
    b[0].ptr = tiled[i].base;
    b[1].ptr = tiled[i].base + tiled[i].luma;
    live++;
    return tiled[i].base;
}

/* Two libraries in the car; possibly two copies of this one here. */
int fake_find(const void *p)            /* 1 luma, 2 chroma */
{
    int i;

    for (i = 0; i < BLOCKS; i++)
        if (tiled[i].base != NULL && (p == tiled[i].base || p == tiled[i].base + tiled[i].luma))
            return p == tiled[i].base ? 1 : 2;
    return 0;
}

static int find(const void *p)
{
    static int (*ask)(const void *);

    if (ask == NULL)
        *(void **)&ask = dlsym(dlopen("libmemmgr.so.1", RTLD_NOW), "fake_find");
    return ask(p);
}

int MemMgr_Free(void *p)
{
    int i;

    for (i = 0; i < BLOCKS; i++)
        if (p != NULL && tiled[i].base == p) {
            free(tiled[i].base);
            tiled[i].base = NULL;
            live--;
            return 0;
        }
    bad("MemMgr_Free of something else");
    return -1;
}

uint32_t MemMgr_GetStride(void *p) { return find(p) ? STRIDE : 0; }

Engine_Handle Engine_open(char *name, void *attrs, Engine_Error *ec)
{
    (void)attrs;
    *ec = 0;
    if (strcmp(name, "ivahd_vidsvr") != 0 || engine)
        return NULL;
    engine = 1;
    return &engine;
}

void Engine_close(Engine_Handle e)
{
    if (e != &engine)
        bad("unknown engine");
    engine = 0;
    fprintf(stderr, "fake_dce=closed live:%d codec:%d calls:%d\n", live, codec_open, calls);
}

VIDDEC3_Handle VIDDEC3_create(Engine_Handle e, char *name, IVIDDEC3_Params *p)
{
#ifndef FAKE_PATTERN
    const AVCodec *c = avcodec_find_decoder(AV_CODEC_ID_H264);
#else
    const char *c = name;
#endif

    head(p);
    if (e != &engine || strcmp(name, "ivahd_h264dec") != 0 || p->size != (int)sizeof(*p) ||
        p->maxWidth != 800 || p->maxHeight != 480 || c == NULL)
        return NULL;
#ifndef FAKE_PATTERN
    ctx = avcodec_alloc_context3(c);
    ctx->flags |= AV_CODEC_FLAG_LOW_DELAY;
    ctx->thread_count = 1;
    if (avcodec_open2(ctx, c, NULL) != 0)
        return NULL;
    frame = av_frame_alloc();
    packet = av_packet_alloc();
#endif
    codec_open = 1;
    previous = 0;
    return &codec_open;
}

void VIDDEC3_delete(VIDDEC3_Handle c)
{
    if (c != &codec_open)
        bad("unknown codec");
#ifndef FAKE_PATTERN
    av_packet_free(&packet);
    av_frame_free(&frame);
    avcodec_free_context(&ctx);
#endif
    codec_open = 0;
}

XDAS_Int32 VIDDEC3_control(VIDDEC3_Handle c, XDAS_Int32 id, IVIDDEC3_DynamicParams *dyn,
                           IVIDDEC3_Status *st)
{
    head(dyn);
    head(st);
    if (c != &codec_open || dyn->size != (int)sizeof(*dyn) || st->size != (int)sizeof(*st))
        return IVIDDEC3_EFAIL;
    if (id == XDM_GETBUFINFO) {
        memset(&st->bufInfo, 0, sizeof(st->bufInfo));
        st->bufInfo.minOutBufSize[0].tileMem.width = PITCH;
        st->bufInfo.minOutBufSize[0].tileMem.height = ROWS;
        st->bufInfo.minOutBufSize[1].tileMem.width = PITCH;
        st->bufInfo.minOutBufSize[1].tileMem.height = ROWS / 2;
    }
    return IVIDDEC3_EOK;
}

XDAS_Int32 VIDDEC3_process(VIDDEC3_Handle c, XDM2_BufDesc *in, XDM2_BufDesc *out,
                           IVIDDEC3_InArgs *ia, IVIDDEC3_OutArgs *oa)
{
    const char *fatal = getenv("FAKE_DCE_FATAL"), *ms = getenv("FAKE_DCE_MS");
    const uint8_t *bits = (const uint8_t *)in->descs[0].buf;
    uint8_t *luma = (uint8_t *)out->descs[0].buf, *chroma = (uint8_t *)out->descs[1].buf;
    IVIDEO2_BufDesc *d;
    int x, y, width = 800, height = 480;

    head(in);
    head(out);
    head(ia);
    head(oa);
    if (c != &codec_open || in->numBufs != 1 || out->numBufs != 2 || ia->inputID < 1 ||
        ia->inputID == previous || ia->size != (int)sizeof(*ia) || oa->size != (int)sizeof(*oa) ||
        find(luma) != 1 || find(chroma) != 2 || ia->numBytes > head(in->descs[0].buf)->size ||
        in->descs[0].memType != XDM_MEMTYPE_TILEDPAGE || out->descs[0].memType != XDM_MEMTYPE_TILED8 ||
        out->descs[1].memType != XDM_MEMTYPE_TILED16)
    {
        fprintf(stderr, "fake_dce=args in:%d out:%d id:%d/%d size:%d/%d %d/%d luma:%d chroma:%d bytes:%d/%d mem:%d %d %d\n",
                (int)in->numBufs, (int)out->numBufs, (int)ia->inputID, previous, (int)ia->size, (int)sizeof(*ia),
                (int)oa->size, (int)sizeof(*oa), find(luma), find(chroma), (int)ia->numBytes,
                head(in->descs[0].buf)->size, (int)in->descs[0].memType, (int)out->descs[0].memType,
                (int)out->descs[1].memType);
        bad("process arguments");
    }
    if (memcmp(bits, "\0\0\0\1", 4) != 0 || (bits[4] & 31) != 9)
        bad("frame without delimiter");
    if (ms != NULL)
        usleep((useconds_t)atoi(ms) * 1000);
    calls++;
    if (fatal != NULL && calls % atoi(fatal) == 0) {
        oa->extendedError = 1 << XDM_FATALERROR;
        return IVIDDEC3_EFAIL;
    }
#ifndef FAKE_PATTERN
    packet->data = (uint8_t *)bits;
    packet->size = ia->numBytes;
    if (avcodec_send_packet(ctx, packet) != 0 || avcodec_receive_frame(ctx, frame) != 0) {
        oa->extendedError = 1 << XDM_CORRUPTEDDATA;
        oa->freeBufID[0] = ia->inputID;
        return IVIDDEC3_EFAIL;
    }
    if (frame->width > 800 || frame->height > 480)
        bad("picture size");
    for (y = 0; y < ROWS; y++)
        memset(luma + y * STRIDE, 16, PITCH);
    width = frame->width;
    height = frame->height;
    for (y = 0; y < height; y++)
        memcpy(luma + (Y0 + y) * STRIDE + X0, frame->data[0] + y * frame->linesize[0], (size_t)width);
    for (y = 0; y < height / 2; y++)
        for (x = 0; x < width / 2; x++) {
            chroma[(Y0 / 2 + y) * STRIDE + X0 + 2 * x] = frame->data[1][y * frame->linesize[1] + x];
            chroma[(Y0 / 2 + y) * STRIDE + X0 + 2 * x + 1] =
                frame->data[2][y * frame->linesize[2] + x];
        }
#else
    for (y = 0; y < 480; y++)
        for (x = 0; x < 800; x++)
            luma[(Y0 + y) * STRIDE + X0 + x] = (uint8_t)(x + y * 3 + calls);
    for (y = 0; y < 240; y++)
        for (x = 0; x < 800; x++)
            chroma[(Y0 / 2 + y) * STRIDE + X0 + x] = (uint8_t)(x * 5 + y);
#endif
    oa->bytesConsumed = ia->numBytes;
    oa->outputID[0] = ia->inputID;
    oa->freeBufID[0] = previous;
    previous = ia->inputID;
    d = &oa->displayBufs.bufDesc[0];
    d->activeFrameRegion.topLeft.x = X0;
    d->activeFrameRegion.topLeft.y = Y0;
    d->activeFrameRegion.bottomRight.x = X0 + width;
    d->activeFrameRegion.bottomRight.y = Y0 + height;
    return IVIDDEC3_EOK;
}
