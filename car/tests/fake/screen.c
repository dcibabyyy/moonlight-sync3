/* SPDX-License-Identifier: GPL-3.0-or-later
 * The car's libscreen.so.1, for a PC (after SyncPlay's tests/fake-libscreen.c).
 * With FAKE_SCREEN_DIR the last picture posted is kept there as last.nv12,
 * and window.txt says where the window is and whether it shows. */
#include "screen_api.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { STRIDE = 832 };
struct window { int usage, format, size[2], pos[2], view[2], z, visible, sense, made, posts; unsigned char *mem[2]; };
static int contexts, windows;

static void note(const struct window *w)
{
    const char *dir = getenv("FAKE_SCREEN_DIR");
    char path[512], tmp[512];
    FILE *f;

    if (dir == NULL)
        return;
    snprintf(path, sizeof(path), "%s/window.txt", dir);
    snprintf(tmp, sizeof(tmp), "%s/window.tmp", dir);
    if ((f = fopen(tmp, "w")) == NULL)
        return;
    fprintf(f, "%s %d,%d %dx%d posts:%d z:%x touch:%s\n", w->visible ? "shown" : "hidden", w->pos[0],
            w->pos[1], w->view[0], w->view[1], w->posts, (unsigned)w->z,
            w->sense == SCREEN_SENSITIVITY_NEVER ? "through" : "taken");
    fclose(f);
    rename(tmp, path);
}

int screen_create_context(screen_context_t *c, int flags)
{
    *c = &contexts;
    contexts++;
    return flags == SCREEN_WINDOW_MANAGER_CONTEXT ? 0 : -1;
}

int screen_destroy_context(screen_context_t c)
{
    (void)c;
    fprintf(stderr, "fake_screen=closed contexts:%d windows:%d\n", --contexts, windows);
    return 0;
}

int screen_flush_context(screen_context_t c, int flags) { (void)c; return flags; }

int screen_create_window(screen_window_t *win, screen_context_t c)
{
    struct window *w = calloc(1, sizeof(*w));

    (void)c;
    w->visible = 1;
    windows++;
    *win = w;
    return 0;
}

int screen_destroy_window(screen_window_t win)
{
    struct window *w = win;

    w->visible = 0;
    note(w);
    free(w->mem[0]);
    free(w->mem[1]);
    free(w);
    windows--;
    return 0;
}

int screen_set_window_property_iv(screen_window_t win, int name, const int *v)
{
    struct window *w = win;

    switch (name) {
    case SCREEN_PROPERTY_POSITION: memcpy(w->pos, v, 8); break;
    case SCREEN_PROPERTY_SIZE: memcpy(w->view, v, 8); break;
    case SCREEN_PROPERTY_VISIBLE: w->visible = v[0]; break;
    case SCREEN_PROPERTY_SENSITIVITY: w->sense = v[0]; break;
    case SCREEN_PROPERTY_ZORDER: w->z = v[0]; break;
    case SCREEN_PROPERTY_TRANSPARENCY: case SCREEN_PROPERTY_SWAP_INTERVAL: break;
    case SCREEN_PROPERTY_USAGE: w->usage = v[0]; return w->made ? -1 : 0;
    case SCREEN_PROPERTY_FORMAT: w->format = v[0]; return w->made ? -1 : 0;
    case SCREEN_PROPERTY_BUFFER_SIZE: memcpy(w->size, v, 8); return w->made ? -1 : 0;
    default: return -1;
    }
    if (w->made)
        note(w);
    return 0;
}

int screen_set_window_property_cv(screen_window_t w, int name, int len, const char *v)
{
    (void)w; (void)name; (void)len; (void)v;
    return 0;
}

int screen_create_window_buffers(screen_window_t win, int count)
{
    struct window *w = win;

    if (count != 2 || w->made || w->format != SCREEN_FORMAT_NV12 || w->size[0] > 800 ||
        w->size[1] > 480 || w->usage != (SCREEN_USAGE_WRITE | SCREEN_USAGE_NATIVE))
        return -1;
    w->mem[0] = calloc(1, STRIDE * 480 * 3 / 2);
    w->mem[1] = calloc(1, STRIDE * 480 * 3 / 2);
    w->made = 1;
    return 0;
}

int screen_get_window_property_pv(screen_window_t win, int name, void **v)
{
    struct window *w = win;

    if (name != SCREEN_PROPERTY_RENDER_BUFFERS)
        return -1;
    v[0] = &w->mem[0];
    v[1] = &w->mem[1];
    return 0;
}

int screen_get_buffer_property_pv(screen_buffer_t b, int name, void **v)
{
    *v = *(void **)b;
    return name == SCREEN_PROPERTY_POINTER ? 0 : -1;
}

int screen_get_buffer_property_iv(screen_buffer_t b, int name, int *v)
{
    (void)b;
    v[0] = name == SCREEN_PROPERTY_STRIDE ? STRIDE : 0;
    if (name == SCREEN_PROPERTY_PLANAR_OFFSETS)
        v[1] = STRIDE * 480;
    return 0;
}

int screen_post_window(screen_window_t win, screen_buffer_t b, int count, const int *dirty, int flags)
{
    const char *dir = getenv("FAKE_SCREEN_DIR");
    struct window *w = win;
    const unsigned char *p = *(unsigned char **)b;
    char path[512], tmp[512];
    FILE *f;
    int y;

    if (count != 1 || dirty[2] != w->size[0] || dirty[3] != w->size[1] || flags != 0)
        return -1;
    /* The car cuts a picture bigger than its window, it does not shrink it. */
    if (w->view[0] != w->size[0] || w->view[1] != w->size[1]) {
        fprintf(stderr, "fake_screen=ABUSE a %dx%d picture in a %dx%d window\n", w->size[0], w->size[1], w->view[0],
                w->view[1]);
        return -1;
    }
#ifdef FAKE_PATTERN
    for (y = 0; y < w->size[1]; y++) {
        int x;

        for (x = 1; x < w->size[0]; x++)
            if ((unsigned char)(p[y * STRIDE + x] - p[y * STRIDE + x - 1]) != 1 ||
                (y < w->size[1] / 2 && (unsigned char)(p[(480 + y) * STRIDE + x] - p[(480 + y) * STRIDE + x - 1]) != 5)) {
                fprintf(stderr, "fake_screen=ABUSE wrong pixel %d,%d\n", x, y);
                return -1;
            }
    }
#endif
    if (w->posts++ % 10 == 0 && dir != NULL) {
        snprintf(path, sizeof(path), "%s/last.nv12", dir);
        snprintf(tmp, sizeof(tmp), "%s/last.tmp", dir);
        if ((f = fopen(tmp, "wb")) != NULL) {
            for (y = 0; y < w->size[1]; y++)
                fwrite(p + y * STRIDE, 1, (size_t)w->size[0], f);
            for (y = 0; y < w->size[1] / 2; y++)
                fwrite(p + (480 + y) * STRIDE, 1, (size_t)w->size[0], f);
            fclose(f);
            rename(tmp, path);
        }
        note(w);
    }
    return 0;
}
