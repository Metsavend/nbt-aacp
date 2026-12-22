/* lwIP TCP socket helpers for Wireless Android Auto (separate TU so lwip/sockets.h never collides with sys/socket.h).
 * SPDX-License-Identifier: GPL-3.0-only
 */
#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "lwip/inet.h"
#include "lwip/sockets.h"
#include "lwip/tcpip.h"

int aa_tcp_listen(unsigned short port)
{
    int fd = lwip_socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in a;
    struct timeval tv;
    int one = 1;
    if (fd < 0)
        return -1;
    lwip_setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    tv.tv_sec = 0;
    tv.tv_usec = 500000;
    lwip_setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    memset(&a, 0, sizeof(a));
    a.sin_len = sizeof(a);
    a.sin_family = AF_INET;
    a.sin_port = lwip_htons(port);
    a.sin_addr.s_addr = lwip_htonl(INADDR_ANY);
    if (lwip_bind(fd, (struct sockaddr*)&a, sizeof(a)) < 0 || lwip_listen(fd, 2) < 0) {
        lwip_close(fd);
        return -1;
    }
    return fd;
}

int aa_tcp_accept(int lfd, unsigned char peer_ip[4], unsigned short* peer_port)
{
    struct sockaddr_in peer;
    socklen_t plen = sizeof(peer);
    int fd = lwip_accept(lfd, (struct sockaddr*)&peer, &plen);
    if (fd < 0)
        return -1;
    if (peer_ip)
        memcpy(peer_ip, &peer.sin_addr, 4);
    if (peer_port)
        *peer_port = lwip_ntohs(peer.sin_port);
    return fd;
}

int aa_tcp_connect(const unsigned char ip[4], unsigned short port)
{
    int fd = lwip_socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in a;
    struct timeval tv;
    if (fd < 0)
        return -1;
    tv.tv_sec = 1;
    tv.tv_usec = 500000;
    lwip_setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    lwip_setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    memset(&a, 0, sizeof(a));
    a.sin_len = sizeof(a);
    a.sin_family = AF_INET;
    a.sin_port = lwip_htons(port);
    memcpy(&a.sin_addr, ip, 4);
    if (lwip_connect(fd, (struct sockaddr*)&a, sizeof(a)) < 0) {
        lwip_close(fd);
        return -1;
    }
    return fd;
}

void aa_tcp_setup_session(int fd)
{
    int one = 1;
    struct timeval tv;
    lwip_setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
    tv.tv_sec = 20;
    tv.tv_usec = 0;
    lwip_setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    tv.tv_sec = 15;
    tv.tv_usec = 0;
    lwip_setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
}

int aa_tcp_transfer(void* context, int input, unsigned char* data, unsigned* size)
{
    int fd = *(int*)context;
    if (fd < 0 || !*size || *size > 65536)
        return 0;
    if (input) {
        int r;
        do {
            r = lwip_recv(fd, data, *size, 0);
        } while (r < 0 && errno == EINTR);
        if (r <= 0) {
            printf("AA_WIFI_IN_FAILED r=%d errno=%d\n", r, errno);
            return 0;
        }
        *size = (unsigned)r;
        return 1;
    } else {
        unsigned off = 0;
        while (off < *size) {
            int r;
            do {
                r = lwip_send(fd, data + off, *size - off, 0);
            } while (r < 0 && errno == EINTR);
            if (r <= 0) {
                printf("AA_WIFI_OUT_FAILED r=%d errno=%d\n", r, errno);
                return 0;
            }
            off += (unsigned)r;
        }
        return 1;
    }
}

void aa_tcp_close(int fd)
{
    if (fd >= 0)
        lwip_close(fd);
}

int aa_tcp_recv_tmo(int fd, void* buf, int len, int ms)
{
    struct timeval tv;
    int r;
    tv.tv_sec = ms / 1000;
    tv.tv_usec = (ms % 1000) * 1000;
    lwip_setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    r = lwip_recv(fd, buf, (size_t)len, 0);
    if (r < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == ETIMEDOUT || errno == EINTR))
        return -2;
    return r;
}

int aa_tcp_send_all(int fd, const void* buf, int len)
{
    const unsigned char* p = (const unsigned char*)buf;
    int off = 0;
    while (off < len) {
        int r = lwip_send(fd, p + off, (size_t)(len - off), 0);
        if (r < 0 && errno == EINTR)
            continue;
        if (r <= 0)
            return -1;
        off += r;
    }
    return 0;
}

void aa_tcp_set_nodelay(int fd)
{
    int one = 1;
    lwip_setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
}
