/* SPDX-License-Identifier: GPL-3.0-or-later
 * The service behind the Moonlight app: HTTP on 127.0.0.1 for the app, and
 * one worker thread that does everything slow, one thing at a time.
 *
 * The worker alone changes the PCs and starts or stops streams. Requests only
 * leave it a job, or a flag. */
#include "app.h"
#include "pad.h"
#include "stream.h"

#include <Limelight.h>

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

#ifndef ML_HIDDEN_LIMIT_S
#define ML_HIDDEN_LIMIT_S 180           /* then the stream ends: it costs mobile data */
#endif
enum { FRONT_S = 5, PADS_S = 30, RETRIES = 3 };

enum job { J_NONE, J_ADD, J_EDIT, J_REMOVE, J_FIND, J_REFRESH, J_PAIR, J_APPS, J_LAUNCH, J_QUIT,
           J_CHECK, J_REPORT };
static const char *const job_name[] = { "", "add", "edit", "remove", "find", "refresh", "pair",
                                        "apps", "launch", "quit", "check", "report" };

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static struct {
    enum job job, next;                 /* running, asked for */
    int index, number;
    char text[2][128];
} work;
static struct host hosts[MAX_HOSTS];
static int host_count;
static struct gameapp apps[MAX_APPS], apps_new[MAX_APPS];
static int app_count, apps_host = -1;
static char found_at[8][128], found_name[8][64];
static int found_count;
static struct settings set = { 30, 5000, SOUND_AUTO, 0 };
static char message[200], pin[8], playing[80];
static int message_n, message_bad, retrying, tries;
static volatile int cancel, stop_wanted, menu, testing;
static long long front_at;              /* when the app last said "I am on screen" */
static struct { char video[120], sound[120], net[120]; } check;

static void notice(int bad, const char *text)
{
    pthread_mutex_lock(&lock);
    copy_text(message, sizeof(message), text);
    message_bad = bad;
    message_n++;
    pthread_mutex_unlock(&lock);
}

static int front_within(int seconds)
{
    long long t;

    pthread_mutex_lock(&lock);
    t = front_at;
    pthread_mutex_unlock(&lock);
    return t != 0 && now_us() - t < seconds * 1000000LL;
}

static void show(void)
{
    video_show(front_within(FRONT_S) && !menu);
}

/* ---- settings ---- */

static void settings_fix(void)
{
    if (set.fps != 30 && set.fps != 45 && set.fps != 60)
        set.fps = 30;
    /* 10 Mbps is what the decoder is opened for. */
    if (set.kbps < 1000 || set.kbps > 10000)
        set.kbps = 5000;
    if (set.sound < SOUND_AUTO || set.sound > SOUND_OFF)
        set.sound = SOUND_AUTO;
    set.full = set.full != 0;
}

static void settings_save(void)
{
    char path[512], text[128];
    int n;

    snprintf(path, sizeof(path), "%s/settings.txt", data_dir);
    n = snprintf(text, sizeof(text), "fps=%d\nkbps=%d\nsound=%d\nfull=%d\n", set.fps, set.kbps,
                 set.sound, set.full);
    if (write_file(path, text, (size_t)n, 0600) != 0)
        say("settings=not_saved errno:%d", errno);
}

static void settings_load(void)
{
    struct buf text = { 0 };
    char path[512];

    snprintf(path, sizeof(path), "%s/settings.txt", data_dir);
    if (read_file(path, &text) == 0 && text.data != NULL &&
        sscanf(text.data, "fps=%d kbps=%d sound=%d full=%d", &set.fps, &set.kbps, &set.sound,
               &set.full) < 2)
        say("settings=unreadable");
    buf_free(&text);
    settings_fix();
}

/* ---- jobs (worker thread) ---- */

static void commit(int i, const struct host *h)
{
    pthread_mutex_lock(&lock);
    hosts[i] = *h;
    pthread_mutex_unlock(&lock);
}

static void save_hosts(void)
{
    if (hosts_save(hosts, host_count) != 0) {
        say("hosts=not_saved errno:%d", errno);
        notice(1, "The list of PCs could not be saved.");
    }
}

