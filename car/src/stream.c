/* SPDX-License-Identifier: GPL-3.0-or-later
 * One game stream: moonlight-common-c on one side, the car's decoder, sound
 * and gamepads on the other. */
#include "app.h"
#include "pad.h"
#include "stream.h"

#include <Limelight.h>

#include <arpa/inet.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static volatile int live, ended, end_code, failed_stage, failed_code, weak, leave;
static char video_error[160];
static int full_screen, sound_wanted;

/* Moonlight's own messages, without the names and addresses some carry. */
static void on_log(const char *format, ...)
{
    char line[400], *p;
    va_list ap;

    if (strstr(format, "getaddrinfo") != NULL || strstr(format, "host:") != NULL ||
        strstr(format, "address") != NULL) {
        say("ml: %.60s", format);
        return;
    }
    va_start(ap, format);
    (void)vsnprintf(line, sizeof(line), format, ap);
    va_end(ap);
    for (p = line; *p != '\0'; p++) {   /* anything like 1.2.3.4 */
        char *q = p;
        int dots = 0;

        while ((*q >= '0' && *q <= '9') || (*q == '.' && q[1] >= '0' && q[1] <= '9'))
            dots += *q++ == '.';
        if (dots == 3)
            memset(p, 'x', (size_t)(q - p));
        if (q > p)
            p = q - 1;
    }
    say("ml: %s", line);
}

/* ---- callbacks: video ---- */

static int dr_setup(int format, int width, int height, int fps, void *context, int flags)
{
    (void)context;
    (void)flags;
    if ((format & VIDEO_FORMAT_MASK_H264) == 0) {
        snprintf(video_error, sizeof(video_error), "The PC sends a video the car cannot decode.");
        return -1;
    }
    return video_open(width, height, fps, full_screen, video_error, sizeof(video_error));
}

static void nothing(void)
{
}

static int dr_submit(PDECODE_UNIT unit)
{
    static const uint8_t *part[4096];
    static int len[4096];
    PLENTRY e;
    int n = 0;

    for (e = unit->bufferList; e != NULL && n < 4096; e = e->next) {
        part[n] = (const uint8_t *)e->data;
        len[n++] = e->length;
    }
    return e == NULL && video_decode(part, len, n, unit->frameType == FRAME_TYPE_IDR) == 0
        ? DR_OK : DR_NEED_IDR;
}

/* ---- callbacks: sound ---- */

static int ar_init(int configuration, const POPUS_MULTISTREAM_CONFIGURATION opus, void *context,
                   int flags)
{
    (void)configuration;
    (void)context;
    (void)flags;
    if (sound_wanted)
        (void)audio_open(opus->sampleRate, opus->channelCount, opus->streams, opus->coupledStreams,
                         opus->samplesPerFrame, opus->mapping);
    return 0;                           /* no sound is no reason to refuse the game */
}

static void ar_play(char *data, int len)
{
    audio_packet((const uint8_t *)data, len);
}

/* ---- callbacks: connection ---- */

static void on_stage(int stage)
{
    say("stage=%s", LiGetStageName(stage));
}

static void on_stage_complete(int stage)
{
    (void)stage;
}

static void on_stage_failed(int stage, int code)
{
    failed_stage = stage;
    failed_code = code;
    say("stage=failed name:%s code:%d", LiGetStageName(stage), code);
}

static void on_started(void)
{
    say("stream=started");
}

static void on_terminated(int code)
{
    say("stream=ended code:%d", code);
    end_code = code;
    ended = 1;
}

static void on_rumble(unsigned short pad, unsigned short low, unsigned short high)
{
    pads_rumble(pad, low, high);
}

static void on_status(int status)
{
    weak = status == CONN_STATUS_POOR;
}

static void on_hdr(bool on)
{
    (void)on;
}

static void on_rumble_triggers(uint16_t a, uint16_t b, uint16_t c)
{
    (void)a; (void)b; (void)c;
}

static void on_motion(uint16_t a, uint8_t b, uint16_t c)
{
    (void)a; (void)b; (void)c;
}

static void on_led(uint16_t a, uint8_t b, uint8_t c, uint8_t d)
{
    (void)a; (void)b; (void)c; (void)d;
}

static void on_adaptive(uint16_t a, uint8_t b, uint8_t c, uint8_t d, uint8_t *e, uint8_t *f)
{
    (void)a; (void)b; (void)c; (void)d; (void)e; (void)f;
}

/* ---- gamepads (from the USB thread) ---- */

