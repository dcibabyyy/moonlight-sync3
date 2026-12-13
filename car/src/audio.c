/* SPDX-License-Identifier: GPL-3.0-or-later
 * Sound: Opus from the PC, played on card 1 device 1 of the car (the only
 * one heard on the test car, and only while a SYNC source is selected).
 *
 * SYNC plays our sound only when something is selected as source. FMods'
 * srcvirtutility pretends a USB player is there; it is attached for the
 * stream and always detached afterwards, also by the boot script if this
 * program dies. */
#include "app.h"

#include <dlfcn.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <opus_multistream.h>

#ifdef __QNXNTO__
#include <sys/asoundlib.h>
#else
#include "asound_api.h"
#endif

#ifndef ML_ASOUND_LIBRARY
#define ML_ASOUND_LIBRARY "libasound.so.2"
#endif

enum {
    RATE = 48000, CARD = 1, DEVICE = 1,
    FRAG = 1024,                        /* frames: 21 ms */
    RING = RATE / 2,                    /* 500 ms */
    PREFILL = RATE * 60 / 1000,
    TOO_LATE = RATE * 160 / 1000        /* more waiting than this: cut back to PREFILL */
};

static struct {
    int (*open)(snd_pcm_t **, int, int, int);
    int (*close)(snd_pcm_t *);
    int (*params)(snd_pcm_t *, snd_pcm_channel_params_t *);
    int (*status)(snd_pcm_t *, snd_pcm_channel_status_t *);
    int (*prepare)(snd_pcm_t *, int);
    int (*flush)(snd_pcm_t *, int);
    ssize_t (*write)(snd_pcm_t *, const void *, size_t);
} snd;

static OpusMSDecoder *opus;
static int frame_max, opus_channels;
static int16_t ring[RING * 2];
static unsigned head, count;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t more;
static pthread_t writer;
static int playing, quitting, cond_ready, open_rc;
static struct audio_stats stats;

static int load(void)
{
    static const char *const names[] = {
        "snd_pcm_open", "snd_pcm_close", "snd_pcm_plugin_params", "snd_pcm_plugin_status",
        "snd_pcm_plugin_prepare", "snd_pcm_plugin_flush", "snd_pcm_plugin_write"
    };
    static void **const slots[] = {
        (void **)&snd.open, (void **)&snd.close, (void **)&snd.params, (void **)&snd.status,
        (void **)&snd.prepare, (void **)&snd.flush, (void **)&snd.write
    };
    static int done;
    void *lib;
    unsigned i;

    if (done)
        return done > 0 ? 0 : -1;
    done = -1;
    lib = dlopen(ML_ASOUND_LIBRARY, RTLD_NOW | RTLD_LOCAL);
    if (lib == NULL) {
        say("sound=no_library");
        return -1;
    }
    for (i = 0; i < sizeof(names) / sizeof(names[0]); i++)
        if ((*slots[i] = dlsym(lib, names[i])) == NULL) {
            say("sound=no_symbol name:%s", names[i]);
            return -1;
        }
    done = 1;
    return 0;
}

static snd_pcm_t *device_open(void)
{
    snd_pcm_channel_params_t p;
    snd_pcm_t *pcm = NULL;
    int rc = snd.open(&pcm, CARD, DEVICE, SND_PCM_OPEN_PLAYBACK);

    if (rc == 0 && pcm != NULL) {
        memset(&p, 0, sizeof(p));
        p.channel = SND_PCM_CHANNEL_PLAYBACK;
        p.mode = SND_PCM_MODE_BLOCK;
        p.start_mode = SND_PCM_START_DATA;
        p.stop_mode = SND_PCM_STOP_STOP;
        p.format.interleave = 1;
        p.format.format = SND_PCM_SFMT_S16_LE;
        p.format.rate = RATE;
        p.format.voices = 2;
        p.buf.block.frag_size = FRAG * 4;
        p.buf.block.frags_min = 1;
        p.buf.block.frags_max = 4;
        rc = snd.params(pcm, &p);
        if (rc >= 0)
            rc = snd.prepare(pcm, SND_PCM_CHANNEL_PLAYBACK);
        if (rc < 0) {
            snd.close(pcm);
            pcm = NULL;
        }
    } else {
        pcm = NULL;
    }
    if (pcm == NULL && open_rc != rc)
        say("sound=refused card:%d device:%d rc:%d", CARD, DEVICE, rc);
    open_rc = pcm != NULL ? 0 : rc != 0 ? rc : -1;
    return pcm;
}

