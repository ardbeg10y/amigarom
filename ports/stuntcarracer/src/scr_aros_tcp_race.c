#include "scr_aros_tcp_race.h"
#include "lanracer.h"
#include "scr_aros.h"
#include "scr_aros_course.h"
#include "scr_data.h"
#ifdef SCR_HAVE_AROS_GLA
#include "scr_aros_mesa.h"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <proto/dos.h>
#include <proto/exec.h>

typedef struct {
    scr_aros *window;
    scr_input input;
    uint8_t *pixels;
    int closed;
    int from_menu;
#ifdef SCR_HAVE_AROS_GLA
    scr_aros_mesa *mesa;
    int overhead;
    int mesa_unavailable;
    int mesa_visible;
#endif
} race_window;

enum {
    INK = 0xe4ecee, MUTED = 0x9caeb7, BACKGROUND = 0x10171d,
    PANEL = 0x1b2a34, ROAD = 0x202f39, EDGE = 0x49616e,
    MINT = 0x69eac7, RED = 0xff796f, BLUE = 0x64acff, AMBER = 0xffbd67
};

static void put_pixel(uint8_t *pixels, unsigned x, unsigned y, unsigned color) {
    uint8_t *pixel = pixels + (y * SWITCHYARD_WIDTH + x) * 3u;
    pixel[0] = (uint8_t)(color >> 16);
    pixel[1] = (uint8_t)(color >> 8);
    pixel[2] = (uint8_t)color;
}

typedef struct { int x, y; } pixel_point;

/* Callers place both endpoints inside the game frame. */
static void pixel_line(uint8_t *pixels, pixel_point start, pixel_point end, unsigned color) {
    int dx = end.x - start.x, dy = end.y - start.y;
    int steps = (abs(dx) > abs(dy) ? abs(dx) : abs(dy)) + 1;
    for (int i = 0; i <= steps; ++i) {
        put_pixel(pixels, (unsigned)(start.x + dx * i / steps),
            (unsigned)(start.y + dy * i / steps), color);
    }
}

static void fill(uint8_t *pixels, unsigned x, unsigned y, unsigned width,
    unsigned height, unsigned color) {
    unsigned left = x * SWITCHYARD_WIDTH / SCR_WIDTH;
    unsigned right = (x + width) * SWITCHYARD_WIDTH / SCR_WIDTH;
    unsigned top = y * SWITCHYARD_HEIGHT / SCR_HEIGHT;
    unsigned bottom = (y + height) * SWITCHYARD_HEIGHT / SCR_HEIGHT;
    if (right > SWITCHYARD_WIDTH) right = SWITCHYARD_WIDTH;
    if (bottom > SWITCHYARD_HEIGHT) bottom = SWITCHYARD_HEIGHT;
    for (unsigned row = top; row < bottom; ++row) {
        for (unsigned col = left; col < right; ++col) {
            put_pixel(pixels, col, row, color);
        }
    }
}

