/* SPDX-License-Identifier: GPL-3.0-or-later
 * What Moonlight clients say to a Sunshine or GameStream host: serverinfo,
 * pairing (the steps are in moonlight-common-c), app list, launch, quit, and
 * finding PCs on the same network. */
#include "app.h"

#include <Limelight.h>

#include <arpa/inet.h>
#include <errno.h>
#include <netdb.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

/* Every Moonlight client uses this one; hosts tell clients apart by certificate. */
#define UNIQUE_ID "0123456789ABCDEF"

/* The answers are flat and small: take the text of one tag, undo the entities. */
void xml_text(const char *xml, const char *tag, char *out, size_t size)
{
    static const struct { const char *name; char c; } entity[] = {
        { "&amp;", '&' }, { "&lt;", '<' }, { "&gt;", '>' }, { "&quot;", '"' }, { "&apos;", '\'' }
    };
    char open[64], close_tag[64];
    const char *p, *end;
    size_t n = 0;

    out[0] = '\0';
    snprintf(open, sizeof(open), "<%s>", tag);
    snprintf(close_tag, sizeof(close_tag), "</%s>", tag);
    if (xml == NULL || (p = strstr(xml, open)) == NULL)
        return;
    p += strlen(open);
    if ((end = strstr(p, close_tag)) == NULL)
        return;
    while (p < end && n + 1 < size) {
        unsigned i, done = 0;

        for (i = 0; *p == '&' && i < sizeof(entity) / sizeof(entity[0]) && !done; i++) {
            size_t len = strlen(entity[i].name);

            if ((size_t)(end - p) >= len && memcmp(p, entity[i].name, len) == 0) {
                out[n++] = entity[i].c;
                p += len;
                done = 1;
            }
        }
        if (!done)
            out[n++] = *p++;
    }
    /* Do not leave half a UTF-8 character at the cut. */
    if (p < end)
        while (n > 0 && ((unsigned char)out[n - 1] & 0xc0) == 0x80)
            n--;
    if (p < end && n > 0 && ((unsigned char)out[n - 1] & 0xc0) == 0xc0)
        n--;
    out[n] = '\0';
}

/* status_code in <root>: 200, or the host's own explanation. */
static int xml_ok(const char *xml, char *err, size_t errlen)
{
    const char *root = strstr(xml, "<root"), *code = NULL, *text, *stop;

    if (root != NULL)
        code = strstr(root, "status_code=\"");
    if (code == NULL) {
        snprintf(err, errlen, "The PC sent an answer Moonlight does not understand.");
        return 0;
    }
    if (atoi(code + 13) == 200)
        return 1;
    text = strstr(root, "status_message=\"");
    stop = text != NULL ? strchr(text + 16, '"') : NULL;
    if (stop != NULL && stop > text + 16)
        snprintf(err, errlen, "The PC says: %.*s", (int)(stop - text - 16 > 120 ? 120
                 : stop - text - 16), text + 16);
    else
        snprintf(err, errlen, "The PC refused (%d).", atoi(code + 13));
    return 0;
}

static void make_uuid(char out[37])
{
    unsigned char b[16] = { 0 };

    (void)net_random(b, sizeof(b));
    b[6] = (unsigned char)((b[6] & 0x0f) | 0x40);
    b[8] = (unsigned char)((b[8] & 0x3f) | 0x80);
    snprintf(out, 37, "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
             b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7], b[8], b[9], b[10], b[11], b[12],
             b[13], b[14], b[15]);
}

/* "name", "name:port", "1.2.3.4:port", "[v6]:port" or a bare v6 address. */
static void split_address(const char *text, char *name, size_t size, int *port)
{
    const char *colon = strrchr(text, ':');

    *port = 47989;
    if (text[0] == '[') {
        const char *end = strchr(text, ']');

        copy_text(name, size, text + 1);
        if (end != NULL && (size_t)(end - text - 1) < size)
            name[end - text - 1] = '\0';
        if (end != NULL && end[1] == ':' && atoi(end + 2) > 0)
            *port = atoi(end + 2);
        return;
    }
    copy_text(name, size, text);
    if (colon != NULL && strchr(text, ':') == colon && atoi(colon + 1) > 0 &&
        atoi(colon + 1) < 65536) {
        *port = atoi(colon + 1);
        if ((size_t)(colon - text) < size)
            name[colon - text] = '\0';
    }
}

/* ---- the list of PCs: data_dir/hosts.txt, one key=value block per PC ---- */

