/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "app.h"

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

long long now_us(void)
{
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000000LL + ts.tv_nsec / 1000;
}

void sleep_ms(int ms)
{
    struct timespec ts = { ms / 1000, (long)(ms % 1000) * 1000000L };

    while (nanosleep(&ts, &ts) == -1 && errno == EINTR)
        ;
}

/* The log goes to stdout, which the boot script sends to RAM. It stops growing
 * at 1 MB so a long drive cannot fill /fs/tmpfs. */
void say(const char *fmt, ...)
{
    static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
    static long long started;
    static size_t written;
    char line[600];
    long long t = now_us();
    va_list ap;
    int n;

    va_start(ap, fmt);
    n = vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    if (n < 0)
        return;
    while (n > 0 && (size_t)n < sizeof(line) && line[n - 1] == '\n')
        line[--n] = '\0';
    pthread_mutex_lock(&lock);
    if (started == 0)
        started = t;
    if (written < 1024 * 1024) {
        int w = printf("%lld.%03d %s\n", (t - started) / 1000000,
                       (int)((t - started) / 1000 % 1000), line);

        if (w > 0)
            written += (size_t)w;
        if (written >= 1024 * 1024)
            printf("log=full\n");
        fflush(stdout);
    }
    pthread_mutex_unlock(&lock);
}

void copy_text(char *to, size_t size, const char *from)
{
    size_t n = from != NULL ? strlen(from) : 0;

    if (size == 0)
        return;
    if (n >= size)
        n = size - 1;
    if (n > 0)
        memmove(to, from, n);
    to[n] = '\0';
}

int buf_add(struct buf *b, const void *data, size_t len)
{
    if (len > 32u * 1024 * 1024 || b->len > 32u * 1024 * 1024)
        return -1;
    if (b->len + len + 1 > b->cap) {
        size_t cap = b->cap ? b->cap * 2 : 1024;
        char *p;

        while (cap < b->len + len + 1)
            cap *= 2;
        p = realloc(b->data, cap);
        if (p == NULL)
            return -1;
        b->data = p;
        b->cap = cap;
    }
    if (len > 0)
        memcpy(b->data + b->len, data, len);
    b->len += len;
    b->data[b->len] = '\0';
    return 0;
}

int buf_printf(struct buf *b, const char *fmt, ...)
{
    char text[1024];
    va_list ap;
    int n;

    va_start(ap, fmt);
    n = vsnprintf(text, sizeof(text), fmt, ap);
    va_end(ap);
    if (n < 0 || n >= (int)sizeof(text))
        return -1;
    return buf_add(b, text, (size_t)n);
}

int buf_json(struct buf *b, const char *text)
{
    const unsigned char *p = (const unsigned char *)text;
    int rc = buf_add(b, "\"", 1);

    for (; rc == 0 && *p != 0; p++) {
        if (*p == '"' || *p == '\\') {
            char two[2] = { '\\', (char)*p };
            rc = buf_add(b, two, 2);
        } else if (*p < 0x20) {
            rc = buf_printf(b, "\\u%04x", *p);
        } else {
            rc = buf_add(b, p, 1);
        }
    }
    return rc == 0 ? buf_add(b, "\"", 1) : rc;
}

void buf_free(struct buf *b)
{
    free(b->data);
    memset(b, 0, sizeof(*b));
}

int read_file(const char *path, struct buf *out)
{
    char chunk[4096];
    FILE *f = fopen(path, "rb");
    size_t n;
    int rc = 0;

    if (f == NULL)
        return -1;
    while (rc == 0 && (n = fread(chunk, 1, sizeof(chunk), f)) > 0)
        rc = buf_add(out, chunk, n);
    if (ferror(f))
        rc = -1;
    fclose(f);
    return rc;
}

int write_file(const char *path, const void *data, size_t len, int mode)
{
    char tmp[512];
    FILE *f;
    int ok;

    if (snprintf(tmp, sizeof(tmp), "%s.tmp", path) >= (int)sizeof(tmp))
        return -1;
    (void)remove(tmp);
    f = fopen(tmp, "wb");
    if (f == NULL)
        return -1;
    (void)chmod(tmp, (mode_t)mode);     /* before a key goes in */
    ok = fwrite(data, 1, len, f) == len && fflush(f) == 0;
    (void)fsync(fileno(f));
    if (fclose(f) != 0)
        ok = 0;
    if (ok && rename(tmp, path) != 0) {
        /* QNX's plain RAM directory cannot rename: write it in place. */
        ok = errno == ENOSYS || errno == EXDEV;
        f = ok ? fopen(path, "wb") : NULL;
        (void)chmod(path, (mode_t)mode);
        ok = f != NULL && fwrite(data, 1, len, f) == len;
        if (f != NULL && fclose(f) != 0)
            ok = 0;
    }
    (void)remove(tmp);
    return ok ? 0 : -1;
}