static const uint8_t letters[26][5] = {
    {0x7e,0x11,0x11,0x11,0x7e}, {0x7f,0x49,0x49,0x49,0x36}, {0x3e,0x41,0x41,0x41,0x22},
    {0x7f,0x41,0x41,0x22,0x1c}, {0x7f,0x49,0x49,0x49,0x41}, {0x7f,0x09,0x09,0x09,0x01},
    {0x3e,0x41,0x49,0x49,0x7a}, {0x7f,0x08,0x08,0x08,0x7f}, {0x41,0x41,0x7f,0x41,0x41},
    {0x20,0x40,0x41,0x3f,0x01}, {0x7f,0x08,0x14,0x22,0x41}, {0x7f,0x40,0x40,0x40,0x40},
    {0x7f,0x02,0x0c,0x02,0x7f}, {0x7f,0x04,0x08,0x10,0x7f}, {0x3e,0x41,0x41,0x41,0x3e},
    {0x7f,0x09,0x09,0x09,0x06}, {0x3e,0x41,0x51,0x21,0x5e}, {0x7f,0x09,0x19,0x29,0x46},
    {0x26,0x49,0x49,0x49,0x32}, {0x01,0x01,0x7f,0x01,0x01}, {0x3f,0x40,0x40,0x40,0x3f},
    {0x1f,0x20,0x40,0x20,0x1f}, {0x7f,0x20,0x18,0x20,0x7f}, {0x63,0x14,0x08,0x14,0x63},
    {0x03,0x04,0x78,0x04,0x03}, {0x61,0x51,0x49,0x45,0x43},
};
static const uint8_t digits[10][5] = {
    {0x3e,0x51,0x49,0x45,0x3e}, {0,0x42,0x7f,0x40,0}, {0x62,0x51,0x49,0x49,0x46},
    {0x22,0x41,0x49,0x49,0x36}, {0x18,0x14,0x12,0x7f,0x10}, {0x2f,0x49,0x49,0x49,0x31},
    {0x3e,0x49,0x49,0x49,0x32}, {0x01,0x71,0x09,0x05,0x03}, {0x36,0x49,0x49,0x49,0x36},
    {0x26,0x49,0x49,0x49,0x3e},
};

const uint8_t *scr_switchyard_glyph(char character) {
    static const uint8_t dash[] = {0,8,8,8,0}, slash[] = {0x40,0x30,8,6,1},
        dot[] = {0,0x60,0x60,0,0}, percent[] = {0x63,0x13,0x08,0x64,0x63};
    if (character >= 'A' && character <= 'Z') return letters[character - 'A'];
    if (character >= '0' && character <= '9') return digits[character - '0'];
    if (character == '-') return dash;
    if (character == '/') return slash;
    if (character == '.') return dot;
    if (character == '%') return percent;
    return NULL;
}

static void text_with_height(uint8_t *pixels, unsigned x, unsigned y, const char *label,
    unsigned scale, unsigned height, unsigned color) {
    for (; *label; ++label, x += 6u * scale) {
        const uint8_t *glyph = scr_switchyard_glyph(*label);
        if (!glyph) continue;
        for (unsigned col = 0; col < 5; ++col) {
            for (unsigned row = 0; row < 7; ++row) {
                if (glyph[col] & (1u << row)) {
                    unsigned top = row * height / 7u, bottom = (row + 1u) * height / 7u;
                    fill(pixels, x + col * scale, y + top, scale, bottom - top, color);
                }
            }
        }
    }
}

static void text(uint8_t *pixels, unsigned x, unsigned y, const char *label,
    unsigned scale, unsigned color) {
    text_with_height(pixels, x, y, label, scale, 7u * scale, color);
}

static int open_window(race_window *view, const char *title) {
    scr_aros_result status;
    view->pixels = malloc(SWITCHYARD_RGB_SIZE);
    if (!view->pixels) return 0;
    view->window = scr_aros_open_canvas(title, SWITCHYARD_WIDTH, SWITCHYARD_HEIGHT, &status);
    if (!view->window) {
        fprintf(stderr, "Window: %s\n", scr_aros_result_string(status));
        return 0;
    }
    uint16_t width, height;
    scr_aros_inner_size(view->window, &width, &height);
    printf("SWITCHYARD_WINDOW %ux%u\n", (unsigned)width, (unsigned)height);
    fflush(stdout);
    return 1;
}

static int draw_window(race_window *view) {
    return scr_aros_present_rgb(view->window, view->pixels, SWITCHYARD_RGB_SIZE) == SCR_AROS_OK;
}

static void close_window(race_window *view) {
#ifdef SCR_HAVE_AROS_GLA
    scr_aros_mesa_close(view->mesa);
#endif
    scr_aros_close(view->window);
    free(view->pixels);
}

static unsigned track_x(unsigned distance) {
    return 28u + distance * 264u / COURSE_LENGTH;
}