static void cert_path(const struct host *h, char *out, size_t size)
{
    char safe[64];
    size_t i, n = 0;

    for (i = 0; h->uuid[i] != '\0' && n + 1 < sizeof(safe); i++) {
        char c = h->uuid[i];

        if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-')
            safe[n++] = c;
    }
    safe[n] = '\0';
    snprintf(out, size, "%s/pc-%s.pem", data_dir, safe);
}

void hosts_load(struct host *list, int *count)
{
    struct buf text = { 0 };
    char path[512], *line, *save = NULL;
    struct host *h = NULL;

    *count = 0;
    snprintf(path, sizeof(path), "%s/hosts.txt", data_dir);
    if (read_file(path, &text) != 0 || text.data == NULL) {
        buf_free(&text);
        return;
    }
    for (line = strtok_r(text.data, "\r\n", &save); line != NULL;
         line = strtok_r(NULL, "\r\n", &save)) {
        if (strcmp(line, "[pc]") == 0) {
            h = *count < MAX_HOSTS ? &list[(*count)++] : NULL;
            if (h != NULL)
                memset(h, 0, sizeof(*h));
        } else if (h != NULL && strncmp(line, "name=", 5) == 0) {
            copy_text(h->name, sizeof(h->name), line + 5);
        } else if (h != NULL && strncmp(line, "uuid=", 5) == 0) {
            copy_text(h->uuid, sizeof(h->uuid), line + 5);
        } else if (h != NULL && strncmp(line, "home=", 5) == 0) {
            copy_text(h->home, sizeof(h->home), line + 5);
        } else if (h != NULL && strncmp(line, "away=", 5) == 0) {
            copy_text(h->away, sizeof(h->away), line + 5);
        }
    }
    buf_free(&text);
    for (h = list; h < list + *count; h++) {
        struct buf pem = { 0 };

        if (h->uuid[0] == '\0')
            continue;
        cert_path(h, path, sizeof(path));
        if (read_file(path, &pem) == 0 && pem.len > 0) {
            h->cert_pem = pem.data;
            h->paired = 1;
        } else {
            buf_free(&pem);
        }
    }
}

int hosts_save(const struct host *list, int count)
{
    struct buf text = { 0 };
    char path[512];
    int i, rc = 0;

    for (i = 0; i < count && rc == 0; i++)
        rc = buf_printf(&text, "[pc]\nname=%s\nuuid=%s\nhome=%s\naway=%s\n", list[i].name,
                        list[i].uuid, list[i].home, list[i].away);
    snprintf(path, sizeof(path), "%s/hosts.txt", data_dir);
    if (rc == 0)
        rc = write_file(path, text.data != NULL ? text.data : "", text.len, 0600);
    buf_free(&text);
    return rc;
}

/* ---- requests ---- */

static int read_info(struct host *h, const char *xml)
{
    char text[64], state[64], uuid[64];

    if (!xml_ok(xml, h->why, sizeof(h->why)))
        return -1;
    xml_text(xml, "uniqueid", uuid, sizeof(uuid));
    if (uuid[0] == '\0') {
        snprintf(h->why, sizeof(h->why), "The PC did not say who it is.");
        return -1;
    }
    if (h->uuid[0] != '\0' && strcmp(uuid, h->uuid) != 0) {
        snprintf(h->why, sizeof(h->why), "Another PC answers here, or Sunshine was reinstalled. Remove it and add it again.");
        return -1;
    }
    copy_text(h->uuid, sizeof(h->uuid), uuid);
    xml_text(xml, "hostname", text, sizeof(text));
    if (text[0] != '\0')
        copy_text(h->name, sizeof(h->name), text);
    xml_text(xml, "appversion", h->app_version, sizeof(h->app_version));
    xml_text(xml, "GfeVersion", h->gfe_version, sizeof(h->gfe_version));
    xml_text(xml, "HttpsPort", text, sizeof(text));
    h->https_port = atoi(text) > 0 ? atoi(text) : 47984;
    xml_text(xml, "ServerCodecModeSupport", text, sizeof(text));
    h->codec_support = text[0] != '\0' ? atoi(text) : SCM_H264;
    xml_text(xml, "currentgame", text, sizeof(text));
    xml_text(xml, "state", state, sizeof(state));
    h->current_app = strstr(state, "_SERVER_BUSY") != NULL ? atoi(text) : 0;
    h->sunshine = strstr(state, "MJOLNIR") == NULL;
    if (h->app_version[0] == '\0' || atoi(h->app_version) < 7) {
        snprintf(h->why, sizeof(h->why), "The host software on the PC is too old.");
        return -1;
    }
    return 0;
}