static int wait_more(int ms)            /* lock held; -1 when the time is over */
{
    struct timespec until;

    clock_gettime(CLOCK_MONOTONIC, &until);
    until.tv_nsec += ms * 1000000L;
    until.tv_sec += until.tv_nsec / 1000000000L;
    until.tv_nsec %= 1000000000L;
    return pthread_cond_timedwait(&more, &lock, &until) == ETIMEDOUT ? -1 : 0;
}

static void *write_sound(void *unused)
{
    static int16_t out[FRAG * 2];
    snd_pcm_t *pcm = NULL;
    int filling = 1, quiet_ms = 0;

    (void)unused;
    pthread_mutex_lock(&lock);
    while (!quitting) {
        unsigned i;
        ssize_t n;

        if (count < (unsigned)(filling ? PREFILL : FRAG)) {
            if (wait_more(100) != 0 && (quiet_ms += 100) >= 2000 && pcm != NULL) {
                /* Nothing for two seconds: let Ford have the device. */
                pthread_mutex_unlock(&lock);
                (void)snd.flush(pcm, SND_PCM_CHANNEL_PLAYBACK);
                snd.close(pcm);
                pcm = NULL;
                pthread_mutex_lock(&lock);
                stats.open = 0;
                filling = 1;
            }
            continue;
        }
        filling = quiet_ms = 0;
        if (count > TOO_LATE) {
            unsigned drop = count - PREFILL;

            head = (head + drop) % RING;
            count -= drop;
            stats.dropped_ms += drop * 1000 / RATE;
        }
        for (i = 0; i < FRAG; i++) {
            out[2 * i] = ring[2 * head];
            out[2 * i + 1] = ring[2 * head + 1];
            head = (head + 1) % RING;
        }
        count -= FRAG;
        stats.queued_ms = (int)(count * 1000 / RATE);
        pthread_mutex_unlock(&lock);
        if (pcm == NULL && (pcm = device_open()) == NULL)
            sleep_ms(500);
        n = pcm != NULL ? snd.write(pcm, out, sizeof(out)) : (ssize_t)sizeof(out);
        if (n != (ssize_t)sizeof(out)) {
            snd_pcm_channel_status_t s;

            memset(&s, 0, sizeof(s));
            s.channel = SND_PCM_CHANNEL_PLAYBACK;
            pthread_mutex_lock(&lock);
            stats.short_writes++;
            if (snd.status(pcm, &s) == 0 && s.status == SND_PCM_STATUS_UNDERRUN)
                stats.underruns++;
            pthread_mutex_unlock(&lock);
            (void)snd.prepare(pcm, SND_PCM_CHANNEL_PLAYBACK);
            (void)snd.write(pcm, out, sizeof(out));
        }
        pthread_mutex_lock(&lock);
        stats.open = pcm != NULL;
    }
    stats.open = 0;
    pthread_mutex_unlock(&lock);
    if (pcm != NULL) {
        (void)snd.flush(pcm, SND_PCM_CHANNEL_PLAYBACK);
        snd.close(pcm);
    }
    return NULL;
}

static int start(void)
{
    if (playing)
        return 0;
    if (load() != 0)
        return -1;
    if (!cond_ready) {
        pthread_condattr_t attr;

        pthread_condattr_init(&attr);
        (void)pthread_condattr_setclock(&attr, CLOCK_MONOTONIC);
        pthread_cond_init(&more, &attr);
        pthread_condattr_destroy(&attr);
        cond_ready = 1;
    }
    head = count = 0;
    quitting = open_rc = 0;
    memset(&stats, 0, sizeof(stats));
    playing = pthread_create(&writer, NULL, write_sound, NULL) == 0;
    return playing ? 0 : -1;
}

static void stop(void)
{
    if (!playing)
        return;
    pthread_mutex_lock(&lock);
    quitting = 1;
    pthread_cond_broadcast(&more);
    pthread_mutex_unlock(&lock);
    pthread_join(writer, NULL);
    playing = 0;
}