static int addresses_ok(const char *home, const char *away)
{
    static const char good[] = "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ.:-_[]";

    return (home[0] != '\0' || away[0] != '\0') && home[strspn(home, good)] == '\0' &&
           away[strspn(away, good)] == '\0';
}

static void do_add(const char *home, const char *away)
{
    struct host h;
    int i;

    if (!addresses_ok(home, away)) {
        notice(1, "This is not an address.");
        return;
    }
    memset(&h, 0, sizeof(h));
    copy_text(h.home, sizeof(h.home), home);
    copy_text(h.away, sizeof(h.away), away);
    copy_text(h.name, sizeof(h.name), home[0] != '\0' ? home : away);
    (void)host_check(&h, &cancel);
    for (i = 0; i < host_count; i++)
        if (h.uuid[0] != '\0' && strcmp(hosts[i].uuid, h.uuid) == 0)
            break;                      /* the same PC at a new address */
    if (i == MAX_HOSTS) {
        notice(1, "Four PCs is the limit. Remove one first.");
        return;
    }
    if (i < host_count) {
        struct host old = hosts[i];

        if (home[0] != '\0')
            copy_text(old.home, sizeof(old.home), home);
        if (away[0] != '\0')
            copy_text(old.away, sizeof(old.away), away);
        (void)host_check(&old, &cancel);
        h = old;
    }
    pthread_mutex_lock(&lock);
    hosts[i] = h;
    if (i == host_count)
        host_count++;
    pthread_mutex_unlock(&lock);
    save_hosts();
    if (!h.online)
        notice(1, h.why);
}

static void do_edit(int i, const char *home, const char *away)
{
    struct host h = hosts[i];
    int was = h.paired;

    if (!addresses_ok(home, away)) {
        notice(1, "This is not an address.");
        return;
    }
    copy_text(h.home, sizeof(h.home), home);
    copy_text(h.away, sizeof(h.away), away);
    if (host_check(&h, &cancel) != 0)
        h.paired = was;
    commit(i, &h);
    save_hosts();
    if (!h.online)
        notice(1, h.why);
}

static void do_remove(int i)
{
    char path[512];

    if (hosts[i].uuid[0] != '\0' && strchr(hosts[i].uuid, '/') == NULL) {
        snprintf(path, sizeof(path), "%s/pc-%s.pem", data_dir, hosts[i].uuid);
        (void)unlink(path);
    }
    pthread_mutex_lock(&lock);
    free(hosts[i].cert_pem);
    memmove(&hosts[i], &hosts[i + 1], (size_t)(host_count - i - 1) * sizeof(hosts[0]));
    host_count--;
    app_count = 0;
    apps_host = -1;
    pthread_mutex_unlock(&lock);
    save_hosts();
}

static void do_find(void)
{
    static char at[8][128], name[8][64];
    int n = discover(at, name, 8, 4000);

    pthread_mutex_lock(&lock);
    memcpy(found_at, at, sizeof(at));
    memcpy(found_name, name, sizeof(name));
    found_count = n;
    pthread_mutex_unlock(&lock);
    say("find=done count:%d", n);
    if (n == 0)
        notice(1, "No PC found on this Wi-Fi. Type its address instead.");
}

static int do_refresh(int i)
{
    struct host h = hosts[i];
    int was = h.paired, rc = host_check(&h, &cancel);

    if (rc != 0)
        h.paired = was;                 /* offline says nothing about the pairing */
    commit(i, &h);
    return rc;
}

static void do_pair(int i)
{
    struct host h;
    char err[200] = "", *p;

    if (do_refresh(i) != 0) {
        notice(1, hosts[i].why);
        return;
    }
    h = hosts[i];
    p = LiGeneratePairingPin();
    if (p == NULL) {
        notice(1, "No random numbers.");
        return;
    }
    pthread_mutex_lock(&lock);
    copy_text(pin, sizeof(pin), p);
    pthread_mutex_unlock(&lock);
    if (host_pair(&h, p, &cancel, err, sizeof(err)) == 0) {
        (void)host_check(&h, NULL);
        commit(i, &h);
        save_hosts();
        notice(0, "Paired.");
    } else {
        notice(1, err);
    }
    pthread_mutex_lock(&lock);
    memset(pin, 0, sizeof(pin));
    pthread_mutex_unlock(&lock);
    LiFreePairingPin(p);
}