static int check_at(struct host *h, const char *address, int timeout_ms, const volatile int *cancel)
{
    struct buf xml = { 0 };
    char name[128], path[160], uuid[37], err[160];
    int port, rc = -1;

    split_address(address, name, sizeof(name), &port);
    make_uuid(uuid);
    snprintf(path, sizeof(path), "/serverinfo?uniqueid=" UNIQUE_ID "&uuid=%s", uuid);
    if (http_fetch(name, port, NULL, path, NULL, NULL, 0, timeout_ms, cancel, &xml, h->why,
                   sizeof(h->why)) == 200 && read_info(h, xml.data) == 0) {
        copy_text(h->active, sizeof(h->active), name);
        h->http_port = port;
        rc = 0;
        /* Only the encrypted address says whether we are still paired. A PC
         * that does not answer there is not a PC that forgot us. */
        if (h->cert_pem != NULL) {
            char paired[8];
            int code;

            make_uuid(uuid);
            snprintf(path, sizeof(path), "/serverinfo?uniqueid=" UNIQUE_ID "&uuid=%s", uuid);
            xml.len = 0;
            code = http_fetch(name, h->https_port, h->cert_pem, path, NULL, NULL, 0, timeout_ms,
                              cancel, &xml, err, sizeof(err));
            if (code == 200) {
                xml_text(xml.data, "PairStatus", paired, sizeof(paired));
                h->paired = strcmp(paired, "1") == 0;
                if (h->paired)
                    rc = read_info(h, xml.data);
            } else if (code == 401) {
                h->paired = 0;
            } else {
                copy_text(h->why, sizeof(h->why), err);
                rc = -1;
            }
        } else {
            h->paired = 0;
        }
    }
    buf_free(&xml);
    return rc;
}

int host_check(struct host *h, const volatile int *cancel)
{
    long long t = now_us();
    char first[sizeof(h->why)] = "";
    int rc = -1;

    h->why[0] = '\0';
    if (h->home[0] != '\0') {
        rc = check_at(h, h->home, h->away[0] != '\0' ? 2500 : 6000, cancel);
        copy_text(first, sizeof(first), h->why);
    }
    if (rc != 0 && h->away[0] != '\0' && (cancel == NULL || !*cancel))
        rc = check_at(h, h->away, 8000, cancel);
    h->online = rc == 0;
    if (rc == 0)
        h->why[0] = '\0';
    else if (h->why[0] == '\0')
        copy_text(h->why, sizeof(h->why), first[0] != '\0' ? first : "No address for this PC.");
    say("pc=%s paired:%d route:%s ms:%lld", h->online ? "online" : "offline", h->paired,
        !h->online ? "none" : h->away[0] != '\0' && strncmp(h->away, h->active,
        strlen(h->active)) == 0 ? "away" : "home", (now_us() - t) / 1000);
    return rc;
}

static int is_private_v4(const char *text)
{
    struct in_addr a;
    uint32_t v;

    if (inet_pton(AF_INET, text, &a) != 1)
        return 0;
    v = ntohl(a.s_addr);
    return (v >> 24) == 10 || (v >> 20) == 0xac1 || (v >> 16) == 0xc0a8;
}

/* Sunshine keeps an attempt that was cancelled or failed for five minutes and
 * refuses the next one meanwhile. A request without a step ends our own. */
static void pair_forget(const struct host *h)
{
    struct buf answer = { 0 };
    char why[160];

    if (h->sunshine)
        (void)http_fetch(h->active, h->http_port, NULL, "/pair?uniqueid=" UNIQUE_ID, NULL, NULL, 0,
                         3000, NULL, &answer, why, sizeof(why));
    buf_free(&answer);
}

