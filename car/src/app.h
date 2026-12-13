/* SPDX-License-Identifier: GPL-3.0-or-later
 * Moonlight for SYNC 3: shared declarations. */
#ifndef ML_APP_H
#define ML_APP_H

#include <pthread.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifndef ML_VERSION
#define ML_VERSION "0.1.4"
#endif

enum { ML_WIDTH = 800, ML_HEIGHT = 480, ML_HTTP_PORT = 47811 };
/* The picture below SYNC's 68-pixel title bar, same shape as the full one. The PC
 * sends exactly this size: the car's screen cuts a bigger picture, it does not
 * shrink it (seen in the car, 0.1.1). */
enum { ML_SMALL_X = 60, ML_SMALL_Y = 70, ML_SMALL_W = 680, ML_SMALL_H = 408 };

/* ---- util.c ---- */
long long now_us(void);                 /* CLOCK_MONOTONIC; the car's wall clock is wrong */
void sleep_ms(int ms);
void say(const char *fmt, ...) __attribute__((format(printf, 1, 2)));   /* one log line */
void copy_text(char *to, size_t size, const char *from);                /* always terminated */

struct buf { char *data; size_t len, cap; };
int buf_add(struct buf *b, const void *data, size_t len);   /* keeps a NUL after the data */
int buf_printf(struct buf *b, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
int buf_json(struct buf *b, const char *text);              /* quoted and escaped */
void buf_free(struct buf *b);
int read_file(const char *path, struct buf *out);
int write_file(const char *path, const void *data, size_t len, int mode); /* tmp + rename */

/* ---- paths (main.c) ---- */
extern const char *data_dir;            /* pairing, settings: survives updates */
extern const char *run_dir;             /* RAM: logs, flags */

/* ---- httpc.c: the few HTTP(S) requests a Moonlight host needs ---- */
int net_init(char *err, size_t errlen);                    /* random numbers, PSA */
int net_random(void *out, size_t len);
int tcp_connect(const char *host, int port, int timeout_ms, char *err, size_t errlen);
/* pin_pem: the certificate the host must show (HTTPS); NULL means plain HTTP.
 * timeout_ms 0 waits for ever (PIN entry); *cancel ends it. Returns the HTTP
 * status, or -1 with a reason a person can read. */
int http_fetch(const char *host, int port, const char *pin_pem, const char *path,
               const char *content_type, const void *post, size_t post_len, int timeout_ms,
               const volatile int *cancel, struct buf *out, char *err, size_t errlen);

/* ---- identity.c ---- */
extern char *client_cert_pem, *client_key_pem;
int identity_load(char *err, size_t errlen);               /* makes one on first use */

/* ---- host.c ---- */
enum { MAX_HOSTS = 4, MAX_APPS = 48 };

struct host {
    char name[64], uuid[64];
    char home[128], away[128];          /* name or address, optional :port */
    char *cert_pem;                     /* set once paired */
    /* what the last check found */
    char active[128];                   /* the address that answered */
    int http_port, https_port;
    int online, paired, current_app, sunshine;
    char app_version[32], gfe_version[32], why[160];
    int codec_support;
};
struct gameapp { int id; char title[80]; };

void hosts_load(struct host *list, int *count);
int hosts_save(const struct host *list, int count);
int host_check(struct host *h, const volatile int *cancel);               /* 0 when it answered */
int host_pair(struct host *h, const char *pin, const volatile int *cancel, char *err, size_t n);
int host_apps(struct host *h, struct gameapp *apps, int *count, char *err, size_t n);
int host_launch(struct host *h, int app, int width, int height, int fps, const uint8_t key[16], uint32_t key_id,
                int pads, char *session_url, size_t url_len, const volatile int *cancel, char *err,
                size_t n);
int host_quit(struct host *h, char *err, size_t n);
void xml_text(const char *xml, const char *tag, char *out, size_t size);  /* first match */
int dns_answer(const uint8_t *p, size_t n, const char *from, char *address, size_t address_len,
               char *name, size_t name_len);                              /* tested apart */
int discover(char found[][128], char names[][64], int max, int timeout_ms); /* mDNS */

/* ---- settings ---- */
struct settings { int fps, kbps, sound, full; };
enum { SOUND_AUTO = 0, SOUND_PLAIN = 1, SOUND_OFF = 2 };

/* ---- video ---- */
struct video_stats {
    unsigned received, decoded, shown, skipped, errors;
    int decode_us, copy_us, post_us, pace_p95_ms;   /* recent averages */
    int window, neon;
};
int video_open(int width, int height, int fps, int full, char *err, size_t n);
int video_decode(const uint8_t *const *part, const int *len, int parts, int idr);
                                        /* 0, or -1: ask the host for a key frame */
void video_close(void);
void video_show(int on);                /* the window above SYNC; off is immediate */
void video_get_stats(struct video_stats *s);

/* ---- audio ---- */
struct audio_stats { unsigned packets, underruns, dropped_ms, short_writes; int open, queued_ms; };
int audio_open(int rate, int channels, int streams, int coupled, int frame, const uint8_t *map);
void audio_packet(const uint8_t *data, int len);
void audio_close(void);
void audio_source(int attach);          /* FMods' virtual SYNC source */
void audio_get_stats(struct audio_stats *s);
int audio_beep(char *err, size_t n);    /* three beeps, blocking */

/* ---- server.c ---- */
int server_run(void);                   /* only returns on failure */

#endif
