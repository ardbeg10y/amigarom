#include "scr_tcp.h"

#include <errno.h>
#include <limits.h>
#include <netinet/in.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <sys/socket.h>

#ifdef __AROS__
#include <proto/exec.h>
#include <proto/bsdsocket.h>
#define SOCKET_BASE(tcp) struct Library *SocketBase = (tcp)->base
#define SOCKET_ERROR() ((int)Errno())
#define CLOSE_SOCKET(fd) CloseSocket(fd)
#define NONBLOCK(fd, flag) IoctlSocket(fd, FIONBIO, (char *)(flag))
#define WRITABLE(n, set, timeout) WaitSelect(n, NULL, set, NULL, timeout, NULL)
#define WRITE_FLAGS 0
#define SOCKET_LENGTH(length) ((int)(length))
#else
#include <unistd.h>
#define SOCKET_BASE(tcp) ((void)(tcp))
#define SOCKET_ERROR() errno
#define CLOSE_SOCKET(fd) close(fd)
#define NONBLOCK(fd, flag) ioctl(fd, FIONBIO, flag)
#define WRITABLE(n, set, timeout) select(n, NULL, set, NULL, timeout)
#define WRITE_FLAGS MSG_NOSIGNAL
#define SOCKET_LENGTH(length) (length)
#endif

struct scr_tcp {
#ifdef __AROS__
    struct Library *base;
#else
    unsigned unused;
#endif
};

scr_tcp *scr_tcp_open(void) {
    scr_tcp *tcp = calloc(1, sizeof(*tcp));
#ifdef __AROS__
    if (!tcp) return NULL;
    tcp->base = OpenLibrary((CONST_STRPTR)"bsdsocket.library", 4);
    if (!tcp->base) {
        free(tcp);
        return NULL;
    }
#endif
    return tcp;
}

void scr_tcp_close(scr_tcp *tcp) {
    if (!tcp) return;
#ifdef __AROS__
    CloseLibrary(tcp->base);
#endif
    free(tcp);
}

void scr_tcp_close_socket(scr_tcp *tcp, int socket_fd) {
    if (!tcp || socket_fd < 0) return;
    SOCKET_BASE(tcp);
    (void)CLOSE_SOCKET(socket_fd);
}

static struct sockaddr_in endpoint(uint32_t address, uint16_t port) {
    struct sockaddr_in result = {0};
#ifdef __AROS__
    result.sin_len = sizeof(result);
#endif
    result.sin_family = AF_INET;
    result.sin_addr.s_addr = htonl(address);
    result.sin_port = htons(port);
    return result;
}

static int set_nonblocking(scr_tcp *tcp, int fd) {
    int enabled = 1;
    SOCKET_BASE(tcp);
    if (fd < 0) return -1;
    if (fd >= FD_SETSIZE || NONBLOCK(fd, &enabled) < 0) {
        (void)CLOSE_SOCKET(fd);
        return -1;
    }
    return fd;
}

static scr_tcp_result temporary_error(int error) {
    if (error == EINTR || error == EWOULDBLOCK || error == EAGAIN) return SCR_TCP_PENDING;
    return SCR_TCP_ERROR;
}

int scr_tcp_listen(scr_tcp *tcp, uint32_t address, uint16_t port, uint16_t *bound_port) {
    struct sockaddr_in addr = endpoint(address, port);
    socklen_t size = sizeof(addr);
    int fd;
    int reuse = 1;
    if (!tcp) return -1;
    SOCKET_BASE(tcp);
    fd = set_nonblocking(tcp, socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    if (fd < 0) return -1;
    /* Allow a rematch while the previous connection is in TIME_WAIT. */
    if (setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) < 0 ||
        bind(fd, (const struct sockaddr *)&addr, sizeof(addr)) < 0 || listen(fd, 1) < 0 ||
        (bound_port && getsockname(fd, (struct sockaddr *)&addr, &size) < 0)) {
        (void)CLOSE_SOCKET(fd);
        return -1;
    }
    if (bound_port) *bound_port = ntohs(addr.sin_port);
    return fd;
}

scr_tcp_result scr_tcp_accept(scr_tcp *tcp, int listener, int *peer) {
    int fd;
    if (!tcp || listener < 0 || !peer) return SCR_TCP_ERROR;
    SOCKET_BASE(tcp);
    fd = accept(listener, NULL, NULL);
    if (fd < 0) return temporary_error(SOCKET_ERROR());
    fd = set_nonblocking(tcp, fd);
    if (fd < 0) return SCR_TCP_ERROR;
    *peer = fd;
    return SCR_TCP_OK;
}

scr_tcp_result scr_tcp_connect(scr_tcp *tcp, uint32_t address, uint16_t port, int *peer) {
    struct sockaddr_in addr = endpoint(address, port);
    int fd, error;
    if (!tcp || !port || !peer) return SCR_TCP_ERROR;
    SOCKET_BASE(tcp);
    fd = set_nonblocking(tcp, socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    if (fd < 0) return SCR_TCP_ERROR;
    if (connect(fd, (const struct sockaddr *)&addr, sizeof(addr)) == 0) {
        *peer = fd;
        return SCR_TCP_OK;
    }
    error = SOCKET_ERROR();
    if (error == EINPROGRESS || temporary_error(error) == SCR_TCP_PENDING) {
        *peer = fd;
        return SCR_TCP_PENDING;
    }
    (void)CLOSE_SOCKET(fd);
    return SCR_TCP_ERROR;
}

scr_tcp_result scr_tcp_connected(scr_tcp *tcp, int peer) {
    struct timeval timeout = {0};
    fd_set write_set;
    int ready, error;
    socklen_t length = sizeof(error);
    if (!tcp || peer < 0 || peer >= FD_SETSIZE) return SCR_TCP_ERROR;
    SOCKET_BASE(tcp);
    FD_ZERO(&write_set);
    FD_SET((unsigned)peer, &write_set);
    ready = WRITABLE(peer + 1, &write_set, &timeout);
    if (ready < 0) return temporary_error(SOCKET_ERROR());
    if (!ready) return SCR_TCP_PENDING;
    if (getsockopt(peer, SOL_SOCKET, SO_ERROR, &error, &length) < 0 || error) return SCR_TCP_ERROR;
    return SCR_TCP_OK;
}

scr_tcp_result scr_tcp_read(scr_tcp *tcp, int peer, void *data, size_t length, size_t *count) {
    if (count) *count = 0;
    if (!tcp || peer < 0 || !data || !count || !length || length > INT_MAX) return SCR_TCP_ERROR;
    SOCKET_BASE(tcp);
    long received = recv(peer, data, SOCKET_LENGTH(length), 0);
    if (received < 0) return temporary_error(SOCKET_ERROR());
    if (!received) return SCR_TCP_CLOSED;
    *count = (size_t)received;
    return SCR_TCP_OK;
}

scr_tcp_result scr_tcp_write(scr_tcp *tcp, int peer, const void *data, size_t length, size_t *count) {
    if (count) *count = 0;
    if (!tcp || peer < 0 || !data || !count || !length || length > INT_MAX) return SCR_TCP_ERROR;
    SOCKET_BASE(tcp);
    long sent = send(peer, data, SOCKET_LENGTH(length), WRITE_FLAGS);
    if (sent < 0) return temporary_error(SOCKET_ERROR());
    if (!sent) return SCR_TCP_CLOSED;
    *count = (size_t)sent;
    return SCR_TCP_OK;
}