int host_pair(struct host *h, const char *pin, const volatile int *cancel, char *err, size_t n)
{
    PAIRING_CONFIG config;
    PPAIRING_CONTEXT ctx;
    PHTTP_REQUEST_DATA req = NULL;
    struct buf answer = { 0 };
    char *pinned = NULL, why[160] = "";
    const uint8_t *body = NULL;
    size_t body_len = 0;
    int status, step = 0;

    if (identity_load(err, n) != 0)
        return -1;
    memset(&config, 0, sizeof(config));
    config.pin = pin;
    config.clientCertPem = client_cert_pem;
    config.clientKeyPem = client_key_pem;
    config.uniqueId = h->sunshine ? UNIQUE_ID : NULL;
    config.clientDeviceName = "SYNC3";
    config.appVersion = h->app_version;
    ctx = LiAllocatePairingContext(&config);
    if (ctx == NULL) {
        snprintf(err, n, "Pairing could not start.");
        return -1;
    }
    pair_forget(h);
    while ((status = LiNextPairingStep(ctx, &req, body, body_len)) == LI_PS_SEND_REQ &&
           req != NULL) {
        struct buf path = { 0 };
        int code;

        body = NULL;
        body_len = 0;
        step++;
        if (req->unverifiedCertPem != NULL) {
            free(pinned);
            pinned = strdup(req->unverifiedCertPem);
        }
        if (buf_add(&path, req->path, strlen(req->path)) != 0 ||
            (req->query != NULL && req->query[0] != '\0' &&
             (buf_add(&path, "?", 1) != 0 ||
              buf_add(&path, req->query, strlen(req->query)) != 0)) ||
            (req->useHttps && pinned == NULL)) {
            LiFreeHttpRequestData(req);
            buf_free(&path);
            continue;
        }
        /* Cancelling still lets the final /unpair out. */
        code = http_fetch(h->active, req->useHttps ? h->https_port : h->http_port,
                          req->useHttps ? pinned : NULL, path.data, req->contentType,
                          req->postBody, req->postBodyLength, (int)req->timeoutMs,
                          strstr(req->path, "unpair") != NULL ? NULL : cancel, &answer, why,
                          sizeof(why));
        say("pair_step=%d secure:%d http:%d", step, req->useHttps, code);
        LiFreeHttpRequestData(req);
        buf_free(&path);
        if (code == 200) {
            body = (const uint8_t *)answer.data;
            body_len = answer.len;
        }
    }
    LiFreePairingContext(ctx);
    buf_free(&answer);
    if (status == LI_PS_OK && pinned != NULL) {
        char path[512];

        cert_path(h, path, sizeof(path));
        if (write_file(path, pinned, strlen(pinned), 0600) != 0) {
            free(pinned);
            snprintf(err, n, "Paired, but it could not be saved.");
            return -1;
        }
        free(h->cert_pem);
        h->cert_pem = pinned;
        h->paired = 1;
        /* On the same network as the PC: ask the Internet side how this home
         * is seen from outside, as Moonlight on phones does. */
        if (h->away[0] == '\0' && is_private_v4(h->active)) {
            struct in_addr wan;

            if (LiFindExternalAddressIP4("stun.moonlight-stream.org", 3478, &wan.s_addr) == 0 &&
                inet_ntop(AF_INET, &wan, h->away, sizeof(h->away)) != NULL)
                say("away_address=found");
            else
                h->away[0] = '\0';
        }
        say("pair=ok");
        return 0;
    }
    free(pinned);
    pair_forget(h);
    snprintf(err, n, "%s", cancel != NULL && *cancel ? "Pairing cancelled."
             : status == LI_PS_INCORRECT_PIN ? "Wrong PIN. Try again."
             : status == LI_PS_ALREADY_IN_PROGRESS ? "Another device is pairing with this PC."
             : status == LI_PS_MISSING_RESP && why[0] != '\0' ? why
             : "Pairing did not work. Try again.");
    say("pair=failed status:%d", status);
    return -1;
}

int host_apps(struct host *h, struct gameapp *apps, int *count, char *err, size_t n)
{
    struct buf xml = { 0 };
    char path[160], uuid[37], *p;
    int rc = -1;

    *count = 0;
    if (h->cert_pem == NULL) {
        snprintf(err, n, "Pair with this PC first.");
        return -1;
    }
    make_uuid(uuid);
    snprintf(path, sizeof(path), "/applist?uniqueid=" UNIQUE_ID "&uuid=%s", uuid);
    if (http_fetch(h->active, h->https_port, h->cert_pem, path, NULL, NULL, 0, 8000, NULL, &xml,
                   err, n) == 200 && xml_ok(xml.data, err, n)) {
        rc = 0;
        for (p = strstr(xml.data, "<App>"); p != NULL && *count < MAX_APPS;
             p = strstr(p, "<App>")) {
            char *end = strstr(p, "</App>"), id[16], keep;

            if (end == NULL)
                break;
            keep = *end;
            *end = '\0';
            xml_text(p, "AppTitle", apps[*count].title, sizeof(apps[*count].title));
            xml_text(p, "ID", id, sizeof(id));
            apps[*count].id = atoi(id);
            if (apps[*count].id != 0 && apps[*count].title[0] != '\0')
                (*count)++;
            *end = keep;
            p = end;
        }
    } else if (err[0] == '\0') {
        snprintf(err, n, "The PC did not send its list of games.");
    }
    buf_free(&xml);
    return rc;
}