static void do_apps(int i)
{
    char err[200] = "";
    int n = 0;

    if (do_refresh(i) != 0) {
        notice(1, hosts[i].why);
        return;
    }
    if (!hosts[i].paired) {
        notice(1, "Pair with this PC first.");
        return;
    }
    if (host_apps(&hosts[i], apps_new, &n, err, sizeof(err)) != 0) {
        notice(1, err);
        return;
    }
    pthread_mutex_lock(&lock);
    memcpy(apps, apps_new, sizeof(apps));
    app_count = n;
    apps_host = i;
    pthread_mutex_unlock(&lock);
}

/* Until the stream is over. 0: the user left. 1: the PC closed the game.
 * 2: the line broke, try again. */
static int watch(char *why, size_t n)
{
    long long began = now_us(), seen = began;
    int end;

    for (;;) {
        sleep_ms(50);
        if (front_within(FRONT_S))
            seen = now_us();
        show();
        if (now_us() - began > 60 * 1000000LL)
            tries = 0;
        if (stream_leave())
            stop_wanted = 1;
        if (stop_wanted)
            return 0;
        if (now_us() - seen > ML_HIDDEN_LIMIT_S * 1000000LL) {
            notice(0, "Stopped: the app was closed for a while. The game still runs on the PC.");
            return 0;
        }
        if ((end = stream_ended(why, n)) != 0)
            return end;
    }
}

static void do_launch(int i, int app)
{
    char err[200] = "";
    int k, end;

    pthread_mutex_lock(&lock);
    for (k = 0; k < app_count; k++)
        if (apps[k].id == app)
            copy_text(playing, sizeof(playing), apps[k].title);
    pthread_mutex_unlock(&lock);
    for (tries = 0; !stop_wanted; tries++) {
        struct host h;

        if (tries > 0) {
            if (tries > RETRIES || !front_within(FRONT_S)) {
                notice(1, err);
                return;
            }
            retrying = 1;
            say("retry=%d", tries);
            for (k = 0; k < 20 * tries && !stop_wanted; k++)
                sleep_ms(100);
        }
        if (do_refresh(i) != 0) {
            copy_text(err, sizeof(err), hosts[i].why);
        } else if (!hosts[i].paired) {
            notice(1, "This PC no longer knows the car. Pair again.");
            return;
        } else if (!stop_wanted) {
            h = hosts[i];
            end = stream_start(&h, &set, app, &stop_wanted, err, sizeof(err));
            commit(i, &h);
            if (end == 0) {
                retrying = 0;
                end = watch(err, sizeof(err));
                video_show(0);
                stream_stop();
                if (end != 2) {
                    (void)do_refresh(i);
                    if (end == 1)
                        notice(0, err);
                    return;
                }
                continue;
            }
        }
        /* It never worked: say why instead of insisting. */
        if (tries == 0 && !stop_wanted) {
            notice(1, err);
            return;
        }
    }
}

static void do_quit(int i)
{
    char err[200] = "";

    if (do_refresh(i) != 0) {
        notice(1, hosts[i].why);
        return;
    }
    if (hosts[i].current_app == 0)
        return;
    if (host_quit(&hosts[i], err, sizeof(err)) != 0)
        notice(1, err);
    (void)do_refresh(i);
}

static void checked(char *line, const char *text)
{
    pthread_mutex_lock(&lock);
    copy_text(line, sizeof(check.video), text);
    pthread_mutex_unlock(&lock);
}

