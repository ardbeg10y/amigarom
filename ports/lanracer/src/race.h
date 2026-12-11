#ifndef LANRACER_RACE_H
#define LANRACER_RACE_H

#include <stdint.h>

enum { COURSE_LENGTH = 9500, RACE_LIMIT = 900, LANES = 3, GATES = 8 };
enum { COAST, ACCELERATE, BRAKE };
enum { RACE_MAX_SPEED = 112 };

typedef struct {
    uint16_t distance, finish;
    uint8_t speed, lane, passed_gates;
} race_car;

typedef struct {
    uint16_t tick;
    race_car car[2];
} race_state;

typedef struct { uint16_t distance; uint8_t lane; } race_gate;

void race_init(race_state *state);
int race_step(race_state *state, uint8_t host, uint8_t guest);
int race_done(const race_state *state);
unsigned race_winner(const race_state *state);
int race_next_gate(const race_car *car, race_gate *gate);
const race_gate *race_course(void);
uint8_t race_auto_input(const race_car *car, unsigned driver);
uint8_t race_make_input(unsigned lane, unsigned power);

#endif
