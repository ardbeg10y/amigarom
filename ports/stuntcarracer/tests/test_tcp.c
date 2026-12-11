#include "scr_tcp.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef __AROS__
#include <proto/dos.h>
#endif

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "TCP check failed at line %d\n", __LINE__); goto done; } } while (0)

/* Intentionally split writes and reads to check stream semantics. */
static int exchange(scr_tcp *tcp, int sender, int receiver) {
    const uint8_t data[] = {1, 2, 3, 0, 0x80, 0xff};
    uint8_t received[sizeof(data)];
    size_t sent = 0, read = 0;
    time_t started = time(NULL);
    while (read < sizeof(data) && difftime(time(NULL), started) < 5) {
        size_t count;
        scr_tcp_result status;
        if (sent < sizeof(data)) {
            status = scr_tcp_write(tcp, sender, data + sent, 1, &count);
            if (status != SCR_TCP_OK && status != SCR_TCP_PENDING) return 0;
            sent += count;
        }
        status = scr_tcp_read(tcp, receiver, received + read, sizeof(received) - read, &count);
        if (status != SCR_TCP_OK && status != SCR_TCP_PENDING) return 0;
        read += count;
    }
    return read == sizeof(data) && !memcmp(received, data, sizeof(data));
}

static int loopback_test(void) {
    const uint32_t loopback = UINT32_C(0x7f000001);
    scr_tcp *tcp = scr_tcp_open();
    int listener = -1, client = -1, server = -1, result = 20;
    uint16_t port;
    scr_tcp_result connecting, accepting;
    size_t count;
    uint8_t byte;
    time_t started;
    if (!tcp) {
        puts("TCP unavailable: could not open socket library or allocate context");
        return result;
    }
    listener = scr_tcp_listen(tcp, loopback, 0, &port);
    CHECK(listener >= 0 && port);
    CHECK(scr_tcp_accept(tcp, listener, &server) == SCR_TCP_PENDING && server < 0);
    connecting = scr_tcp_connect(tcp, loopback, port, &client);
    CHECK(client >= 0);
    started = time(NULL);
    do {
        accepting = server < 0 ? scr_tcp_accept(tcp, listener, &server) : SCR_TCP_OK;
        if (connecting == SCR_TCP_PENDING) connecting = scr_tcp_connected(tcp, client);
        CHECK(accepting != SCR_TCP_ERROR && connecting != SCR_TCP_ERROR);
    } while ((accepting == SCR_TCP_PENDING || connecting == SCR_TCP_PENDING) &&
        difftime(time(NULL), started) < 5);
    CHECK(server >= 0 && connecting == SCR_TCP_OK);
    CHECK(scr_tcp_read(tcp, server, &byte, 1, &count) == SCR_TCP_PENDING && !count);
    CHECK(exchange(tcp, client, server) && exchange(tcp, server, client));
    scr_tcp_close_socket(tcp, client);
    client = -1;
    started = time(NULL);
    do {
        accepting = scr_tcp_read(tcp, server, &byte, 1, &count);
    } while (accepting == SCR_TCP_PENDING && difftime(time(NULL), started) < 5);
    CHECK(accepting == SCR_TCP_CLOSED && !count);
    puts("TCP loopback passed: listen, connect, byte exchange and peer close");
    result = 0;
done:
    scr_tcp_close_socket(tcp, server);
    scr_tcp_close_socket(tcp, client);
    scr_tcp_close_socket(tcp, listener);
    scr_tcp_close(tcp);
    return result;
}

static void poll_delay(void) {
#ifdef __AROS__
    Delay(1);
#endif
}

static int parse_address(const char *text, uint32_t *address) {
    unsigned a, b, c, d;
    char trailing;
    if (sscanf(text, "%3u.%3u.%3u.%3u%c", &a, &b, &c, &d, &trailing) != 4 ||
        a > 255 || b > 255 || c > 255 || d > 255) return 0;
    *address = (uint32_t)a << 24 | (uint32_t)b << 16 | (uint32_t)c << 8 | (uint32_t)d;
    return 1;
}