void pads_changed(int slot, int mask, int arrived, enum pad_kind kind, const struct pad_state *s)
{
    static int held;                    /* still down from leaving the last game */
    int combination = (s->buttons & PAD_LEAVE) == PAD_LEAVE;

    if (combination && !(held & 1 << slot))
        leave = 1;
    held = combination ? held | 1 << slot : held & ~(1 << slot);
    if (!live)
        return;
    if (arrived > 0) {
        uint8_t type = kind == PAD_X360 || kind == PAD_XONE ? LI_CTYPE_XBOX
            : kind == PAD_DS4 || kind == PAD_DS5 ? LI_CTYPE_PS
            : kind == PAD_SWITCH ? LI_CTYPE_NINTENDO : LI_CTYPE_UNKNOWN;
        uint32_t buttons = 0xf7ff | (kind == PAD_DS4 || kind == PAD_DS5 ? PAD_TOUCH : 0);
        uint16_t can = LI_CCAP_ANALOG_TRIGGERS;

        if (kind != PAD_SWITCH && kind != PAD_HID)
            can |= LI_CCAP_RUMBLE;
        (void)LiSendControllerArrivalEvent((uint8_t)slot, (uint16_t)mask, type, buttons, can);
    }
    (void)LiSendMultiControllerEvent((uint8_t)slot, (uint16_t)mask, (int)s->buttons, s->lt, s->rt,
                                     s->lx, s->ly, s->rx, s->ry);
}

/* ---- control ---- */

int stream_start(struct host *h, const struct settings *set, int app, const volatile int *cancel,
                 char *err, size_t n)
{
    static CONNECTION_LISTENER_CALLBACKS cl;
    static DECODER_RENDERER_CALLBACKS dr;
    static AUDIO_RENDERER_CALLBACKS ar;
    static char session_url[256];
    SERVER_INFORMATION server;
    STREAM_CONFIGURATION config;
    uint8_t key[16], iv[4];
    uint32_t key_id;
    int mask = pads_mask(), count = 0, rc;

    err[0] = video_error[0] = session_url[0] = '\0';
    live = ended = end_code = weak = leave = 0;
    failed_stage = failed_code = 0;
    full_screen = set->full;
    sound_wanted = set->sound != SOUND_OFF;
    for (; mask != 0; mask >>= 1)
        count += mask & 1;
    if (net_random(key, sizeof(key)) != 0 || net_random(iv, sizeof(iv)) != 0) {
        snprintf(err, n, "No random numbers.");
        return -1;
    }
    LiInitializeStreamConfiguration(&config);
    config.width = set->full ? ML_WIDTH : ML_SMALL_W;
    config.height = set->full ? ML_HEIGHT : ML_SMALL_H;
    config.fps = set->fps;
    config.bitrate = set->kbps;
    config.packetSize = 1024;           /* fits mobile networks and tunnels */
    config.streamingRemotely = STREAM_CFG_AUTO;
    config.audioConfiguration = AUDIO_CONFIGURATION_STEREO;
    config.supportedVideoFormats = VIDEO_FORMAT_H264;
    config.clientRefreshRateX100 = 6000;
    config.colorSpace = COLORSPACE_REC_601;
    config.colorRange = COLOR_RANGE_LIMITED;
    config.encryptionFlags = ENCFLG_ALL;
    memcpy(config.remoteInputAesKey, key, sizeof(key));
    memcpy(config.remoteInputAesIv, iv, sizeof(iv));
    memcpy(&key_id, iv, sizeof(key_id));
    rc = host_launch(h, app, config.width, config.height, set->fps, key, htonl(key_id), count, session_url, sizeof(session_url),
                     cancel, err, n);
    memset(key, 0, sizeof(key));
    if (rc != 0) {
        memset(&config, 0, sizeof(config));
        return -1;
    }
    LiInitializeServerInformation(&server);
    server.address = h->active;
    server.serverInfoAppVersion = h->app_version;
    server.serverInfoGfeVersion = h->gfe_version[0] != '\0' ? h->gfe_version : NULL;
    server.rtspSessionUrl = session_url[0] != '\0' ? session_url : NULL;
    server.serverCodecModeSupport = h->codec_support;
    LiInitializeConnectionCallbacks(&cl);
    cl.stageStarting = on_stage;
    cl.stageComplete = on_stage_complete;
    cl.stageFailed = on_stage_failed;
    cl.connectionStarted = on_started;
    cl.connectionTerminated = on_terminated;
    cl.rumble = on_rumble;
    cl.connectionStatusUpdate = on_status;
    cl.setHdrMode = on_hdr;
    cl.rumbleTriggers = on_rumble_triggers;
    cl.setMotionEventState = on_motion;
    cl.setControllerLED = on_led;
    cl.setAdaptiveTriggers = on_adaptive;
    LiInitializeVideoCallbacks(&dr);
    dr.setup = dr_setup;
    dr.start = dr.stop = nothing;
    dr.cleanup = video_close;
    dr.submitDecodeUnit = dr_submit;
    LiInitializeAudioCallbacks(&ar);
    ar.init = ar_init;
    ar.start = ar.stop = nothing;
    ar.cleanup = audio_close;
    ar.decodeAndPlaySample = ar_play;
    LiSetLoggingCallback(on_log);
    if (set->sound == SOUND_AUTO)
        audio_source(1);
    rc = LiStartConnection(&server, &config, &cl, &dr, &ar, NULL, 0, NULL, 0);
    memset(config.remoteInputAesKey, 0, sizeof(config.remoteInputAesKey));
    if (rc != 0) {
        unsigned ports = LiGetPortFlagsFromStage(failed_stage);
        char names[96] = "";

        audio_source(0);
        if (video_error[0] != '\0') {
            snprintf(err, n, "%s", video_error);
        } else if (ports != 0) {
            LiStringifyPortFlags(ports, ", ", names, sizeof(names));
            snprintf(err, n, "The PC does not answer on %s. Is the router letting it through?",
                     names);
        } else {
            snprintf(err, n, "The stream did not start (%s, %d).", LiGetStageName(failed_stage),
                     failed_code != 0 ? failed_code : rc);
        }
        return -1;
    }
    live = 1;
    pads_announce();
    return 0;
}