static void draw_course(uint8_t *pixels, const race_state *state, unsigned driver) {
    const race_gate *gates = race_course();
    enum {
        MAP_TOP = SWITCHYARD_VIEW_TOP + 16,
        LANE_HEIGHT = (161 - MAP_TOP) / LANES,
        MAP_HEIGHT = LANE_HEIGHT * LANES
    };
    fill(pixels, 25, MAP_TOP, 270, MAP_HEIGHT + 1, ROAD);
    for (unsigned lane = 0; lane < LANES; ++lane) {
        char name[] = {(char)('1' + lane), 0};
        unsigned y = MAP_TOP + lane * LANE_HEIGHT;
        text(pixels, 14, y + (LANE_HEIGHT - 7u) / 2u, name, 1, MUTED);
        fill(pixels, 25, y, 270, 1, EDGE);
    }
    fill(pixels, 25, MAP_TOP + MAP_HEIGHT, 270, 1, EDGE);
    fill(pixels, 28, MAP_TOP, 1, MAP_HEIGHT, EDGE);
    for (unsigned row = 0; row < MAP_HEIGHT; row += 3u) {
        fill(pixels, 290u + ((row / 3u) & 1u) * 2u, MAP_TOP + row, 2, 3, INK);
    }
    for (unsigned i = 0; i < GATES; ++i) {
        unsigned x = track_x(gates[i].distance), y = MAP_TOP + (unsigned)gates[i].lane * LANE_HEIGHT;
        unsigned color = i == state->car[driver].passed_gates ? MINT : EDGE;
        fill(pixels, x, MAP_TOP + 1, 1, MAP_HEIGHT - 1, EDGE);
        fill(pixels, x - 2u, y + 3u, 5, LANE_HEIGHT - 5, color);
    }
    for (unsigned i = 0; i < 2; ++i) {
        const race_car *car = &state->car[i];
        unsigned x = track_x(car->distance) - 5u;
        unsigned y = MAP_TOP + (unsigned)car->lane * LANE_HEIGHT + (LANE_HEIGHT - 15u) / 2u + i * 9u;
        fill(pixels, x, y, 9, 6, i ? BLUE : RED);
        fill(pixels, x + 8u, y + 1u, 3, 4, i ? BLUE : RED);
        fill(pixels, x + 6u, y + 2u, 2, 2, BACKGROUND);
    }
}

static pixel_point minimap_position(unsigned distance, unsigned lane) {
    if (distance > COURSE_LENGTH) distance = COURSE_LENGTH;
    if (lane >= LANES) lane = 1;
    course_section section = sample_course((float)distance * distance_scale);
    return (pixel_point){338 + (int)(362u * distance / COURSE_LENGTH),
        30 + (int)(section.x * 0.67f) + ((int)lane - 1) * 3};
}

static void minimap_marker(uint8_t *pixels, pixel_point center, unsigned color) {
    for (int dy = -4; dy <= 4; ++dy) {
        int span = 4 - abs(dy);
        for (int dx = -span; dx <= span; ++dx) {
            put_pixel(pixels, (unsigned)(center.x + dx), (unsigned)(center.y + dy),
                abs(dx) == span ? BACKGROUND : color);
        }
    }
}

static void draw_minimap(uint8_t *pixels, const race_state *state, unsigned driver) {
    enum { INTERVALS = 48 };
    fill(pixels, 145, 2, 171, 18, PANEL);
    pixel_point start = minimap_position(0, 1);
    pixel_point previous = start;
    for (unsigned i = 1; i <= INTERVALS; ++i) {
        pixel_point next = minimap_position(i * COURSE_LENGTH / INTERVALS, 1);
        for (int dy = -1; dy <= 1; ++dy) {
            pixel_line(pixels, (pixel_point){previous.x, previous.y + dy},
                (pixel_point){next.x, next.y + dy}, 0x70828b);
        }
        previous = next;
    }
    pixel_line(pixels, (pixel_point){start.x - 5, start.y - 5},
        (pixel_point){start.x - 5, start.y + 5}, MUTED);
    for (int tile = 0; tile < 5; ++tile) {
        int x = previous.x + 5 + 2 * (tile % 2), y = previous.y - 5 + 2 * tile;
        pixel_line(pixels, (pixel_point){x, y}, (pixel_point){x, y + 1}, INK);
    }

    race_gate gate;
    if (race_next_gate(&state->car[driver], &gate)) {
        pixel_point point = minimap_position(gate.distance, gate.lane);
        pixel_line(pixels, (pixel_point){point.x, point.y - 6},
            (pixel_point){point.x, point.y + 6}, MINT);
    }

    pixel_point red = minimap_position(state->car[0].distance, state->car[0].lane);
    pixel_point blue = minimap_position(state->car[1].distance, state->car[1].lane);
    if (abs(red.x - blue.x) < 8 && abs(red.y - blue.y) < 8) {
        red.y -= 4;
        blue.y += 4;
    }
    minimap_marker(pixels, red, RED);
    minimap_marker(pixels, blue, BLUE);
}

