/* test_wifi_link_host.c's AF_UNIX side (the system's socket headers do not mix with lwIP's).
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 */
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

int unix_serve(const char* path)
{
    struct sockaddr_un a;
    int l = socket(AF_UNIX, SOCK_STREAM, 0), c;
    memset(&a, 0, sizeof(a));
    a.sun_family = AF_UNIX;
    snprintf(a.sun_path, sizeof(a.sun_path), "%s", path);
    if (l < 0 || bind(l, (struct sockaddr*)&a, sizeof(a)) < 0 || listen(l, 1) < 0)
        return -1;
    c = accept(l, 0, 0);
    close(l);
    return c;
}

int unix_write(int fd, const void* b, unsigned n)
{
    const unsigned char* p = (const unsigned char*)b;
    while (n) {
        const ssize_t r = write(fd, p, n);
        if (r <= 0)
            return -1;
        p += r;
        n -= (unsigned)r;
    }
    return 0;
}

int unix_read(int fd, void* b, unsigned n)
{
    const ssize_t r = read(fd, b, n);
    return r < 0 ? 0 : (int)r;
}
