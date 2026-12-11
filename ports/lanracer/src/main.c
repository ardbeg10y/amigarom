#define _POSIX_C_SOURCE 200809L
#include "lanracer.h"
#include "wire.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef __AROS__
#include <proto/dos.h>
#include <proto/exec.h>
#else
#include <signal.h>
#include <termios.h>
#include <unistd.h>
#endif

typedef struct {
    unsigned lane, power;
    int automatic;
    const lanracer_view *view;
#ifdef __AROS__
    BPTR input;
#else
    struct termios previous;
#endif
} controller;

static controller *window_control;
static void poll_window(controller *control);

#ifdef __AROS__
static int cancelled;
#else
static volatile sig_atomic_t cancelled;

static void on_interrupt(int signal_number) {
    (void)signal_number;
    cancelled = 1;
}
#endif

int platform_cancelled(void) {
#ifdef __AROS__
    if (SetSignal(0, 0) & SIGBREAKF_CTRL_C) return 1;
#endif
    if (window_control) poll_window(window_control);
    return cancelled;
}

void platform_delay(unsigned ticks) {
#ifdef __AROS__
    Delay(ticks);
#else
    struct timespec interval = {0, (long)ticks * 20000000L};
    (void)nanosleep(&interval, NULL);
#endif
}

static int open_controller(controller *control, int automatic, unsigned driver, const lanracer_view *view) {
    control->automatic = automatic;
    control->lane = driver ? 2u : 0u;
    control->power = COAST;
    control->view = view;
    if (view || automatic) return 1;
#ifdef __AROS__
    control->input = Input();
    return IsInteractive(control->input) && SetMode(control->input, 1);
#else
    struct termios raw;
    if (tcgetattr(STDIN_FILENO, &control->previous)) return 0;
    raw = control->previous;
    raw.c_lflag &= (tcflag_t)~(ICANON | ECHO);
    raw.c_cc[VMIN] = 0;
    raw.c_cc[VTIME] = 0;
    return !tcsetattr(STDIN_FILENO, TCSANOW, &raw);
#endif
}

static void close_controller(controller *control) {
    if (control->view || control->automatic) return;
#ifdef __AROS__
    (void)SetMode(control->input, 0);
#else
    (void)tcsetattr(STDIN_FILENO, TCSANOW, &control->previous);
#endif
}

static int read_key(controller *control, char *key) {
#ifdef __AROS__
    return WaitForChar(control->input, 0) && Read(control->input, key, 1) == 1;
#else
    (void)control;
    return read(STDIN_FILENO, key, 1) == 1;
#endif
}

static void apply_key(controller *control, char key) {
    switch (key) {
        case 'w': case 'W': control->power = ACCELERATE; break;
        case 's': case 'S': control->power = BRAKE; break;
        case 'x': case 'X': control->power = COAST; break;
        case '1': control->lane = 0; break;
        case '2': control->lane = 1; break;
        case '3': control->lane = 2; break;
        case 'a': case 'A': if (control->lane > 0) --control->lane; break;
        case 'd': case 'D': if (control->lane < LANES - 1u) ++control->lane; break;
        case 'q': case 'Q': case 3: cancelled = 1; break;
    }
}

static void poll_window(controller *control) {
    for (unsigned i = 0; i < 32; ++i) {
        char key;
        int result = control->view->poll(control->view->context, &key);
        if (result < 0) cancelled = 1;
        if (result <= 0) break;
        apply_key(control, key);
    }
}

static uint8_t driver_input(controller *control, const race_car *car, unsigned driver) {
    if (control->view) poll_window(control);
    if (control->automatic) return race_auto_input(car, driver);
    if (!control->view) {
        for (unsigned i = 0; i < 32; ++i) {
            char key;
            if (!read_key(control, &key)) break;
            apply_key(control, key);
        }
    }
    return race_make_input(control->lane, control->power);
}