static void draw_race_header(uint8_t *pixels, const race_state *state, unsigned driver) {
    char label[16];
    text(pixels, 4, 4, "SWITCHYARD", 1, INK);
    text(pixels, 4, 13, driver ? "YOU ARE BLUE" : "YOU ARE RED", 1, driver ? BLUE : RED);
    for (unsigned i = 0; i < 2; ++i) {
        unsigned color = i ? BLUE : RED;
        unsigned distance = state->car[i].distance;
        (void)snprintf(label, sizeof(label), "%s %04u", i ? "BLUE" : "RED", distance);
        text(pixels, 80, 4u + i * 9u, label, 1, color);
    }
    draw_minimap(pixels, state, driver);
}

/* Unit directions scaled by 100, sweeping clockwise across 270 degrees. */
static const pixel_point dial_arc[] = {
    {-71, 71}, {-92, 38}, {-100, 0}, {-92, -38}, {-71, -71}, {-38, -92},
    {0, -100}, {38, -92}, {71, -71}, {92, -38}, {100, 0}, {92, 38}, {71, 71}
};
enum { DIAL_STEPS = sizeof(dial_arc) / sizeof(dial_arc[0]) - 1 };

static pixel_point dial_offset(pixel_point center, pixel_point direction, int radius) {
    return (pixel_point){center.x + direction.x * radius / 100, center.y + direction.y * radius / 100};
}

static void draw_dial(uint8_t *pixels, pixel_point center, int amount, int maximum, unsigned accent) {
    enum { RADIUS = 29 };
    for (int y = -RADIUS; y <= RADIUS; ++y) {
        for (int x = -RADIUS; x <= RADIUS; ++x) {
            int squared = x * x + y * y;
            if (squared <= RADIUS * RADIUS) {
                unsigned shade = squared <= 25 * 25 ? BACKGROUND : squared <= 27 * 27 ? EDGE : 0x0c1217;
                put_pixel(pixels, (unsigned)(center.x + x), (unsigned)(center.y + y), shade);
            }
        }
    }
    for (unsigned i = 0; i <= DIAL_STEPS; ++i) {
        int inner = i % 3u == 0u ? 17 : 20;
        pixel_line(pixels, dial_offset(center, dial_arc[i], inner), dial_offset(center, dial_arc[i], 23),
            i >= 10u ? accent : MUTED);
    }

    pixel_point direction = dial_arc[DIAL_STEPS];
    if (amount < maximum) {
        int position = amount * DIAL_STEPS;
        int step = position / maximum, fraction = position % maximum;
        pixel_point a = dial_arc[step], b = dial_arc[step + 1];
        direction.x = a.x + (b.x - a.x) * fraction / maximum;
        direction.y = a.y + (b.y - a.y) * fraction / maximum;
    }
    pixel_point tip = dial_offset(center, direction, 19);
    pixel_line(pixels, center, tip, accent);
    ++center.x;
    pixel_line(pixels, center, tip, accent);
    for (int y = -2; y <= 2; ++y) {
        for (int x = -2; x <= 2; ++x) {
            put_pixel(pixels, (unsigned)(center.x + x - 1), (unsigned)(center.y + y), INK);
        }
    }
}

