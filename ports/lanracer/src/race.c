#include "race.h"

#include <string.h>

static const race_gate gates[GATES] = {
    {950, 1}, {1690, 2}, {3070, 0}, {3800, 1},
    {4920, 0}, {6340, 2}, {7110, 1}, {8500, 0},
};

const race_gate *race_course(void) {
    return gates;
}

void race_init(race_state *state) {
    memset(state, 0, sizeof(*state));
    state->car[1].lane = 2;
}

uint8_t race_make_input(unsigned lane, unsigned power) {
    return (uint8_t)(lane * 4u + power);
}

static int input_valid(uint8_t input) {
    return (input >> 2) < LANES && (input & 3u) <= BRAKE;
}

int race_next_gate(const race_car *car, race_gate *gate) {
    if (car->passed_gates >= GATES) return 0;
    *gate = gates[car->passed_gates];
    return 1;
}

uint8_t race_auto_input(const race_car *car, unsigned driver) {
    race_gate gate;
    unsigned lane = car->lane;
    if (race_next_gate(car, &gate) && gate.distance - car->distance < 420) {
        lane = gate.lane;
        /* Give the two demonstration drivers different driving policies. */
        if (driver == 1 && car->passed_gates % 3u == 1) lane = (lane + 1u) % LANES;
    }
    return race_make_input(lane, ACCELERATE);
}

static void move_car(race_car *car, uint8_t control, uint16_t tick) {
    static const int acceleration[] = {-2, 4, -10};
    unsigned distance;
    unsigned lane = control >> 2;
    int speed;
    race_gate gate;
    if (car->finish) return;
    speed = (int)car->speed + acceleration[control & 3u];
    if (car->lane < lane) ++car->lane;
    if (car->lane > lane) --car->lane;
    if (speed < 0) speed = 0;
    if (speed > RACE_MAX_SPEED) speed = RACE_MAX_SPEED;
    distance = (unsigned)car->distance + (unsigned)speed;
    if (race_next_gate(car, &gate) && distance >= gate.distance) {
        ++car->passed_gates;
        if (car->lane == gate.lane) {
            speed += 9;
            if (speed > RACE_MAX_SPEED) speed = RACE_MAX_SPEED;
        } else {
            speed -= 24;
            if (speed < 0) speed = 0;
        }
    }
    if (distance >= COURSE_LENGTH) {
        distance = COURSE_LENGTH;
        speed = 0;
        car->finish = tick;
    }
    car->distance = (uint16_t)distance;
    car->speed = (uint8_t)speed;
}

int race_done(const race_state *state) {
    return state->tick >= RACE_LIMIT || (state->car[0].finish && state->car[1].finish);
}

int race_step(race_state *state, uint8_t host, uint8_t guest) {
    if (race_done(state) || !input_valid(host) || !input_valid(guest)) return 0;
    ++state->tick;
    move_car(&state->car[0], host, state->tick);
    move_car(&state->car[1], guest, state->tick);
    return 1;
}

unsigned race_winner(const race_state *state) {
    unsigned red = state->car[0].finish, blue = state->car[1].finish;
    if (!red && !blue) return 3;
    if (red == blue) return 2;
    return red && (!blue || red < blue) ? 0u : 1u;
}
