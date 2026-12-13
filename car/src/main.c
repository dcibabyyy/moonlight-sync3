/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "app.h"

#include <signal.h>
#include <stdio.h>
#include <string.h>

const char *data_dir = "/fs/images/fmods_apps_data/Moonlight/data";
const char *run_dir = "/fs/tmpfs/moonlight";

/* Moonlight's threads are made with the system's default stack, 128 KB on
 * QNX. Opus and TLS deserve more; the linker sends every pthread_create
 * here (-Wl,--wrap=pthread_create). */
int __real_pthread_create(pthread_t *t, const pthread_attr_t *attr, void *(*run)(void *), void *arg);
int __wrap_pthread_create(pthread_t *t, const pthread_attr_t *attr, void *(*run)(void *), void *arg);
int __wrap_pthread_create(pthread_t *t, const pthread_attr_t *attr, void *(*run)(void *), void *arg)
{
    pthread_attr_t big;
    int rc;

    if (attr != NULL || pthread_attr_init(&big) != 0)
        return __real_pthread_create(t, attr, run, arg);
    (void)pthread_attr_setstacksize(&big, 512 * 1024);
    rc = __real_pthread_create(t, &big, run, arg);
    pthread_attr_destroy(&big);
    return rc;
}

/* moonlight <data directory> <run directory> */
int main(int argc, char **argv)
{
    char err[200] = "";
    int i;

    if (argc > 1)
        data_dir = argv[1];
    if (argc > 2)
        run_dir = argv[2];
    signal(SIGPIPE, SIG_IGN);
    say("moonlight=%s", ML_VERSION);
    /* Right after the car starts, /dev/urandom may not be there yet. Without
     * it the app still opens, and says why nothing can be paired. */
    for (i = 0; net_init(err, sizeof(err)) != 0 && i < 30; i++) {
        say("random=waiting %s", err);
        sleep_ms(1000);
    }
    return server_run();
}