static void check_video(int camera)
{
    const char *clip = getenv("ML_CLIP");
    char err[160] = "", text[120];
    struct buf data = { 0 };
    struct video_stats v;
    const uint8_t *p, *q, *begin, *end;
    long long began, next;
    int played = 0, len;

    if (clip == NULL)
        clip = "/fs/images/fmods_apps_data/Moonlight/clip.h264";
    if (read_file(clip, &data) != 0 || data.len < 100) {
        checked(check.video, "The test video is missing.");
        buf_free(&data);
        return;
    }
    if (video_open(ML_WIDTH, ML_HEIGHT, 30, camera || set.full, err, sizeof(err)) != 0) {
        checked(check.video, err);
        buf_free(&data);
        return;
    }
    begin = p = (const uint8_t *)data.data;
    end = p + data.len;
    began = next = now_us();
    testing = 1 + camera;
    while (!stop_wanted && now_us() - began < (camera ? 90 : 8) * 1000000LL) {
        /* From one access unit delimiter to the next. */
        for (q = p + 5; q + 5 < end; q++)
            if (q[0] == 0 && q[1] == 0 && q[2] == 0 && q[3] == 1 && (q[4] & 31) == 9)
                break;
        if (q + 5 >= end)
            q = end;
        len = (int)(q - p);
        (void)video_decode(&p, &len, 1, p == begin);
        played++;
        p = q < end ? q : begin;
        show();
        next += 33333;
        if (next > now_us())
            sleep_ms((int)((next - now_us()) / 1000));
        else
            next = now_us();
    }
    video_get_stats(&v);
    video_close();
    testing = 0;
    buf_free(&data);
    snprintf(text, sizeof(text), "%u of %d pictures, decode %d.%d ms, copy %d.%d ms%s",
             v.decoded, played, v.decode_us / 1000, v.decode_us / 100 % 10, v.copy_us / 1000,
             v.copy_us / 100 % 10, v.errors > 0 ? ", with errors" : "");
    checked(check.video, text);
}

/* The car test: what a trip must answer, in one page. */
static void do_check(const char *what)
{
    char err[160] = "", text[120];
    int all = strcmp(what, "all") == 0, rc;

    if (all || strcmp(what, "net") == 0) {
        struct in_addr wan;

        rc = LiFindExternalAddressIP4("stun.moonlight-stream.org", 3478, &wan.s_addr);
        say("check_net=%d", rc);
        snprintf(text, sizeof(text), rc == 0 ? "The Internet answers, also over UDP."
                 : "No answer from the Internet (%d).", rc);
        checked(check.net, text);
    }
    if (all || strcmp(what, "sound") == 0) {
        if (set.sound == SOUND_AUTO) {
            audio_source(1);
            sleep_ms(2500);
        }
        rc = audio_beep(err, sizeof(err));
        audio_source(0);
        say("check_sound=%d", rc);
        checked(check.sound, rc == 0 ? "Three beeps were sent. Did you hear them?" : err);
    }
    if (all || strcmp(what, "video") == 0)
        check_video(0);
    if (strcmp(what, "camera") == 0)
        check_video(1);
}

static void state_json(struct buf *out, int private);

static void do_report(void)
{
    const char *drive = getenv("ML_DRIVE");
    struct buf text = { 0 }, log = { 0 };
    char path[512];
    struct stat st;

    if (drive == NULL)
        drive = "/fs/usb0";
    if (stat(drive, &st) != 0 || !S_ISDIR(st.st_mode)) {
        notice(1, "Insert a USB drive first.");
        return;
    }
    (void)buf_printf(&text, "Moonlight for SYNC 3 %s\n\n", ML_VERSION);
    state_json(&text, 0);
    (void)buf_printf(&text, "\n\n--- service log ---\n");
    snprintf(path, sizeof(path), "%s/moonlight.log", run_dir);
    if (read_file(path, &log) == 0 && log.len > 0)
        (void)buf_add(&text, log.data, log.len);
    buf_free(&log);
    snprintf(path, sizeof(path), "%s/last-crash.log", data_dir);
    if (read_file(path, &log) == 0 && log.len > 0) {
        (void)buf_printf(&text, "\n--- previous crash ---\n");
        (void)buf_add(&text, log.data, log.len);
    }
    buf_free(&log);
    snprintf(path, sizeof(path), "%s/Moonlight-report.txt", drive);
    if (write_file(path, text.data, text.len, 0644) == 0) {
        sync();
        notice(0, "Saved on the drive: Moonlight-report.txt");
    } else {
        notice(1, "The drive refused the report.");
    }
    buf_free(&text);
}