static void display(const race_state *state, unsigned driver) {
    race_gate gate;
    const race_car *car = &state->car[driver];
    printf("%3u  RED %4u  BLUE %4u  You: lane %u speed %3u", (unsigned)state->tick,
        (unsigned)state->car[0].distance, (unsigned)state->car[1].distance,
        (unsigned)car->lane + 1u, (unsigned)car->speed);
    if (race_next_gate(car, &gate)) {
        printf("  Next gate: %u, lane %u", (unsigned)gate.distance, (unsigned)gate.lane + 1u);
    }
    putchar('\n');
    fflush(stdout);
}

static const char *message(scr_tcp *tcp, int peer, wire_type type, uint16_t tick, int send) {
    wire_frame frame, expected;
    const char *error;
    wire_message(&expected, type, tick, 0);
    if (send) frame = expected;
    error = wire_transfer(tcp, peer, &frame, send);
    if (error) return error;
    if (!wire_equals(&frame, &expected)) return "unexpected race protocol message";
    return NULL;
}

static const char *drive(scr_tcp *tcp, int peer, int host, controller *control) {
    const unsigned driver = host ? 0u : 1u;
    const char *error;
    race_state state;
    uint32_t digest = UINT32_C(2166136261);
    error = message(tcp, peer, HELLO, 0, host);
    if (!error) error = message(tcp, peer, READY, 0, !host);
    if (error) goto done;

    race_init(&state);
    if (control->view && !control->view->present(control->view->context, &state, driver)) {
        return "cannot display race";
    }
    printf("LANRACE_START role=%s course=Switchyard distance=%d gates=%d\n",
        host ? "HOST" : "GUEST", COURSE_LENGTH, GATES);
    if (!control->view && !control->automatic) puts("W accelerate, S brake, X coast, 1/2/3 or A/D choose lane, Q quit.");
    fflush(stdout);

    while (!race_done(&state)) {
        wire_frame frame, expected;
        uint16_t next_tick = (uint16_t)(state.tick + 1u);
        uint8_t input, red, blue;
        if (host) platform_delay(5);
        input = driver_input(control, &state.car[driver], driver);
        if (host) {
            error = wire_transfer(tcp, peer, &frame, 0);
            if (error) goto done;
            red = input;
            blue = frame.bytes[22];
            wire_message(&expected, INPUT, next_tick, blue);
            if (!wire_equals(&frame, &expected)) { error = "invalid client input frame"; goto done; }
        } else {
            blue = input;
            wire_message(&frame, INPUT, next_tick, blue);
            error = wire_transfer(tcp, peer, &frame, 1);
            if (error) goto done;
            error = wire_transfer(tcp, peer, &frame, 0);
            if (error) goto done;
            red = frame.bytes[22];
        }
        if (!race_step(&state, red, blue)) { error = "invalid driving input"; goto done; }
        wire_state(&expected, &state, red, blue);
        if (host) {
            error = wire_transfer(tcp, peer, &expected, 1);
            if (error) goto done;
        } else if (!wire_equals(&frame, &expected)) {
            error = "race state mismatch";
            goto done;
        }
        for (unsigned i = 0; i < FRAME_BYTES; ++i) digest = (digest ^ expected.bytes[i]) * UINT32_C(16777619);
        if (control->view && !race_done(&state) && !control->view->present(control->view->context, &state, driver)) {
            return "cannot display race";
        }
        if (!control->view && !control->automatic && (state.tick % 5u == 0 || race_done(&state))) display(&state, driver);
    }
    error = message(tcp, peer, RESULT_ACK, state.tick, !host);
    if (!error) error = message(tcp, peer, CONFIRMED, state.tick, host);
    if (!error && control->view && !control->view->present(control->view->context, &state, driver)) {
        error = "cannot display race result";
    }
    if (!error) {
        static const char *const winner[] = {"RED", "BLUE", "TIE", "NONE"};
        printf("LANRACE_COMPLETE role=%s ticks=%u finish=%u,%u distance=%u,%u gates=%u,%u winner=%s digest=%08lx\n",
            host ? "HOST" : "GUEST", (unsigned)state.tick,
            (unsigned)state.car[0].finish, (unsigned)state.car[1].finish,
            (unsigned)state.car[0].distance, (unsigned)state.car[1].distance,
            (unsigned)state.car[0].passed_gates, (unsigned)state.car[1].passed_gates,
            winner[race_winner(&state)], (unsigned long)digest);
        fflush(stdout);
    }
done:
    return error;
}

