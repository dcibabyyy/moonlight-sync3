/* SPDX-License-Identifier: GPL-3.0-or-later
 * HTTP and HTTPS requests to a Sunshine host, over Mbed TLS. The host's
 * certificate is self-signed, so trust is the exact certificate received
 * during pairing, compared byte for byte before any request is sent. */
#include "app.h"

#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/error.h>
#include <mbedtls/ssl.h>
#include <psa/crypto.h>

static mbedtls_entropy_context entropy;
static mbedtls_ctr_drbg_context drbg;
static pthread_mutex_t drbg_lock = PTHREAD_MUTEX_INITIALIZER;
static int ready;

static int locked_random(void *unused, unsigned char *out, size_t len)
{
    int rc;

    (void)unused;
    pthread_mutex_lock(&drbg_lock);
    rc = mbedtls_ctr_drbg_random(&drbg, out, len);
    pthread_mutex_unlock(&drbg_lock);
    return rc;
}

int net_init(char *err, size_t errlen)
{
    int rc;

    if (ready)
        return 0;
    mbedtls_entropy_init(&entropy);
    mbedtls_ctr_drbg_init(&drbg);
    rc = mbedtls_ctr_drbg_seed(&drbg, mbedtls_entropy_func, &entropy,
                               (const unsigned char *)"moonlight-sync3", 15);
    if (rc != 0) {
        mbedtls_ctr_drbg_free(&drbg);
        mbedtls_entropy_free(&entropy);
        snprintf(err, errlen, "No source of random numbers (-0x%04x).", (unsigned)-rc);
        return -1;
    }
    rc = psa_crypto_init();
    if (rc != PSA_SUCCESS) {
        snprintf(err, errlen, "The crypto library did not start (%d).", rc);
        return -1;
    }
    ready = 1;
    return 0;
}

int net_random(void *out, size_t len)
{
    unsigned char *p = out;

    while (len > 0) {
        size_t n = len < 512 ? len : 512;

        if (locked_random(NULL, p, n) != 0)
            return -1;
        p += n;
        len -= n;
    }
    return 0;
}

struct link {
    int fd;
    long long deadline;                 /* 0: none */
    const volatile int *cancel;
};

/* 1 ready, 0 time is up or cancelled, -1 error. */
static int wait_fd(const struct link *l, int for_write)
{
    for (;;) {
        fd_set set;
        struct timeval tv = { 0, 200000 };
        long long left = l->deadline != 0 ? l->deadline - now_us() : 200000;
        int rc;

        if ((l->cancel != NULL && *l->cancel) || left <= 0)
            return 0;
        if (left < 200000)
            tv.tv_usec = (long)left;
        FD_ZERO(&set);
        FD_SET(l->fd, &set);
        rc = select(l->fd + 1, for_write ? NULL : &set, for_write ? &set : NULL, NULL, &tv);
        if (rc > 0)
            return 1;
        if (rc == -1 && errno != EINTR)
            return -1;
    }
}

static int connect_one(const struct addrinfo *a, long long deadline, const volatile int *cancel)
{
    struct link l;
    int flags, on = 1, rc, problem = 0;
    socklen_t size = sizeof(problem);
    int fd = socket(a->ai_family, SOCK_STREAM, 0);

    if (fd == -1)
        return -1;
    if (fd >= FD_SETSIZE || (flags = fcntl(fd, F_GETFL)) == -1 ||
        fcntl(fd, F_SETFL, flags | O_NONBLOCK) == -1) {
        close(fd);
        return -1;
    }
    (void)setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on));
    l.fd = fd;
    l.deadline = deadline;
    l.cancel = cancel;
    rc = connect(fd, a->ai_addr, a->ai_addrlen);
    if (rc == -1 && errno != EINPROGRESS) {
        close(fd);
        return -1;
    }
    if (rc == -1) {
        rc = wait_fd(&l, 1);
        if (rc == 1 && getsockopt(fd, SOL_SOCKET, SO_ERROR, &problem, &size) == -1)
            problem = errno;
        if (rc != 1 || problem != 0) {
            close(fd);
            errno = rc == 0 ? ETIMEDOUT : problem != 0 ? problem : errno;
            return -1;
        }
    }
    return fd;
}