static void draw_instrument_pod(uint8_t *pixels, unsigned left, unsigned right) {
    enum { TOP = 482, BASE = SWITCHYARD_VIEW_BOTTOM * SWITCHYARD_HEIGHT / SCR_HEIGHT };
    for (unsigned y = TOP; y < BASE; ++y) {
        unsigned inset = (BASE - y) / 4u;
        unsigned first = left + inset, last = right - inset;
        for (unsigned x = first; x < last; ++x) {
            unsigned shade = y < TOP + 3u || x < first + 2u ? 0x677984 :
                x >= last - 3u ? BACKGROUND : 0x25333e;
            put_pixel(pixels, x, y, shade);
        }
    }
}

static void draw_dashboard(uint8_t *pixels, const race_car *car, const char *status, const char *controls,
    int rendered) {
    enum { BASE = SWITCHYARD_VIEW_BOTTOM, CENTER_Y = 515 };
    char value[8];
    fill(pixels, 4, BASE, 312, SCR_HEIGHT - BASE, 0x25333e);
    if (!rendered) {
        draw_instrument_pod(pixels, 169, 327);
        draw_instrument_pod(pixels, 393, 555);
        fill(pixels, 169u * SCR_WIDTH / SWITCHYARD_WIDTH, BASE, 171, 1, EDGE);

        draw_dial(pixels, (pixel_point){211, CENTER_Y}, car->speed, RACE_MAX_SPEED, AMBER);
        text(pixels, 108, 172, "SPEED", 1, MUTED);
        (void)snprintf(value, sizeof(value), "%03u", (unsigned)car->speed);
        text_with_height(pixels, 108, 181, value, 1, 9, INK);

        draw_dial(pixels, (pixel_point){520, CENTER_Y}, car->distance, COURSE_LENGTH, MINT);
        text(pixels, 180, 172, "COURSE", 1, MUTED);
        (void)snprintf(value, sizeof(value), "%u%%", 100u * car->distance / COURSE_LENGTH);
        text_with_height(pixels, 180, 181, value, 1, 9, INK);
    }

    text_with_height(pixels, 4, 193, controls, 1, 6, MUTED);
    text_with_height(pixels, 226, 193, status, 1, 6, MINT);
}

static int present(void *context, const race_state *state, unsigned driver) {
    race_window *view = context;
    race_state starting;
    char label[56];
    int waiting = state == NULL;
    if (!view->window) {
        if (!open_window(view, "Switchyard - TCP Head-to-Head")) return 0;
    }
    if (waiting) {
#ifdef SCR_HAVE_AROS_GLA
        view->mesa_visible = 0;
#endif
        puts("LANRACE_VIEW Switchyard window open");
        fflush(stdout);
        race_init(&starting);
        state = &starting;
    }
    fill(view->pixels, 0, 0, SCR_WIDTH, SCR_HEIGHT, BACKGROUND);
    draw_race_header(view->pixels, state, driver);
    int live = !waiting && !race_done(state);
    int rendered = 0;
#ifdef SCR_HAVE_AROS_GLA
    if (live && !view->overhead && !view->mesa_unavailable) {
        if (!view->mesa) view->mesa = scr_aros_mesa_open(scr_aros_screen(view->window));
        rendered = view->mesa && scr_aros_mesa_draw(view->mesa, view->pixels, state, driver);
        if (!rendered) {
            scr_aros_mesa_close(view->mesa);
            view->mesa = NULL;
            view->mesa_unavailable = 1;
            puts("SWITCHYARD_MESA fallback overhead");
            fflush(stdout);
        }
    }
#endif
    if (!rendered) draw_course(view->pixels, state, driver);
    if (live) {
        const race_car *car = &state->car[driver];
        race_gate gate;
        const char *controls = "W/S/X 1-3 ESC";
        if (race_next_gate(car, &gate)) {
            (void)snprintf(label, sizeof(label), "GATE %u / LANE %u",
                (unsigned)car->passed_gates + 1u, (unsigned)gate.lane + 1u);
        } else {
            strcpy(label, car->finish ? "FINISHED" : "FINISH AHEAD");
        }
#ifdef SCR_HAVE_AROS_GLA
        if (!view->mesa_unavailable) controls = "W/S/X 1-3 V ESC";
#endif
        draw_dashboard(view->pixels, car, label, controls, rendered);
    } else if (waiting) {
        text(view->pixels, 4, 180, "CONNECTING TO PEER", 1, MINT);
        text(view->pixels, 4, 191, "ESC CANCEL", 1, MUTED);
    } else {
        static const char *const results[] = {"RED WINS", "BLUE WINS", "TIE", "NO FINISH"};
        (void)snprintf(label, sizeof(label), "%s - RED %u / BLUE %u TICKS", results[race_winner(state)],
            (unsigned)state->car[0].finish, (unsigned)state->car[1].finish);
        text(view->pixels, 4, 180, label, 1, MINT);
        text(view->pixels, 4, 191, view->from_menu ? "ESC BACK TO RACE MENU" : "ESC EXIT", 1, MUTED);
    }
    if (!draw_window(view)) return 0;
#ifdef SCR_HAVE_AROS_GLA
    if (live && view->mesa && rendered != view->mesa_visible) {
        view->mesa_visible = rendered;
        puts(rendered ? "SWITCHYARD_VIEW 3D" : "SWITCHYARD_VIEW OVERHEAD");
        fflush(stdout);
    }
#endif
    return 1;
}