static void *work_loop(void *unused)
{
    (void)unused;
    for (;;) {
        char a[128], b[128];
        int i, n;
        enum job job;

        pthread_mutex_lock(&lock);
        job = work.job = work.next;
        work.next = J_NONE;
        i = work.index;
        n = work.number;
        copy_text(a, sizeof(a), work.text[0]);
        copy_text(b, sizeof(b), work.text[1]);
        pthread_mutex_unlock(&lock);
        /* Gamepads are ours only while the app is open. */
        pads_run(front_within(PADS_S));
        if (job == J_NONE) {
            sleep_ms(front_within(PADS_S) ? 50 : 250);
            continue;
        }
        say("job=%s", job_name[job]);
        if ((job == J_EDIT || job == J_REMOVE || job == J_REFRESH || job == J_PAIR ||
             job == J_APPS || job == J_LAUNCH || job == J_QUIT) && (i < 0 || i >= host_count)) {
            notice(1, "This PC is not in the list.");
            job = J_NONE;
        }
        switch (job) {
        case J_ADD: do_add(a, b); break;
        case J_EDIT: do_edit(i, a, b); break;
        case J_REMOVE: do_remove(i); break;
        case J_FIND: do_find(); break;
        case J_REFRESH: (void)do_refresh(i); break;
        case J_PAIR: do_pair(i); break;
        case J_APPS: do_apps(i); break;
        case J_LAUNCH: do_launch(i, n); break;
        case J_QUIT: do_quit(i); break;
        case J_CHECK: do_check(a); break;
        case J_REPORT: do_report(); break;
        default: break;
        }
        pthread_mutex_lock(&lock);
        retrying = 0;
        playing[0] = '\0';
        pthread_mutex_unlock(&lock);
        say("job=done");
    }
    return NULL;
}

/* ---- what the app sees ---- */

static void text_field(struct buf *out, const char *name, const char *text)
{
    (void)buf_printf(out, "\"%s\":", name);
    (void)buf_json(out, text);
    (void)buf_add(out, ",", 1);
}

/* private 0: for the report, without names, addresses, games or PIN. */
static void state_json(struct buf *out, int private)
{
    int i;

    pthread_mutex_lock(&lock);
    (void)buf_add(out, "{", 1);
    text_field(out, "v", ML_VERSION);
    text_field(out, "job", job_name[work.next != J_NONE ? work.next : work.job]);
    text_field(out, "msg", private ? message : "");
    text_field(out, "pin", private ? pin : "");
    text_field(out, "playing", private ? playing : "");
    (void)buf_printf(out, "\"msgn\":%d,\"bad\":%d,\"menu\":%d,\"testing\":%d,\"retry\":%d,"
                     "\"hosts\":[", message_n, message_bad, menu, testing, retrying ? tries : 0);
    for (i = 0; i < host_count; i++) {
        const struct host *h = &hosts[i];

        (void)buf_printf(out, "%s{", i > 0 ? "," : "");
        text_field(out, "name", private ? h->name : "");
        text_field(out, "home", private ? h->home : h->home[0] != '\0' ? "set" : "");
        text_field(out, "away", private ? h->away : h->away[0] != '\0' ? "set" : "");
        text_field(out, "why", private ? h->why : "");
        (void)buf_printf(out, "\"online\":%d,\"paired\":%d,\"app\":%d}", h->online, h->paired,
                         h->current_app);
    }
    (void)buf_printf(out, "],\"apps_host\":%d,\"apps\":[", apps_host);
    for (i = 0; i < app_count && private; i++) {
        (void)buf_printf(out, "%s{", i > 0 ? "," : "");
        text_field(out, "title", apps[i].title);
        (void)buf_printf(out, "\"id\":%d}", apps[i].id);
    }
    (void)buf_printf(out, "],\"found\":[");
    for (i = 0; i < found_count && private; i++) {
        (void)buf_printf(out, "%s{", i > 0 ? "," : "");
        text_field(out, "name", found_name[i]);
        (void)buf_printf(out, "\"at\":");
        (void)buf_json(out, found_at[i]);
        (void)buf_add(out, "}", 1);
    }
    (void)buf_printf(out, "],\"set\":{\"fps\":%d,\"kbps\":%d,\"sound\":%d,\"full\":%d},"
                     "\"check\":{", set.fps, set.kbps, set.sound, set.full);
    text_field(out, "video", check.video);
    text_field(out, "sound", check.sound);
    (void)buf_printf(out, "\"net\":");
    (void)buf_json(out, check.net);
    (void)buf_printf(out, "},");
    pthread_mutex_unlock(&lock);
    stream_json(out);
    (void)buf_add(out, ",", 1);
    pads_json(out);
    (void)buf_add(out, "}", 1);
}

