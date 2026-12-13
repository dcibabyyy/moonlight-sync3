/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef ML_STREAM_H
#define ML_STREAM_H

#include "app.h"

int stream_start(struct host *h, const struct settings *set, int app, const volatile int *cancel,
                 char *err, size_t n);
void stream_interrupt(void);            /* while stream_start() runs */
void stream_stop(void);                 /* after stream_start() returned 0 */
int stream_ended(char *why, size_t n);  /* 0 going on, 1 the PC closed it, 2 the line broke */
int stream_leave(void);                 /* Start+Select+LB+RB were held */
int stream_live(void);
void stream_mouse(char what, int x, int y);     /* d down, m move, u up, r right click */
void stream_key(int vk, int alt);       /* a Windows virtual key, with Alt when asked */
void stream_json(struct buf *out);

#endif