static int poll_key(void *context, char *key) {
    race_window *view = context;
    static const char keys[] = {[0x01] = '1', [0x02] = '2', [0x03] = '3',
        [0x10] = 'q', [0x11] = 'w', [0x20] = 'a', [0x21] = 's',
        [0x22] = 'd', [0x32] = 'x', [0x45] = 'q',
        [0x4c] = 'w', [0x4d] = 's', [0x4e] = 'd', [0x4f] = 'a'};
    scr_aros_event event;
    int status;
    while ((status = scr_aros_poll(view->window, &view->input, &event)) > 0) {
        if (event.kind == SCR_AROS_EVENT_CLOSE || event.redraw_result != SCR_AROS_OK ||
            (event.kind == SCR_AROS_EVENT_RAWKEY && event.rawkey == 0x59u)) {
            view->closed = 1;
            return -1;
        }
        if (event.kind == SCR_AROS_EVENT_FOCUS_LOST) { *key = 'x'; return 1; }
#ifdef SCR_HAVE_AROS_GLA
        if (event.kind == SCR_AROS_EVENT_RAWKEY && !event.repeated && event.rawkey == 0x34u) {
            view->overhead = !view->overhead;
            continue;
        }
#endif
        if (event.kind == SCR_AROS_EVENT_RAWKEY && !event.repeated && event.rawkey < sizeof(keys) && keys[event.rawkey]) {
            *key = keys[event.rawkey];
            return 1;
        }
    }
    return status;
}

static void wait_for_finish_exit(race_window *window) {
    ULONG signals = scr_aros_signal_mask(window->window) | SIGBREAKF_CTRL_C;
    while (!(SetSignal(0, 0) & SIGBREAKF_CTRL_C)) {
        char key;
        int event = poll_key(window, &key);
        if (event < 0 || (event > 0 && key == 'q')) break;
        if (!event && (Wait(signals) & SIGBREAKF_CTRL_C)) {
            window->closed = 1;
            break;
        }
    }
}

int scr_aros_tcp_race(int argc, char **argv) {
    race_window window = {0};
    lanracer_view view = {&window, poll_key, present};
    int console = argc >= 5 && (!strcmp(argv[argc - 1], "CONSOLE") || !strcmp(argv[argc - 1], "console"));
    int result;
    scr_input_reset(&window.input);
    result = lanracer_run(argc - console, argv, console ? NULL : &view);
    if (!result && window.window) wait_for_finish_exit(&window);
    close_window(&window);
    return result;
}

enum { LOCAL, TCP_HOST, TCP_JOIN, QUIT, MENU_ITEMS };
enum { ADDRESS, PORT, START, FORM_ITEMS };