void stream_interrupt(void)
{
    LiInterruptConnection();
}

void stream_stop(void)
{
    live = 0;
    LiStopConnection();
    audio_source(0);
    say("stream=stopped");
}

int stream_ended(char *why, size_t n)
{
    if (!ended)
        return 0;
    if (end_code == ML_ERROR_GRACEFUL_TERMINATION) {
        snprintf(why, n, "The game was closed on the PC.");
        return 1;
    }
    if (end_code == ML_ERROR_PROTECTED_CONTENT) {
        snprintf(why, n, "The PC refuses to show protected content.");
        return 1;
    }
    if (end_code == ML_ERROR_NO_VIDEO_TRAFFIC)
        snprintf(why, n, "No picture arrives. Is UDP port 47998 open on the router?");
    else if (end_code == ML_ERROR_NO_VIDEO_FRAME)
        snprintf(why, n, "The connection is too slow for this quality. Lower it and try again.");
    else if (end_code == ML_ERROR_UNEXPECTED_EARLY_TERMINATION)
        snprintf(why, n, "The PC stopped at once. Is its screen on and unlocked?");
    else
        snprintf(why, n, "The connection was lost (%d).", end_code);
    return 2;
}

int stream_leave(void)
{
    int was = leave;

    leave = 0;
    return was;
}

int stream_live(void)
{
    return live;
}

void stream_mouse(char what, int x, int y)
{
    if (!live)
        return;
    x = x < 0 ? 0 : x >= ML_WIDTH ? ML_WIDTH - 1 : x;
    y = y < 0 ? 0 : y >= ML_HEIGHT ? ML_HEIGHT - 1 : y;
    if (what != 'u')
        (void)LiSendMousePositionEvent((short)x, (short)y, ML_WIDTH, ML_HEIGHT);
    if (what == 'd' || what == 'u')
        (void)LiSendMouseButtonEvent(what == 'd' ? BUTTON_ACTION_PRESS : BUTTON_ACTION_RELEASE,
                                     BUTTON_LEFT);
    if (what == 'r') {
        (void)LiSendMouseButtonEvent(BUTTON_ACTION_PRESS, BUTTON_RIGHT);
        (void)LiSendMouseButtonEvent(BUTTON_ACTION_RELEASE, BUTTON_RIGHT);
    }
}

void stream_key(int vk, int alt)
{
    const short menu = (short)(0x8000 | 0xa4), key = (short)(0x8000 | (vk & 0xff));
    char with = alt ? MODIFIER_ALT : 0;

    if (!live || vk <= 0 || vk > 254)
        return;
    if (alt)
        (void)LiSendKeyboardEvent(menu, KEY_ACTION_DOWN, with);
    (void)LiSendKeyboardEvent(key, KEY_ACTION_DOWN, with);
    sleep_ms(40);
    (void)LiSendKeyboardEvent(key, KEY_ACTION_UP, with);
    if (alt)
        (void)LiSendKeyboardEvent(menu, KEY_ACTION_UP, 0);
}

void stream_json(struct buf *out)
{
    struct video_stats v;
    struct audio_stats a;
    uint32_t rtt = 0, spread = 0;

    video_get_stats(&v);
    audio_get_stats(&a);
    if (live)
        (void)LiGetEstimatedRttInfo(&rtt, &spread);
    (void)buf_printf(out, "\"stream\":{\"live\":%d,\"weak\":%d,\"rtt\":%u,\"received\":%u,"
                     "\"decoded\":%u,\"shown\":%u,\"skipped\":%u,\"errors\":%u,\"decode_us\":%d,"
                     "\"copy_us\":%d,\"post_us\":%d,\"pace\":%d,\"window\":%d,\"neon\":%d,"
                     "\"sound\":%d,\"queued\":%d,\"underruns\":%u,\"dropped_ms\":%u}", live, weak,
                     (unsigned)rtt, v.received, v.decoded, v.shown, v.skipped, v.errors,
                     v.decode_us, v.copy_us, v.post_us, v.pace_p95_ms, v.window, v.neon, a.open,
                     a.queued_ms, a.underruns, a.dropped_ms);
}