static unsigned read_decimal(const char **text, unsigned max_digits, unsigned *value) {
    const char *cursor = *text;
    unsigned count = 0;
    *value = 0;
    while (count < max_digits && *cursor >= '0' && *cursor <= '9') {
        *value = *value * 10u + (unsigned)(*cursor++ - '0');
        ++count;
    }
    *text = cursor;
    return count;
}

int lanracer_endpoint(const char *address, const char *port, uint32_t *ip, uint16_t *number) {
    uint32_t result = 0;
    unsigned value;
    for (unsigned i = 0; i < 4; ++i) {
        if (!read_decimal(&address, 3, &value) || value > 255u || *address != (i == 3 ? '\0' : '.')) return 0;
        result = (result << 8) | value;
        if (i < 3) ++address;
    }
    if (!read_decimal(&port, 5, &value) || *port || !value || value > 65535u) return 0;
    *ip = result;
    *number = (uint16_t)value;
    return 1;
}

static const char *connect_peer(scr_tcp *tcp, int host, uint32_t address, uint16_t port, int *peer) {
    int listener = -1;
    scr_tcp_result status;
    time_t start = time(NULL);
    if (host) {
        listener = scr_tcp_listen(tcp, address, port, NULL);
        if (listener < 0) return "cannot listen on requested address";
        puts("LANRACE_READY");
        fflush(stdout);
        status = scr_tcp_accept(tcp, listener, peer);
    } else {
        status = scr_tcp_connect(tcp, address, port, peer);
    }
    while (!platform_cancelled() && status == SCR_TCP_PENDING && difftime(time(NULL), start) < 60) {
        platform_delay(1);
        status = host ? scr_tcp_accept(tcp, listener, peer) : scr_tcp_connected(tcp, *peer);
    }
    scr_tcp_close_socket(tcp, listener);
    if (platform_cancelled()) return "race cancelled";
    if (status == SCR_TCP_PENDING) return "connection timed out";
    return status == SCR_TCP_OK ? NULL : "connection failed";
}

const char *lanracer_play(int host, uint32_t address, uint16_t port, int automatic,
    const lanracer_view *view) {
    int peer = -1;
    scr_tcp *tcp;
    const char *error;
    controller control;
#ifndef __AROS__
    void (*previous_signal)(int);
#endif
    cancelled = 0;
    tcp = scr_tcp_open();
    if (!tcp) return "socket service unavailable";
#ifndef __AROS__
    previous_signal = signal(SIGINT, on_interrupt);
#endif
    if (view && !view->present(view->context, NULL, host ? 0u : 1u)) {
        error = "cannot open race view";
    } else {
        if (view) {
            (void)open_controller(&control, automatic, host ? 0u : 1u, view);
            window_control = &control;
        }
        error = connect_peer(tcp, host, address, port, &peer);
        if (!error) {
            if (!view && !open_controller(&control, automatic, host ? 0u : 1u, NULL)) {
                error = "interactive console required";
            } else {
                error = drive(tcp, peer, host, &control);
                close_controller(&control);
            }
        }
        window_control = NULL;
    }
    scr_tcp_close_socket(tcp, peer);
    scr_tcp_close(tcp);
#ifndef __AROS__
    if (previous_signal != SIG_ERR) (void)signal(SIGINT, previous_signal);
#endif
    return error;
}

int lanracer_run(int argc, char **argv, const lanracer_view *view) {
    uint32_t address;
    uint16_t port;
    const char *error;
    if ((argc != 4 && argc != 5) || (strcmp(argv[1], "host") && strcmp(argv[1], "join")) ||
        (argc == 5 && strcmp(argv[4], "AUTO")) || !lanracer_endpoint(argv[2], argv[3], &address, &port)) {
        fprintf(stderr, "Usage: %s host|join IPv4-address port [AUTO]\n", argv[0]);
        return 20;
    }
    error = lanracer_play(!strcmp(argv[1], "host"), address, port, argc == 5, view);
    if (error) {
        fprintf(stderr, "LANRACE_ERROR %s\n", error);
        return 20;
    }
    return 0;

}