enum { PAYLOAD_BYTES = 8193, PEER_TIMEOUT = 30 };

static int peer_transfer(scr_tcp *tcp, int peer, int sending, unsigned tag) {
    static uint8_t expected[PAYLOAD_BYTES], received[PAYLOAD_BYTES];
    size_t offset = 0;
    time_t started = time(NULL);
    for (size_t i = 0; i < sizeof(expected); ++i) {
        expected[i] = (uint8_t)(i * 37u + (i >> 8) * 19u + tag);
    }
    while (offset < sizeof(expected)) {
        size_t count;
        scr_tcp_result status = sending
            ? scr_tcp_write(tcp, peer, expected + offset, sizeof(expected) - offset, &count)
            : scr_tcp_read(tcp, peer, received + offset, sizeof(received) - offset, &count);
        if (status == SCR_TCP_OK) offset += count;
        else if (status != SCR_TCP_PENDING || difftime(time(NULL), started) >= PEER_TIMEOUT) return 0;
        else poll_delay();
    }
    return sending || !memcmp(expected, received, sizeof(expected));
}

static int peer_test(int server, uint32_t address, uint16_t port) {
    scr_tcp *tcp = scr_tcp_open();
    int listener = -1, peer = -1, result = 20;
    scr_tcp_result status;
    time_t started;
    if (!tcp) {
        puts("TCP unavailable: could not open socket library or allocate context");
        return result;
    }
    if (server) {
        listener = scr_tcp_listen(tcp, address, port, NULL);
        CHECK(listener >= 0);
        puts("TCP peer READY");
        fflush(stdout);
        started = time(NULL);
        do {
            status = scr_tcp_accept(tcp, listener, &peer);
            if (status == SCR_TCP_PENDING) poll_delay();
        } while (status == SCR_TCP_PENDING && difftime(time(NULL), started) < PEER_TIMEOUT);
    } else {
        started = time(NULL);
        status = scr_tcp_connect(tcp, address, port, &peer);
        while (status == SCR_TCP_PENDING && difftime(time(NULL), started) < PEER_TIMEOUT) {
            poll_delay();
            status = scr_tcp_connected(tcp, peer);
        }
    }
    CHECK(status == SCR_TCP_OK && peer >= 0);
    CHECK(peer_transfer(tcp, peer, !server, 129));
    CHECK(peer_transfer(tcp, peer, server, 203));
    if (server) {
        uint8_t byte;
        size_t count;
        started = time(NULL);
        do {
            status = scr_tcp_read(tcp, peer, &byte, 1, &count);
            if (status == SCR_TCP_PENDING) poll_delay();
        } while (status == SCR_TCP_PENDING && difftime(time(NULL), started) < PEER_TIMEOUT);
        CHECK(status == SCR_TCP_CLOSED && !count);
    }
    printf("TCP peer PASS %s: %d bytes sent and verified in each direction%s\n",
        server ? "server" : "client", PAYLOAD_BYTES, server ? ", peer EOF" : "");
    result = 0;
done:
    scr_tcp_close_socket(tcp, peer);
    scr_tcp_close_socket(tcp, listener);
    scr_tcp_close(tcp);
    return result;
}

int main(int argc, char **argv) {
    uint32_t address;
    unsigned long port;
    char *end;
    if (argc == 1) return loopback_test();
    if (argc == 4 && (!strcmp(argv[1], "listen") || !strcmp(argv[1], "connect")) &&
        parse_address(argv[2], &address)) {
        port = strtoul(argv[3], &end, 10);
        if (end != argv[3] && !*end && port > 0 && port <= 65535) {
            return peer_test(!strcmp(argv[1], "listen"), address, (uint16_t)port);
        }
    }
    fputs("Usage: scr-tcp-test [listen|connect address port]\n", stderr);
    return 20;
}
