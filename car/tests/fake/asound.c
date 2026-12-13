/* SPDX-License-Identifier: GPL-3.0-or-later
 * The car's libasound.so.2, for a PC: plays in real time into a file
 * (FAKE_SOUND_FILE), complains when used in the wrong order. */
#ifdef __QNXNTO__
#include <sys/asoundlib.h>
#define ml_fake_pcm snd_pcm
#else
#include "asound_api.h"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

struct ml_fake_pcm { int params, prepared, underrun; long long full_until; FILE *f; long bytes; int underruns; };

static long long now(void)
{
    struct timespec t;

    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000000LL + t.tv_nsec / 1000;
}

int snd_pcm_open(snd_pcm_t **h, int card, int device, int mode)
{
    const char *file = getenv("FAKE_SOUND_FILE");

    if (getenv("FAKE_SOUND_REFUSE") != NULL || card != 1 || device != 1 ||
        mode != SND_PCM_OPEN_PLAYBACK)
        return -16;
    *h = calloc(1, sizeof(**h));
    (*h)->f = file != NULL ? fopen(file, "ab") : NULL;
    return 0;
}

int snd_pcm_close(snd_pcm_t *p)
{
    fprintf(stderr, "fake_sound=closed bytes:%ld underruns:%d\n", p->bytes, p->underruns);
    if (p->f != NULL)
        fclose(p->f);
    free(p);
    return 0;
}

int snd_pcm_plugin_params(snd_pcm_t *p, snd_pcm_channel_params_t *c)
{
    p->params = c->format.rate == 48000 && c->format.voices == 2 && c->format.interleave &&
                c->format.format == SND_PCM_SFMT_S16_LE && c->mode == SND_PCM_MODE_BLOCK;
    if (!p->params)
        fprintf(stderr, "fake_sound=refused rate:%d voices:%d interleave:%d format:%d mode:%d size:%d\n",
                (int)c->format.rate, (int)c->format.voices, (int)c->format.interleave,
                (int)c->format.format, (int)c->mode, (int)sizeof(*c));
    return p->params ? 0 : -22;
}

int snd_pcm_plugin_prepare(snd_pcm_t *p, int channel)
{
    p->prepared = p->params && channel == SND_PCM_CHANNEL_PLAYBACK;
    p->full_until = 0;
    return p->prepared ? 0 : -22;
}

int snd_pcm_plugin_flush(snd_pcm_t *p, int channel) { (void)p; (void)channel; return 1; }

int snd_pcm_plugin_status(snd_pcm_t *p, snd_pcm_channel_status_t *s)
{
    s->status = p->prepared ? SND_PCM_STATUS_READY : SND_PCM_STATUS_UNDERRUN;
    return 0;
}

ssize_t snd_pcm_plugin_write(snd_pcm_t *p, const void *data, size_t n)
{
    long long t = now(), length = (long long)n * 1000000 / (48000 * 4);

    if (!p->prepared)
        return -1;
    if (p->full_until != 0 && t > p->full_until) {  /* ran dry */
        p->prepared = 0;
        p->underruns++;
        return 0;
    }
    if (p->full_until == 0)
        p->full_until = t;
    p->full_until += length;
    if (p->full_until - t > 4 * length) {           /* four fragments of buffer: wait for room */
        long long us = p->full_until - t - 4 * length;
        struct timespec w = { us / 1000000, us % 1000000 * 1000 };

        nanosleep(&w, NULL);
    }
    if (p->f != NULL)
        fwrite(data, 1, n, p->f);
    p->bytes += (long)n;
    return (ssize_t)n;
}