static int connect_to(const char *host, int port, long long deadline, const volatile int *cancel,
                      char *err, size_t errlen)
{
    struct addrinfo hints, *list = NULL, *a;
    char service[8];
    int rc, fd = -1, why = 0;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    snprintf(service, sizeof(service), "%d", port);
    rc = getaddrinfo(host, service, &hints, &list);
    if (rc != 0 || list == NULL) {
        snprintf(err, errlen, "The name %s was not found.", host);
        return -1;
    }
    for (a = list; a != NULL && fd == -1; a = a->ai_next) {
        fd = connect_one(a, deadline, cancel);
        if (fd == -1)
            why = errno;
    }
    freeaddrinfo(list);
    if (fd == -1) {
        if (cancel != NULL && *cancel)
            snprintf(err, errlen, "Cancelled.");
        else if (why == ECONNREFUSED)
            snprintf(err, errlen, "%s answered, but Sunshine is not running there (port %d).",
                     host, port);
        else if (why == ETIMEDOUT || why == 0)
            snprintf(err, errlen, "No answer from %s (port %d).", host, port);
        else
            snprintf(err, errlen, "Cannot reach %s: %s.", host, strerror(why));
    }
    return fd;
}

int tcp_connect(const char *host, int port, int timeout_ms, char *err, size_t errlen)
{
    return connect_to(host, port, now_us() + timeout_ms * 1000LL, NULL, err, errlen);
}

static int link_send(void *ctx, const unsigned char *data, size_t len)
{
    struct link *l = ctx;

    for (;;) {
        ssize_t n = send(l->fd, data, len, 0);
        int rc;

        if (n >= 0)
            return (int)n;
        if (errno == EINTR)
            continue;
        if (errno != EAGAIN && errno != EWOULDBLOCK)
            return MBEDTLS_ERR_SSL_CONN_EOF;
        rc = wait_fd(l, 1);
        if (rc != 1)
            return MBEDTLS_ERR_SSL_TIMEOUT;
    }
}

static int link_recv(void *ctx, unsigned char *data, size_t len)
{
    struct link *l = ctx;

    for (;;) {
        ssize_t n = recv(l->fd, data, len, 0);
        int rc;

        if (n >= 0)
            return (int)n;
        if (errno == EINTR)
            continue;
        if (errno != EAGAIN && errno != EWOULDBLOCK)
            return MBEDTLS_ERR_SSL_CONN_EOF;
        rc = wait_fd(l, 0);
        if (rc != 1)
            return MBEDTLS_ERR_SSL_TIMEOUT;
    }
}

struct tls {
    mbedtls_ssl_context ssl;
    mbedtls_ssl_config conf;
    mbedtls_x509_crt own, pinned;
    mbedtls_pk_context key;
};

static void tls_free(struct tls *t)
{
    mbedtls_ssl_free(&t->ssl);
    mbedtls_ssl_config_free(&t->conf);
    mbedtls_x509_crt_free(&t->own);
    mbedtls_x509_crt_free(&t->pinned);
    mbedtls_pk_free(&t->key);
    free(t);
}

static struct tls *tls_start(struct link *l, const char *pin_pem, char *err, size_t errlen)
{
    struct tls *t;
    const mbedtls_x509_crt *peer;
    int rc;

