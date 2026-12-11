#ifndef SCR_TCP_H
#define SCR_TCP_H

#include <stddef.h>
#include <stdint.h>

typedef struct scr_tcp scr_tcp;

typedef enum {
    SCR_TCP_OK, SCR_TCP_PENDING, SCR_TCP_CLOSED, SCR_TCP_ERROR
} scr_tcp_result;

/* AROS callers use the context and descriptors from the opening task.
 * Close all descriptors before destroying their context. IPv4 addresses
 * and ports are host order (127.0.0.1 is 0x7f000001). */
scr_tcp *scr_tcp_open(void);
void scr_tcp_close(scr_tcp *tcp);
void scr_tcp_close_socket(scr_tcp *tcp, int socket_fd);
int scr_tcp_listen(scr_tcp *tcp, uint32_t address, uint16_t port, uint16_t *bound_port);
scr_tcp_result scr_tcp_accept(scr_tcp *tcp, int listener, int *peer);
scr_tcp_result scr_tcp_connect(scr_tcp *tcp, uint32_t address, uint16_t port, int *peer);
scr_tcp_result scr_tcp_connected(scr_tcp *tcp, int peer);

/* Single nonblocking transfer. The caller manages message framing and
 * resumes at the returned byte count after a short transfer. */
scr_tcp_result scr_tcp_read(scr_tcp *tcp, int peer, void *data, size_t length, size_t *count);
scr_tcp_result scr_tcp_write(scr_tcp *tcp, int peer, const void *data, size_t length, size_t *count);

#endif
