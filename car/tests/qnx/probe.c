/* SPDX-License-Identifier: GPL-3.0-or-later
 * On the emulated QNX: asks the running service a few things over HTTP. */
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    char text[8192];
    int i;

    for (i = 1; i < argc; i++) {
        struct sockaddr_in at;
        int fd, n, have = 0;

        if (argv[i][0] != '/') {
            sleep((unsigned)(argv[i][0] - '0'));
            continue;
        }
        fd = socket(AF_INET, SOCK_STREAM, 0);
        memset(&at, 0, sizeof(at));
        at.sin_family = AF_INET;
        at.sin_port = htons(47811);
        at.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (fd == -1 || connect(fd, (struct sockaddr *)&at, sizeof(at)) == -1) {
            perror("probe");
            return 1;
        }
        n = snprintf(text, sizeof(text), "GET %s HTTP/1.0\r\n\r\n", argv[i]);
        (void)write(fd, text, (size_t)n);
        while (have < (int)sizeof(text) - 1 &&
               (n = read(fd, text + have, sizeof(text) - 1 - (size_t)have)) > 0)
            have += n;
        text[have] = '\0';
        close(fd);
        printf("%s => %s\n", argv[i], strstr(text, "\r\n\r\n") ? strstr(text, "\r\n\r\n") + 4 : "?");
        fflush(stdout);
    }
    return 0;
}