typedef struct {
    unsigned selected, field;
    int editing;
    char address[2][16], port[2][6];
    const char *notice;
} launch_menu;

static int render_menu(race_window *window, const launch_menu *menu) {
    uint8_t *pixels = window->pixels;
    fill(pixels, 0, 0, SCR_WIDTH, SCR_HEIGHT, BACKGROUND);
    text(pixels, 14, 13, menu->editing ? (menu->selected == TCP_HOST ? "TCP HOST" : "TCP JOIN") :
        "STUNT CAR RACER", 2, INK);
    text(pixels, 14, 35, menu->editing ? "SWITCHYARD / TCP HEAD-TO-HEAD" : "AROS PPC64", 1, MUTED);
    if (!menu->editing) {
        static const char *const items[] = {"LOCAL RACING", "TCP HOST", "TCP JOIN", "QUIT"};
        for (unsigned i = 0; i < MENU_ITEMS; ++i) {
            unsigned y = 54u + 24u * i;
            fill(pixels, 14, y, 292, 20, PANEL);
            if (menu->selected == i) fill(pixels, 14, y, 3, 20, MINT);
            text(pixels, 24, y + 6u, items[i], 1, menu->selected == i ? MINT : INK);
        }
    } else {
        unsigned role = menu->selected == TCP_HOST ? 0u : 1u;
        const char *labels[] = {role ? "HOST IPV4" : "BIND IPV4", "TCP PORT", "START"};
        const char *values[] = {menu->address[role], menu->port[role], ""};
        for (unsigned i = 0; i < FORM_ITEMS; ++i) {
            unsigned y = 54u + i * 30u;
            fill(pixels, 14, y, 292, 24, PANEL);
            if (menu->field == i) fill(pixels, 14, y, 3, 24, MINT);
            text(pixels, 24, y + 8u, labels[i], 1, menu->field == i ? MINT : INK);
            text(pixels, 130, y + 8u, values[i], 1, INK);
            if (menu->field == i && i != START) {
                unsigned cursor = 130u + (unsigned)strlen(values[i]) * 6u;
                fill(pixels, cursor, y + 16u, 5, 1, MINT);
            }
        }
        if (!role) text(pixels, 14, 148, "0.0.0.0 LISTENS ON ALL INTERFACES", 1, MUTED);
    }
    if (menu->notice) text(pixels, 14, 166, menu->notice, 1, RED);
    text(pixels, 14, 183, menu->editing ? "TAB MOVE   DEL CLEAR   ENTER START   ESC BACK" :
        "UP/DOWN SELECT   ENTER OPEN   ESC EXIT", 1, MUTED);
    return draw_window(window);
}

static void edit_endpoint(launch_menu *menu, uint16_t rawkey) {
    unsigned role = menu->selected == TCP_HOST ? 0u : 1u;
    char *value = menu->field == ADDRESS ? menu->address[role] : menu->port[role];
    size_t capacity = menu->field == ADDRESS ? sizeof(menu->address[0]) : sizeof(menu->port[0]);
    size_t length = strlen(value);
    char digit = '\0';
    if (rawkey >= 1u && rawkey <= 9u) digit = (char)('0' + rawkey);
    if (rawkey == 0x0au) digit = '0';
    if (menu->field == ADDRESS && rawkey == 0x39u) digit = '.';
    if (rawkey == 0x41u && length) value[length - 1u] = '\0';
    if (rawkey == 0x46u) value[0] = '\0';
    if (digit && length + 1u < capacity) {
        value[length] = digit;
        value[length + 1u] = '\0';
    }
}

static const char *race_notice(const char *error) {
    if (!strcmp(error, "socket service unavailable")) return "START AROSTCP AND TRY AGAIN";
    if (!strcmp(error, "race cancelled")) return "CONNECTION CANCELLED";
    if (!strcmp(error, "connection timed out") || !strcmp(error, "peer timed out")) return "PEER TIMED OUT";
    if (!strcmp(error, "cannot listen on requested address")) return "CANNOT HOST ON THIS ADDRESS AND PORT";
    if (!strcmp(error, "connection failed")) return "CANNOT CONNECT TO PEER";
    if (!strcmp(error, "peer disconnected")) return "PEER DISCONNECTED";
    return "RACE ENDED - SEE CONSOLE";
}