/* One value of the query, percent-decoded. */
static int arg(const char *query, const char *name, char *out, size_t size)
{
    size_t len = strlen(name), n = 0;
    const char *p = query;

    out[0] = '\0';
    while (p != NULL && *p != '\0') {
        if (strncmp(p, name, len) == 0 && p[len] == '=') {
            for (p += len + 1; *p != '\0' && *p != '&' && n + 1 < size; p++) {
                unsigned c;

                if (*p == '%' && sscanf(p + 1, "%2x", &c) == 1 && c != 0 && p[2] != '\0') {
                    out[n++] = (char)c;
                    p += 2;
                } else {
                    out[n++] = *p;
                }
            }
            out[n] = '\0';
            return 1;
        }
        p = strchr(p, '&');
        if (p != NULL)
            p++;
    }
    return 0;
}

static int arg_int(const char *query, const char *name, int otherwise)
{
    char text[16];

    return arg(query, name, text, sizeof(text)) && text[0] != '\0' ? atoi(text) : otherwise;
}

static const char *give_job(enum job job, int index, int number, const char *a, const char *b)
{
    const char *answer = "{\"ok\":1}";

    pthread_mutex_lock(&lock);
    if (work.job != J_NONE || work.next != J_NONE) {
        answer = "{\"ok\":0}";          /* busy */
    } else {
        /* Here, not when the job starts: a /stop in between must count. */
        cancel = stop_wanted = menu = 0;
        work.next = job;
        work.index = index;
        work.number = number;
        copy_text(work.text[0], sizeof(work.text[0]), a);
        copy_text(work.text[1], sizeof(work.text[1]), b);
    }
    pthread_mutex_unlock(&lock);
    return answer;
}

/* Answers one request; NULL when there is no such page. */
static const char *route(const char *path, const char *query, struct buf *out)
{
    static const struct { const char *path; enum job job; } jobs[] = {
        { "/add", J_ADD }, { "/edit", J_EDIT }, { "/remove", J_REMOVE }, { "/find", J_FIND },
        { "/refresh", J_REFRESH }, { "/pair", J_PAIR }, { "/apps", J_APPS },
        { "/launch", J_LAUNCH }, { "/quit", J_QUIT }, { "/check", J_CHECK }, { "/report", J_REPORT }
    };
    char a[128], b[128];
    int i;

    if (strcmp(path, "/state") == 0) {
        int front = arg_int(query, "front", -1);

        if (front >= 0) {
            pthread_mutex_lock(&lock);
            front_at = front ? now_us() : 0;
            pthread_mutex_unlock(&lock);
            if (stream_live() || testing)
                show();
        }
        state_json(out, 1);
        return out->data;
    }
    if (strcmp(path, "/touch") == 0) {
        if (arg(query, "t", a, sizeof(a)))
            stream_mouse(a[0], arg_int(query, "x", 0), arg_int(query, "y", 0));
        return "{}";
    }
    if (strcmp(path, "/key") == 0) {
        stream_key(arg_int(query, "vk", 0), arg_int(query, "alt", 0));
        return "{}";
    }
    if (strcmp(path, "/menu") == 0) {
        menu = arg_int(query, "on", 0) != 0;
        if (stream_live() || testing)
            show();
        return "{}";
    }
    if (strcmp(path, "/stop") == 0) {
        cancel = stop_wanted = 1;
        pthread_mutex_lock(&lock);
        i = work.job == J_LAUNCH;
        pthread_mutex_unlock(&lock);
        video_show(0);
        if (i && !stream_live())
            stream_interrupt();
        return "{}";
    }
    if (strcmp(path, "/set") == 0) {
        pthread_mutex_lock(&lock);
        set.fps = arg_int(query, "fps", set.fps);
        set.kbps = arg_int(query, "kbps", set.kbps);
        set.sound = arg_int(query, "sound", set.sound);
        set.full = arg_int(query, "full", set.full);
        settings_fix();
        settings_save();
        pthread_mutex_unlock(&lock);
        return "{\"ok\":1}";
    }
    for (i = 0; i < (int)(sizeof(jobs) / sizeof(jobs[0])); i++)
        if (strcmp(path, jobs[i].path) == 0) {
            (void)arg(query, jobs[i].job == J_CHECK ? "what" : "home", a, sizeof(a));
            (void)arg(query, "away", b, sizeof(b));
            return give_job(jobs[i].job, arg_int(query, "i", -1), arg_int(query, "app", 0), a, b);
        }
    return NULL;
}