static void push(const int16_t *pcm, int frames, int channels)
{
    int i;

    pthread_mutex_lock(&lock);
    for (i = 0; i < frames && count < RING; i++, count++) {
        unsigned at = (head + count) % RING;

        ring[2 * at] = pcm[i * channels];
        ring[2 * at + 1] = pcm[i * channels + (channels > 1)];
    }
    if (i < frames)
        stats.dropped_ms += (unsigned)(frames - i) * 1000 / RATE;
    stats.packets++;
    pthread_cond_signal(&more);
    pthread_mutex_unlock(&lock);
}

int audio_open(int rate, int channels, int streams, int coupled, int frame, const uint8_t *map)
{
    int error = 0;

    if (rate != RATE || channels < 1 || channels > 8 || frame < 1 || frame > RATE / 8) {
        say("sound=unexpected rate:%d channels:%d frame:%d", rate, channels, frame);
        return -1;
    }
    opus = opus_multistream_decoder_create(rate, channels, streams, coupled, map, &error);
    if (opus == NULL) {
        say("sound=decoder_failed error:%d", error);
        return -1;
    }
    opus_channels = channels;
    frame_max = frame;
    if (start() != 0)
        say("sound=off");               /* the game goes on without it */
    return 0;
}

void audio_packet(const uint8_t *data, int len)
{
    static int16_t pcm[RATE / 8 * 8];
    int n;

    if (opus == NULL || !playing)
        return;
    /* A lost packet arrives as nothing: Opus fills the hole. */
    n = opus_multistream_decode(opus, len > 0 ? data : NULL, len > 0 ? len : 0, pcm, frame_max, 0);
    if (n > 0)
        push(pcm, n, opus_channels);
}

void audio_close(void)
{
    if (playing)
        say("sound=closed packets:%u underruns:%u dropped_ms:%u short_writes:%u", stats.packets,
            stats.underruns, stats.dropped_ms, stats.short_writes);
    stop();
    if (opus != NULL)
        opus_multistream_decoder_destroy(opus);
    opus = NULL;
}

void audio_get_stats(struct audio_stats *s)
{
    pthread_mutex_lock(&lock);
    *s = stats;
    pthread_mutex_unlock(&lock);
}

void audio_source(int attach)
{
    const char *tool = getenv("ML_SOURCE_TOOL");
    char flag[512], command[700];
    int have;

    if (tool == NULL)
        tool = "/fs/rwdata/dev/srcvirtutility";
    snprintf(flag, sizeof(flag), "%s/source-attached", run_dir);
    have = access(flag, F_OK) == 0;
    if (attach == have)
        return;
    if (access(tool, X_OK) != 0) {
        say("source=no_tool");
        return;
    }
    if (attach && write_file(flag, "1\n", 2, 0644) != 0)
        return;
    /* system() and not fork(): QNX 6.5 refuses fork() in a program with threads. */
    snprintf(command, sizeof(command), "PATH=/fs/rwdata/dev:$PATH '%s' %s </dev/null >/dev/null "
             "2>&1 &", tool, attach ? "attach" : "detach");
    say("source=%s rc:%d", attach ? "attach" : "detach", system(command));
    if (!attach)
        (void)unlink(flag);
}

int audio_beep(char *err, size_t n)
{
    int16_t tone[RATE / 50 * 2];        /* 20 ms */
    int i, k, rc;

    if (playing) {
        snprintf(err, n, "Stop the game first.");
        return -1;
    }
    if (start() != 0) {
        snprintf(err, n, "The car's sound library is missing.");
        return -1;
    }
    for (k = 0; k < 3 * 25; k++) {      /* 180 ms of tone, 320 ms of silence, three times */
        for (i = 0; i < RATE / 50; i++) {
            int at = (k % 25) * (RATE / 50) + i, len = RATE * 18 / 100;
            double fade = at >= len ? 0 : at < 480 ? at / 480.0 : at > len - 480
                ? (len - at) / 480.0 : 1;

            tone[2 * i] = tone[2 * i + 1] = (int16_t)(6000 * fade * sin(6.283185307 * 880 * at
                                                                        / RATE));
        }
        push(tone, RATE / 50, 2);
        sleep_ms(20);
    }
    sleep_ms(400);
    rc = open_rc;
    stop();
    if (rc != 0)
        snprintf(err, n, "The car refused to play (%d).", rc);
    return rc == 0 ? 0 : -1;
}
