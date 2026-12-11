#include "wire.h"

#include <string.h>
#include <time.h>

static void put16(uint8_t *out, uint16_t value) {
    out[0] = (uint8_t)(value >> 8);
    out[1] = (uint8_t)value;
}

void wire_message(wire_frame *frame, wire_type type, uint16_t tick, uint8_t input) {
    memset(frame, 0, sizeof(*frame));
    memcpy(frame->bytes, "LNR\1", 4);
    frame->bytes[4] = (uint8_t)type;
    put16(frame->bytes + 6, tick);
    frame->bytes[22] = input;
}

void wire_state(wire_frame *frame, const race_state *state, uint8_t host, uint8_t guest) {
    wire_message(frame, STATE, state->tick, host);
    frame->bytes[23] = guest;
    for (unsigned i = 0; i < 2; ++i) {
        const race_car *car = &state->car[i];
        put16(frame->bytes + 8 + 2u * i, car->distance);
        put16(frame->bytes + 12 + 2u * i, car->finish);
        frame->bytes[16u + i] = car->speed;
        frame->bytes[18u + i] = car->lane;
        frame->bytes[20u + i] = car->passed_gates;
    }
}

int wire_equals(const wire_frame *a, const wire_frame *b) {
    return !memcmp(a->bytes, b->bytes, FRAME_BYTES);
}

const char *wire_transfer(scr_tcp *tcp, int peer, wire_frame *frame, int sending) {
    time_t start = time(NULL);
    size_t offset = 0;
    while (offset < FRAME_BYTES) {
        size_t count;
        uint8_t *bytes = frame->bytes + offset;
        scr_tcp_result status;
        if (platform_cancelled()) return "race cancelled";
        status = sending
            ? scr_tcp_write(tcp, peer, bytes, FRAME_BYTES - offset, &count)
            : scr_tcp_read(tcp, peer, bytes, FRAME_BYTES - offset, &count);
        if (status == SCR_TCP_OK) {
            offset += count;
        } else if (status == SCR_TCP_PENDING) {
            if (difftime(time(NULL), start) >= 10) return "peer timed out";
            platform_delay(1);
        } else {
            return status == SCR_TCP_CLOSED ? "peer disconnected" : "TCP transfer failed";
        }
    }
    return NULL;
}
