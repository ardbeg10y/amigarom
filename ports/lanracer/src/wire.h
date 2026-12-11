#ifndef LANRACER_WIRE_H
#define LANRACER_WIRE_H

#include "race.h"
#include "scr_tcp.h"

enum { FRAME_BYTES = 24 };
typedef enum { HELLO = 1, READY, INPUT, STATE, RESULT_ACK, CONFIRMED } wire_type;

typedef struct { uint8_t bytes[FRAME_BYTES]; } wire_frame;

void wire_message(wire_frame *frame, wire_type type, uint16_t tick, uint8_t input);
void wire_state(wire_frame *frame, const race_state *state, uint8_t host, uint8_t guest);
int wire_equals(const wire_frame *a, const wire_frame *b);
const char *wire_transfer(scr_tcp *tcp, int peer, wire_frame *frame, int sending);
void platform_delay(unsigned ticks);
int platform_cancelled(void);

#endif