int host_launch(struct host *h, int app, int width, int height, int fps, const uint8_t key[16], uint32_t key_id,
                int pads, char *session_url, size_t url_len, const volatile int *cancel, char *err,
                size_t n)
{
    struct buf xml = { 0 };
    char path[1024], uuid[37], hex[33], session[32];
    int i, rc = -1, resume = h->current_app != 0, mask = (1 << (pads > 0 ? pads : 1)) - 1;
    int audio = SURROUNDAUDIOINFO_FROM_AUDIO_CONFIGURATION(AUDIO_CONFIGURATION_STEREO);

    if (resume && h->current_app != app) {
        snprintf(err, n, "Another game is open on the PC. Quit it first.");
        return -1;
    }
    for (i = 0; i < 16; i++)
        snprintf(hex + 2 * i, 3, "%02x", key[i]);
    make_uuid(uuid);
    snprintf(path, sizeof(path),
             "/%s?uniqueid=" UNIQUE_ID "&uuid=%s&appid=%d&mode=%dx%dx%d&additionalStates=1&sops=1"
             "&rikey=%s&rikeyid=%d&localAudioPlayMode=0&surroundAudioInfo=%d"
             "&remoteControllersBitmap=%d&gcmap=%d%s",
             resume ? "resume" : "launch", uuid, app, width, height, fps, hex,
             (int)key_id, audio, mask, mask, LiGetLaunchUrlQueryParameters());
    /* Starting a game can take the PC a while. */
    if (http_fetch(h->active, h->https_port, h->cert_pem, path, NULL, NULL, 0, 60000, cancel, &xml,
                   err, n) == 200 && xml_ok(xml.data, err, n)) {
        xml_text(xml.data, resume ? "resume" : "gamesession", session, sizeof(session));
        if (session[0] == '\0' || strcmp(session, "0") == 0) {
            snprintf(err, n, "The PC did not start the game.");
        } else {
            xml_text(xml.data, "sessionUrl0", session_url, url_len);
            h->current_app = app;
            rc = 0;
        }
    } else if (err[0] == '\0') {
        snprintf(err, n, "The PC did not start the game.");
    }
    memset(path, 0, sizeof(path));
    memset(hex, 0, sizeof(hex));
    buf_free(&xml);
    return rc;
}

int host_quit(struct host *h, char *err, size_t n)
{
    struct buf xml = { 0 };
    char path[160], uuid[37], done[8] = "";
    int rc = -1;

    make_uuid(uuid);
    snprintf(path, sizeof(path), "/cancel?uniqueid=" UNIQUE_ID "&uuid=%s", uuid);
    if (h->cert_pem != NULL &&
        http_fetch(h->active, h->https_port, h->cert_pem, path, NULL, NULL, 0, 30000, NULL, &xml,
                   err, n) == 200 && xml_ok(xml.data, err, n)) {
        xml_text(xml.data, "cancel", done, sizeof(done));
        rc = strcmp(done, "0") == 0 ? -1 : 0;
    }
    if (rc == 0)
        h->current_app = 0;
    else if (err[0] == '\0')
        snprintf(err, n, "The PC did not close the game.");
    buf_free(&xml);
    return rc;
}

/* ---- finding PCs: one multicast DNS question for _nvstream._tcp.local ---- */

/* Reads a name, following pointers. Returns the offset after it, or 0. */
static size_t dns_name(const uint8_t *p, size_t n, size_t at, char *out, size_t size)
{
    size_t after = 0, w = 0;
    int hops = 0;

    while (at < n) {
        unsigned len = p[at];

        if (len == 0) {
            out[w] = '\0';
            return after != 0 ? after : at + 1;
        }
        if ((len & 0xc0) == 0xc0) {
            if (at + 1 >= n || ++hops > 16)
                return 0;
            if (after == 0)
                after = at + 2;
            at = ((len & 0x3f) << 8) | p[at + 1];
            continue;
        }
        if ((len & 0xc0) != 0 || at + 1 + len > n || w + len + 2 > size)
            return 0;
        if (w > 0)
            out[w++] = '.';
        memcpy(out + w, p + at + 1, len);
        w += len;
        at += 1 + len;
    }
    return 0;
}