static void launch_race(race_window *window, launch_menu *menu) {
    int host = menu->selected == TCP_HOST;
    unsigned role = host ? 0u : 1u;
    uint32_t address;
    uint16_t port;
    lanracer_view view = {window, poll_key, present};
    const char *error;
    if (!lanracer_endpoint(menu->address[role], menu->port[role], &address, &port) || (!host && !address)) {
        menu->notice = "ENTER A VALID IPV4 AND PORT 1-65535";
        puts("TCP menu: invalid endpoint");
        fflush(stdout);
        return;
    }
    printf("TCP menu: start %s %s %u\n", host ? "host" : "join", menu->address[role], (unsigned)port);
    fflush(stdout);
    error = lanracer_play(host, address, port, 0, &view);
    if (error) {
        fprintf(stderr, "TCP menu: %s\n", error);
        menu->notice = race_notice(error);
    } else {
        wait_for_finish_exit(window);
        menu->editing = 0;
    }
    scr_input_reset(&window->input);
    if (SetSignal(0, 0) & SIGBREAKF_CTRL_C) window->closed = 1;
    if (!window->closed) {
        puts("TCP menu: returned from race");
        fflush(stdout);
    }
}

int scr_aros_race_menu(const char *disk_path) {
    launch_menu menu = {.address = {"0.0.0.0", ""}, .port = {"17765", "17765"}};
    race_window window = {.from_menu = 1};
    int result = -1;
    scr_input_reset(&window.input);
    if (!open_window(&window, "Stunt Car Racer - Race Menu") || !render_menu(&window, &menu)) goto done;
    puts("Race menu: ready");
    fflush(stdout);
    while (!window.closed) {
        scr_aros_event event;
        int available;
        if (Wait(scr_aros_signal_mask(window.window) | SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) break;
        while (!window.closed && (available = scr_aros_poll(window.window, &window.input, &event)) > 0) {
            uint16_t key = event.rawkey;
            if (event.redraw_result != SCR_AROS_OK) goto done;
            if (event.kind == SCR_AROS_EVENT_CLOSE) { window.closed = 1; break; }
            if (event.kind != SCR_AROS_EVENT_RAWKEY || event.repeated || key >= 0x80u) continue;
            if (key == 0x59u || (key == 0x45u && !menu.editing)) { window.closed = 1; break; }
            menu.notice = NULL;
            if (key == 0x45u) {
                menu.editing = 0;
            } else if (key == 0x4cu || key == 0x4du || key == 0x42u) {
                unsigned *cursor = menu.editing ? &menu.field : &menu.selected;
                unsigned total = menu.editing ? FORM_ITEMS : MENU_ITEMS;
                *cursor = (*cursor + (key == 0x4cu ? total - 1u : 1u)) % total;
            } else if (key == 0x44u || (!menu.editing && key == 0x40u)) {
                if (menu.editing) {
                    launch_race(&window, &menu);
                } else if (menu.selected == QUIT) {
                    window.closed = 1;
                } else if (menu.selected == LOCAL) {
                    FILE *disk = fopen(disk_path, "rb");
                    if (disk) { fclose(disk); result = 1; goto done; }
                    menu.notice = "LOCAL RACING NEEDS A READABLE DISK.1";
                } else {
                    menu.editing = 1;
                    menu.field = ADDRESS;
                    puts(menu.selected == TCP_HOST ? "TCP menu: host setup" : "TCP menu: join setup");
                    fflush(stdout);
                }
            } else if (menu.editing && menu.field != START) {
                edit_endpoint(&menu, key);
            }
            if (!window.closed && !render_menu(&window, &menu)) goto done;
        }
        if (!window.closed && available < 0) goto done;
    }
    result = 0;
done:
    close_window(&window);
    return result;
}