    if (identity_load(err, errlen) != 0 || (t = calloc(1, sizeof(*t))) == NULL)
        return NULL;
    mbedtls_ssl_init(&t->ssl);
    mbedtls_ssl_config_init(&t->conf);
    mbedtls_x509_crt_init(&t->own);
    mbedtls_x509_crt_init(&t->pinned);
    mbedtls_pk_init(&t->key);
    rc = mbedtls_x509_crt_parse(&t->own, (const unsigned char *)client_cert_pem,
                                strlen(client_cert_pem) + 1);
    if (rc == 0)
        rc = mbedtls_pk_parse_key(&t->key, (const unsigned char *)client_key_pem,
                                  strlen(client_key_pem) + 1, NULL, 0, locked_random, NULL);
    if (rc == 0)
        rc = mbedtls_x509_crt_parse(&t->pinned, (const unsigned char *)pin_pem,
                                    strlen(pin_pem) + 1);
    if (rc == 0)
        rc = mbedtls_ssl_config_defaults(&t->conf, MBEDTLS_SSL_IS_CLIENT,
                                         MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT);
    if (rc == 0) {
        mbedtls_ssl_conf_rng(&t->conf, locked_random, NULL);
        /* Not a chain check: the pin below decides. */
        mbedtls_ssl_conf_authmode(&t->conf, MBEDTLS_SSL_VERIFY_OPTIONAL);
        mbedtls_ssl_conf_ca_chain(&t->conf, &t->pinned, NULL);
        mbedtls_ssl_conf_min_tls_version(&t->conf, MBEDTLS_SSL_VERSION_TLS1_2);
        mbedtls_ssl_conf_max_tls_version(&t->conf, MBEDTLS_SSL_VERSION_TLS1_2);
        rc = mbedtls_ssl_conf_own_cert(&t->conf, &t->own, &t->key);
    }
    if (rc == 0)
        rc = mbedtls_ssl_setup(&t->ssl, &t->conf);
    if (rc == 0)
        rc = mbedtls_ssl_set_hostname(&t->ssl, NULL);
    if (rc == 0) {
        mbedtls_ssl_set_bio(&t->ssl, l, link_send, link_recv, NULL);
        do
            rc = mbedtls_ssl_handshake(&t->ssl);
        while (rc == MBEDTLS_ERR_SSL_WANT_READ || rc == MBEDTLS_ERR_SSL_WANT_WRITE);
    }
    if (rc != 0) {
        say("tls=failed rc:-0x%04x", (unsigned)-rc);
        snprintf(err, errlen, rc == MBEDTLS_ERR_SSL_TIMEOUT ? "The PC stopped answering."
                              : "The secure connection was refused (-0x%04x).", (unsigned)-rc);
        tls_free(t);
        return NULL;
    }
    peer = mbedtls_ssl_get_peer_cert(&t->ssl);
    if (peer == NULL || peer->raw.len != t->pinned.raw.len ||
        memcmp(peer->raw.p, t->pinned.raw.p, peer->raw.len) != 0) {
        say("tls=wrong_certificate");
        snprintf(err, errlen, "This is not the PC that was paired. Pair again.");
        tls_free(t);
        return NULL;
    }
    return t;
}

static int link_write(struct link *l, struct tls *t, const void *data, size_t len)
{
    const unsigned char *p = data;

    while (len > 0) {
        int n = t != NULL ? mbedtls_ssl_write(&t->ssl, p, len) : link_send(l, p, len);

        if (t != NULL && (n == MBEDTLS_ERR_SSL_WANT_READ || n == MBEDTLS_ERR_SSL_WANT_WRITE))
            continue;
        if (n <= 0)
            return -1;
        p += n;
        len -= (size_t)n;
    }
    return 0;
}

/* >0 bytes, 0 end of data, <0 error. */
static int link_read(struct link *l, struct tls *t, void *data, size_t len)
{
    int n;

    if (t == NULL)
        return link_recv(l, data, len);
    do
        n = mbedtls_ssl_read(&t->ssl, data, len);
    while (n == MBEDTLS_ERR_SSL_WANT_READ || n == MBEDTLS_ERR_SSL_WANT_WRITE);
    /* Sunshine closes without a TLS goodbye; Content-Length says if it matters. */
    return n == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY || n == MBEDTLS_ERR_SSL_CONN_EOF ? 0 : n;
}