int dns_answer(const uint8_t *p, size_t n, const char *from, char *address, size_t address_len,
               char *name, size_t name_len)
{
    char label[256], a_record[INET_ADDRSTRLEN] = "", instance[256] = "";
    unsigned questions, records, port = 47989;
    size_t at = 12;
    int ours = 0;

    if (n < 12 || (p[2] & 0x80) == 0)
        return -1;
    questions = (unsigned)(p[4] << 8 | p[5]);
    records = (unsigned)(p[6] << 8 | p[7]) + (unsigned)(p[8] << 8 | p[9]) +
              (unsigned)(p[10] << 8 | p[11]);
    while (questions-- > 0) {
        at = dns_name(p, n, at, label, sizeof(label));
        if (at == 0 || at + 4 > n)
            return -1;
        at += 4;
    }
    while (records-- > 0) {
        unsigned type, len;

        at = dns_name(p, n, at, label, sizeof(label));
        if (at == 0 || at + 10 > n)
            break;
        type = (unsigned)(p[at] << 8 | p[at + 1]);
        len = (unsigned)(p[at + 8] << 8 | p[at + 9]);
        at += 10;
        if (at + len > n)
            break;
        if (type == 12 && strcmp(label, "_nvstream._tcp.local") == 0) {
            ours = 1;
            (void)dns_name(p, n, at, instance, sizeof(instance));
        } else if (type == 33 && len >= 7 && strstr(label, "_nvstream._tcp.local") != NULL) {
            port = (unsigned)(p[at + 4] << 8 | p[at + 5]);
        } else if (type == 1 && len == 4 && a_record[0] == '\0') {
            (void)inet_ntop(AF_INET, p + at, a_record, sizeof(a_record));
        }
        at += len;
    }
    if (!ours)
        return -1;
    /* The sender's own address is the one we can surely reach. */
    if (port != 47989)
        snprintf(address, address_len, "%s:%u", from[0] != '\0' ? from : a_record, port);
    else
        copy_text(address, address_len, from[0] != '\0' ? from : a_record);
    if (strchr(instance, '.') != NULL)
        *strchr(instance, '.') = '\0';
    copy_text(name, name_len, instance);
    return 0;
}

int discover(char found[][128], char names[][64], int max, int timeout_ms)
{
    static const uint8_t question[] = {
        0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0,
        9, '_', 'n', 'v', 's', 't', 'r', 'e', 'a', 'm', 4, '_', 't', 'c', 'p',
        5, 'l', 'o', 'c', 'a', 'l', 0, 0, 12, 0x80, 1    /* PTR, unicast answer please */
    };
    struct sockaddr_in to;
    long long end = now_us() + timeout_ms * 1000LL, next = 0;
    unsigned char ttl = 1;
    int fd = socket(AF_INET, SOCK_DGRAM, 0), count = 0;

    if (fd == -1)
        return 0;
    (void)setsockopt(fd, IPPROTO_IP, IP_MULTICAST_TTL, &ttl, sizeof(ttl));
    memset(&to, 0, sizeof(to));
    to.sin_family = AF_INET;
    to.sin_port = htons(5353);
    to.sin_addr.s_addr = inet_addr("224.0.0.251");
    while (now_us() < end && count < max) {
        uint8_t packet[1500];
        char address[128], name[64], sender[INET_ADDRSTRLEN] = "";
        struct sockaddr_in from;
        socklen_t size = sizeof(from);
        struct timeval tv = { 0, 200000 };
        fd_set set;
        ssize_t n;
        int i;

        if (now_us() >= next) {
            if (sendto(fd, question, sizeof(question), 0, (struct sockaddr *)&to, sizeof(to)) == -1)
                say("find=send_failed errno:%d", errno);
            next = now_us() + 1000000;
        }
        FD_ZERO(&set);
        FD_SET(fd, &set);
        if (select(fd + 1, &set, NULL, NULL, &tv) <= 0)
            continue;
        n = recvfrom(fd, packet, sizeof(packet), 0, (struct sockaddr *)&from, &size);
        if (n <= 0)
            continue;
        (void)inet_ntop(AF_INET, &from.sin_addr, sender, sizeof(sender));
        if (dns_answer(packet, (size_t)n, sender, address, sizeof(address), name, sizeof(name)) != 0)
            continue;
        for (i = 0; i < count && strcmp(found[i], address) != 0; i++)
            ;
        if (i == count) {
            copy_text(found[count], 128, address);
            copy_text(names[count++], 64, name);
        }
    }
    close(fd);
    return count;
}