static void serve(int fd)
{
    struct timeval limit = { 1, 0 };
    struct buf body = { 0 }, all = { 0 };
    const char *text;
    char request[2048], *path, *query, *end;
    size_t have = 0, sent = 0;
    ssize_t n;

    (void)setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof(limit));
    (void)setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &limit, sizeof(limit));
    do {
        n = recv(fd, request + have, sizeof(request) - 1 - have, 0);
        if (n <= 0)
            return;
        have += (size_t)n;
        request[have] = '\0';
    } while (strstr(request, "\r\n\r\n") == NULL && have < sizeof(request) - 1);
    if (strncmp(request, "GET /", 5) != 0 || (end = strchr(request + 4, ' ')) == NULL)
        return;
    *end = '\0';
    path = request + 4;
    query = strchr(path, '?');
    if (query != NULL)
        *query++ = '\0';
    text = route(path, query != NULL ? query : "", &body);
    (void)buf_printf(&all, "HTTP/1.0 %s\r\nContent-Type: application/json\r\nContent-Length: %u\r\n"
                     "Cache-Control: no-store\r\nConnection: close\r\n\r\n",
                     text != NULL ? "200 OK" : "404 Not Found",
                     (unsigned)(text != NULL ? strlen(text) : 0));
    if (text != NULL)
        (void)buf_add(&all, text, strlen(text));
    while (sent < all.len && (n = send(fd, all.data + sent, all.len - sent, 0)) > 0)
        sent += (size_t)n;
    buf_free(&body);
    buf_free(&all);
}

int server_run(void)
{
    const char *port = getenv("ML_PORT");
    struct sockaddr_in at;
    pthread_t thread;
    int server = socket(AF_INET, SOCK_STREAM, 0), on = 1;

    memset(&at, 0, sizeof(at));
    at.sin_family = AF_INET;
    at.sin_port = htons((uint16_t)(port != NULL ? atoi(port) : ML_HTTP_PORT));
    at.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (server == -1 || setsockopt(server, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on)) == -1 ||
        bind(server, (struct sockaddr *)&at, sizeof(at)) == -1 || listen(server, 8) == -1) {
        say("service=no_port errno:%d", errno);
        return 1;
    }
    audio_source(0);                    /* left attached by a crash */
    settings_load();
    hosts_load(hosts, &host_count);
    if (pthread_create(&thread, NULL, work_loop, NULL) != 0)
        return 1;
    say("service=ready pcs:%d", host_count);
    for (;;) {
        int fd = accept(server, NULL, NULL);

        if (fd == -1) {
            if (errno == EINTR || errno == ECONNABORTED)
                continue;
            say("service=accept_failed errno:%d", errno);
            return 1;
        }
        serve(fd);
        close(fd);
    }
}