static const char *header_value(const char *head, const char *name)
{
    size_t n = strlen(name);
    const char *p = head;

    while ((p = strchr(p, '\n')) != NULL) {
        p++;
        if (strncasecmp(p, name, n) == 0 && p[n] == ':')
            return p + n + 1;
    }
    return NULL;
}

int http_fetch(const char *host, int port, const char *pin_pem, const char *path,
               const char *content_type, const void *post, size_t post_len, int timeout_ms,
               const volatile int *cancel, struct buf *out, char *err, size_t errlen)
{
    struct buf request = { 0 }, answer = { 0 };
    struct link l;
    struct tls *t = NULL;
    char chunk[4096], *body = NULL;
    size_t want = (size_t)-1, have = 0;
    int status = -1, n = 0;

    out->len = 0;
    err[0] = '\0';
    l.cancel = cancel;
    /* Connecting gets at most 6 s even when the answer may take minutes. */
    l.deadline = now_us() + (timeout_ms > 0 && timeout_ms < 6000 ? timeout_ms : 6000) * 1000LL;
    l.fd = connect_to(host, port, l.deadline, cancel, err, errlen);
    if (l.fd == -1)
        return -1;
    if (pin_pem != NULL && (t = tls_start(&l, pin_pem, err, errlen)) == NULL)
        goto done;
    l.deadline = timeout_ms > 0 ? now_us() + timeout_ms * 1000LL : 0;
    if (buf_printf(&request, "%s ", post != NULL ? "POST" : "GET") != 0 ||
        buf_add(&request, path, strlen(path)) != 0 ||
        buf_printf(&request, " HTTP/1.1\r\nHost: %s:%d\r\nUser-Agent: Moonlight-SYNC3\r\n"
                             "Connection: close\r\n", host, port) != 0 ||
        (post != NULL && buf_printf(&request, "Content-Type: %s\r\nContent-Length: %lu\r\n",
                                    content_type ? content_type : "application/octet-stream",
                                    (unsigned long)post_len) != 0) ||
        buf_add(&request, "\r\n", 2) != 0 ||
        (post != NULL && buf_add(&request, post, post_len) != 0) ||
        link_write(&l, t, request.data, request.len) != 0) {
        snprintf(err, errlen, "The request could not be sent.");
        goto done;
    }
    while (have < want && (n = link_read(&l, t, chunk, sizeof(chunk))) > 0) {
        if (buf_add(&answer, chunk, (size_t)n) != 0)
            break;
        if (body == NULL) {
            char *end = strstr(answer.data, "\r\n\r\n");
            const char *length;

            if (end == NULL) {
                if (answer.len > 65536)
                    break;
                continue;
            }
            *end = '\0';
            length = header_value(answer.data, "Content-Length");
            if (length != NULL)
                want = (size_t)strtoul(length, NULL, 10);
            if (sscanf(answer.data, "HTTP/%*d.%*d %d", &status) != 1)
                break;
            body = end + 4;
            /* The buffer may move: move the body to the front once. */
            have = answer.len - (size_t)(body - answer.data);
            memmove(answer.data, body, have);
            answer.len = have;
            answer.data[have] = '\0';
        } else {
            have = answer.len;
        }
    }
    if (body == NULL || (want != (size_t)-1 && have < want) ||
        (want == (size_t)-1 && n < 0)) {
        status = -1;
        snprintf(err, errlen, cancel != NULL && *cancel ? "Cancelled."
                              : "The PC did not finish its answer.");
        goto done;
    }
    if (buf_add(out, answer.data, want == (size_t)-1 ? have : want) != 0)
        status = -1;
done:
    if (t != NULL) {
        (void)mbedtls_ssl_close_notify(&t->ssl);
        tls_free(t);
    }
    close(l.fd);
    buf_free(&request);
    buf_free(&answer);
    return status;
}
