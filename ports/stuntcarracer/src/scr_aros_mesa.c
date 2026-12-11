/* SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 AMIGAROM contributors
 */

#include "scr_aros_mesa.h"
#include "scr_aros_course.h"
#include "scr_aros_tcp_race.h"
#include "scr_data.h"

#include <GL/gla.h>
#include <math.h>
#include <proto/exec.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <utility/tagitem.h>

enum {
    VIEW_X = SWITCHYARD_VIEW_LEFT * SWITCHYARD_WIDTH / SCR_WIDTH,
    VIEW_Y = SWITCHYARD_VIEW_TOP * SWITCHYARD_HEIGHT / SCR_HEIGHT,
    VIEW_WIDTH = SWITCHYARD_VIEW_RIGHT * SWITCHYARD_WIDTH / SCR_WIDTH - VIEW_X,
    VIEW_HEIGHT = SWITCHYARD_VIEW_BOTTOM * SWITCHYARD_HEIGHT / SCR_HEIGHT - VIEW_Y
};
static const GLfloat half_road = 3.6f;
static const GLfloat start_line = 7.0f;

typedef struct { GLshort x, y, z; GLubyte light; } buggy_vertex;
typedef struct { unsigned first, count, red, blue, steering; } buggy_batch;
#include "scr_switchyard_buggy_mesh.h"
enum { BUGGY_VERTICES = sizeof(buggy_vertices) / sizeof(buggy_vertices[0]) };

struct scr_aros_mesa {
    GLAContext context;
    GLubyte rgba[VIEW_WIDTH * VIEW_HEIGHT * 4];
    GLubyte buggy_rgb[2][BUGGY_VERTICES][3];
    GLfloat steering;
    uint16_t previous_tick;
    uint8_t previous_lane;
    int reported;
};

/* Supply the libGL stubs' base so CRT startup does not require gl.library. */
struct Library *GLBase;

static void color(unsigned rgb) {
    glColor3ub((GLubyte)(rgb >> 16), (GLubyte)(rgb >> 8), (GLubyte)rgb);
}

static void make_buggy_colors(scr_aros_mesa *mesa) {
    for (unsigned b = 0; b < sizeof(buggy_batches) / sizeof(buggy_batches[0]); ++b) {
        const buggy_batch *batch = &buggy_batches[b];
        for (unsigned i = batch->first; i < batch->first + batch->count; ++i) {
            unsigned vertex = buggy_indices[i], light = buggy_vertices[vertex].light;
            for (unsigned driver = 0; driver < 2; ++driver) {
                unsigned paint = driver ? batch->blue : batch->red;
                for (unsigned channel = 0; channel < 3; ++channel) {
                    unsigned component = (paint >> ((2u - channel) * 8u)) & 255u;
                    mesa->buggy_rgb[driver][vertex][channel] = (GLubyte)((component * light + 127u) / 255u);
                }
            }
        }
    }
}

static void draw_buggy(const scr_aros_mesa *mesa, unsigned driver, GLfloat steering, int cockpit) {
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glVertexPointer(3, GL_SHORT, (GLsizei)sizeof(buggy_vertex), &buggy_vertices[0].x);
    glColorPointer(3, GL_UNSIGNED_BYTE, 0, mesa->buggy_rgb[driver]);
    glPushMatrix();
    glScalef(0.001f, 0.001f, 0.001f);
    const unsigned batches = sizeof(buggy_batches) / sizeof(buggy_batches[0]);
    for (unsigned b = 0; b < batches;) {
        const buggy_batch *batch = &buggy_batches[b++];
        int turn = cockpit && batch->steering;
        unsigned count = batch->count;
        while (b < batches && (cockpit && buggy_batches[b].steering) == turn) {
            count += buggy_batches[b++].count;
        }
        if (turn) {
            glPushMatrix();
            glTranslatef(0.0f, 723.0f, 206.0f);
            glRotatef(steering, 0.0f, 0.0f, 1.0f);
            glScalef(0.74f, 0.84f, 1.0f);
            glTranslatef(0.0f, -830.0f, -206.0f);
        }
        glDrawElements(GL_TRIANGLES, (GLsizei)count, GL_UNSIGNED_SHORT, buggy_indices + batch->first);
        if (turn) glPopMatrix();
    }
    glPopMatrix();
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
}

static void flat(GLfloat left, GLfloat right, GLfloat y, GLfloat near, GLfloat far) {
    glVertex3f(left, y, near);
    glVertex3f(right, y, near);
    glVertex3f(right, y, far);
    glVertex3f(left, y, far);
}

static void block(GLfloat left, GLfloat right, GLfloat bottom, GLfloat top,
    GLfloat near, GLfloat far, unsigned roof, unsigned face, unsigned side) {
    color(roof);
    flat(left, right, top, near, far);
    color(face);
    glVertex3f(left, bottom, near);
    glVertex3f(right, bottom, near);
    glVertex3f(right, top, near);
    glVertex3f(left, top, near);
    glVertex3f(right, bottom, far);
    glVertex3f(left, bottom, far);
    glVertex3f(left, top, far);
    glVertex3f(right, top, far);
    color(side);
    glVertex3f(left, bottom, far);
    glVertex3f(left, bottom, near);
    glVertex3f(left, top, near);
    glVertex3f(left, top, far);
    glVertex3f(right, bottom, near);
    glVertex3f(right, bottom, far);
    glVertex3f(right, top, far);
    glVertex3f(right, top, near);
}

static GLfloat lane_x(unsigned lane) {
    return ((GLfloat)lane - 1.0f) * 2.4f;
}

static void deck_vertex(course_section section, GLfloat along, GLfloat across, GLfloat lift) {
    glVertex3f(section.x + across, section.height + section.bank * across + lift, -along);
}

static void deck_strip(course_section near, course_section far, GLfloat start, GLfloat end,
    GLfloat left, GLfloat right, GLfloat lift) {
    deck_vertex(near, start, left, lift);
    deck_vertex(near, start, right, lift);
    deck_vertex(far, end, right, lift);
    deck_vertex(far, end, left, lift);
}

static void deck_wall(course_section near, course_section far, GLfloat start, GLfloat end,
    GLfloat edge) {
    deck_vertex(near, start, edge, 0.0f);
    deck_vertex(near, start, edge, -0.72f);
    deck_vertex(far, end, edge, -0.72f);
    deck_vertex(far, end, edge, 0.0f);
}

static void draw_car(const scr_aros_mesa *mesa, const race_car *car, unsigned driver, GLfloat along) {
    GLfloat x = lane_x(car->lane);
    course_section section = sample_course(along);
    course_section next = sample_course(along + 1.0f);
    GLfloat pose[] = {1.0f, section.bank, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        section.x - next.x, section.height - next.height + (section.bank - next.bank) * x, 1.0f, 0.0f,
        section.x + x, section.height + section.bank * x, -along, 1.0f};
    glPushMatrix();
    glMultMatrixf(pose);
    glRotatef(180.0f, 0.0f, 1.0f, 0.0f);
    draw_buggy(mesa, driver, 0.0f, 0);
    glPopMatrix();
}

static void draw_mesa(GLfloat x, GLfloat z, GLfloat width, GLfloat depth, GLfloat height) {
    static const GLfloat outline[8][2] = {
        {1.00f, 0.00f}, {0.64f, -0.71f}, {0.00f, -1.00f}, {-0.80f, -0.77f},
        {-1.00f, 0.00f}, {-0.81f, 0.70f}, {0.00f, 0.93f}, {0.71f, 0.74f}
    };
    static const GLfloat ring[4][2] = {{1.18f, 0.0f}, {0.80f, 0.45f}, {0.72f, 0.56f}, {0.57f, 1.0f}};
    static const unsigned palette[3][2] = {
        {0xb86f53, 0xa8614c}, {0xd3956a, 0xc4825e}, {0xb96c50, 0x9c5545}
    };
    GLfloat vertex[4][8][3];
    for (unsigned i = 0; i < 4; ++i) {
        for (unsigned j = 0; j < 8; ++j) {
            vertex[i][j][0] = x + width * ring[i][0] * outline[j][0] - 0.08f * height * ring[i][1];
            vertex[i][j][1] = height * ring[i][1];
            vertex[i][j][2] = z + depth * ring[i][0] * outline[j][1];
        }
    }
    for (unsigned i = 0; i < 3; ++i) {
        for (unsigned j = 0; j < 8; ++j) {
            unsigned k = (j + 1u) % 8u;
            color(palette[i][j < 3u || j == 7u ? 0u : 1u]);
            glVertex3fv(vertex[i][j]);
            glVertex3fv(vertex[i + 1u][j]);
            glVertex3fv(vertex[i + 1u][k]);
            glVertex3fv(vertex[i][k]);
        }
    }
    color(0xe4a779);
    for (unsigned j = 0; j < 8; ++j) {
        glVertex3f(x, height, z);
        glVertex3fv(vertex[3][j]);
        glVertex3fv(vertex[3][(j + 1u) % 8u]);
        glVertex3f(x, height, z);
    }
}

static void draw_valley(GLfloat along) {
    color(0xc18264);
    flat(-240.0f, 240.0f, 0.0f, -along + 35.0f, -along - 156.0f);
    for (int ridge = -1; ridge < 14; ++ridge) {
        GLfloat start = (GLfloat)ridge * 28.0f;
        if (start + 25.0f < along - 18.0f || start > along + 158.0f) continue;
        GLfloat band = (GLfloat)((ridge + 1) % 3);
        for (int side = -1; side <= 1; side += 2) {
            GLfloat z = -start - 7.0f * (GLfloat)side;
            GLfloat x = (GLfloat)side * (34.0f + band * 6.0f);
            GLfloat h = 9.0f + (GLfloat)((ridge + side + 5) % 4) * 3.6f;
            draw_mesa(x, z, 12.0f + band * 2.2f, 14.0f, h);
        }
    }
}

static void draw_deck_surface(GLfloat start, GLfloat end, unsigned surface, unsigned dash, unsigned edge) {
    course_section near = sample_course(start), far = sample_course(end);
    /* The markings occupy their own banked strips, so they cannot fight the road surface. */
    color(surface);
    deck_strip(near, far, start, end, -half_road + 0.18f, -1.25f, 0.0f);
    deck_strip(near, far, start, end, -1.15f, 1.15f, 0.0f);
    deck_strip(near, far, start, end, 1.25f, half_road - 0.18f, 0.0f);
    color(dash);
    deck_strip(near, far, start, end, -1.25f, -1.15f, 0.0f);
    deck_strip(near, far, start, end, 1.15f, 1.25f, 0.0f);
    color(edge);
    deck_strip(near, far, start, end, -half_road, -half_road + 0.18f, 0.0f);
    deck_strip(near, far, start, end, half_road - 0.18f, half_road, 0.0f);
}

static void draw_checkered_line(GLfloat at) {
    for (unsigned row = 0; row < 2; ++row) {
        GLfloat start = at + 0.5f * (GLfloat)row, end = start + 0.5f;
        course_section near = sample_course(start), far = sample_course(end);
        for (unsigned tile = 0; tile < 12; ++tile) {
            GLfloat x = -half_road + 0.6f * (GLfloat)tile;
            color((tile + row) % 2u ? 0xfff1dc : 0x171e29);
            deck_strip(near, far, start, end, x, x + 0.6f, 0.0f);
        }
    }
}

static void draw_deck(GLfloat along) {
    const GLfloat finish = (GLfloat)COURSE_LENGTH * distance_scale;
    for (int panel = -4; panel < 128; ++panel) {
        GLfloat start = (GLfloat)panel * 2.0f, end = start + 2.0f;
        if (end < along - 12.0f || start > along + 140.0f) continue;
        course_section near = sample_course(start), far = sample_course(end);
        unsigned surface = panel % 2 ? 0x3d4558 : 0x41495c;
        unsigned dash = panel % 2 ? surface : 0xd0d7d6;
        unsigned edge = panel % 3 == 2 ? 0xf19440 : 0xffc465;
        GLfloat line = start < finish && end >= finish ? finish : start_line;
        if (start <= line && end >= line + 1.0f) {
            if (start < line) draw_deck_surface(start, line, surface, dash, edge);
            draw_checkered_line(line);
            if (end > line + 1.0f) draw_deck_surface(line + 1.0f, end, surface, dash, edge);
        } else {
            draw_deck_surface(start, end, surface, dash, edge);
        }
        color(0x90513e);
        deck_wall(near, far, start, end, -half_road);
        deck_wall(near, far, start, end, half_road);
        if (panel % 6 == 0) {
            GLfloat beam = near.height - 0.65f;
            block(near.x - 2.95f, near.x + 2.95f, beam - 0.55f, beam, -start + 0.4f, -start - 0.4f,
                0xae7657, 0x8c5747, 0x673d39);
            for (int leg = -1; leg <= 1; leg += 2) {
                GLfloat x = near.x + (GLfloat)leg * 2.55f;
                GLfloat top = near.height + near.bank * (x - near.x) - 0.4f;
                block(x - 0.25f, x + 0.25f, 0.0f, top, -start + 0.29f, -start - 0.29f,
                    0xae7657, 0x8c5747, 0x673d39);
            }
        }
    }
}

static void draw_face_text(const char *text, GLfloat x, GLfloat y, GLfloat z,
    GLfloat step, unsigned rgb);

static void draw_gantry(GLfloat at, GLfloat along, const char *title) {
    if (at < along - 8.0f || at > along + 140.0f) return;
    course_section center = sample_course(at);
    const GLfloat top = center.height + 3.58f;
    for (int side = -1; side <= 1; side += 2) {
        GLfloat offset = (GLfloat)side * 3.39f;
        GLfloat x = center.x + offset, y = center.height + center.bank * offset;
        block(x - 0.07f, x + 0.07f, y, top, -at + 0.10f, -at - 0.10f,
            0x2c3746, 0x242c3a, 0x191f2c);
        block(x - 0.17f, x + 0.17f, y, y + 0.12f, -at + 0.19f, -at - 0.19f,
            0xa36647, 0x804b38, 0x603c38);
    }
    block(center.x - 3.53f, center.x + 3.53f, top - 0.69f, top, -at + 0.11f, -at - 0.11f,
        0x34414b, 0x171e29, 0x242c3a);
    GLfloat face = -at + 0.12f;
    draw_face_text(title, center.x, top - 0.13f, face, 0.066f, 0xfff1dc);
    color(0xfff1dc);
    for (int side = -1; side <= 1; side += 2) {
        for (int row = 0; row < 3; ++row) {
            for (int col = 0; col < 4; ++col) {
                if ((row + col) % 2) continue;
                GLfloat x = center.x + (GLfloat)side * 2.77f + (GLfloat)col * 0.14f - 0.28f;
                GLfloat y = top - 0.13f - (GLfloat)row * 0.14f;
                glVertex3f(x, y, face);
                glVertex3f(x + 0.14f, y, face);
                glVertex3f(x + 0.14f, y - 0.14f, face);
                glVertex3f(x, y - 0.14f, face);
            }
        }
    }
}

static void draw_gates(const race_state *state, unsigned driver, GLfloat along) {
    const race_gate *gates = race_course();
    for (unsigned i = 0; i < GATES; ++i) {
        GLfloat gate = (GLfloat)gates[i].distance * distance_scale;
        if (gate < along - 3.0f || gate > along + 140.0f) continue;
        course_section section = sample_course(gate);
        GLfloat lane = lane_x(gates[i].lane);
        GLfloat x = section.x + lane, y = section.height + section.bank * lane;
        unsigned stripe = i == state->car[driver].passed_gates ? 0x6dffdd : 0x517d80;
        for (int post = -1; post <= 1; post += 2) {
            GLfloat edge = (GLfloat)post * 1.05f;
            block(x + edge - 0.09f, x + edge + 0.09f, y + section.bank * edge - 0.08f, y + 2.68f,
                -gate + 0.14f, -gate - 0.14f, stripe, stripe, 0x335e61);
        }
        block(x - 1.14f, x + 1.14f, y + 2.68f, y + 2.94f, -gate + 0.14f, -gate - 0.14f,
            stripe, stripe, 0x335e61);
    }
    draw_gantry(start_line, along, "START");
    draw_gantry((GLfloat)COURSE_LENGTH * distance_scale, along, "FINISH");
}

static void driver_camera(GLfloat along, GLfloat lane) {
    GLfloat eye = along - 0.825f, target = along + 9.0f;
    course_section near = sample_course(eye), far = sample_course(target);
    GLfloat x = near.x + lane, y = near.height + near.bank * lane + 1.185f;
    GLfloat dx = far.x + lane - x;
    GLfloat dy = far.height + far.bank * lane + 0.55f - y;
    GLfloat dz = eye - target;
    GLfloat ground_length = sqrtf(dx * dx + dz * dz);
    GLfloat length = sqrtf(ground_length * ground_length + dy * dy);
    GLfloat fx = dx / length, fy = dy / length, fz = dz / length;
    GLfloat rx = -dz / ground_length, rz = dx / ground_length;
    GLfloat view[] = {rx, -rz * fy, -fx, 0.0f,
        0.0f, rz * fx - rx * fz, -fy, 0.0f,
        rz, rx * fy, -fz, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f};
    glMultMatrixf(view);
    glTranslatef(-x, -y, eye);
}

static void draw_face_text(const char *text, GLfloat x, GLfloat y, GLfloat z,
    GLfloat step, unsigned rgb) {
    const GLfloat height = fabsf(step);
    x -= ((GLfloat)strlen(text) * 6.0f - 1.0f) * step * 0.5f;
    color(rgb);
    for (; *text; ++text, x += 6.0f * step) {
        const uint8_t *glyph = scr_switchyard_glyph(*text);
        if (!glyph) continue;
        for (unsigned col = 0; col < 5; ++col) {
            GLfloat l = x + (GLfloat)col * step;
            for (unsigned row = 0; row < 7; ++row) {
                if (!(glyph[col] & (1u << row))) continue;
                GLfloat t = y - (GLfloat)row * height;
                glVertex3f(l, t, z);
                glVertex3f(l + step, t, z);
                glVertex3f(l + step, t - height, z);
                glVertex3f(l, t - height, z);
            }
        }
    }
}

static void draw_gauge(GLfloat x, GLfloat ratio, unsigned ink, const char *label, const char *value) {
    const GLfloat y = 0.805f, z = 0.473f;
    GLfloat a = (225.0f - 270.0f * ratio) * 0.01745329252f;
    GLfloat dx = -cosf(a), dy = sinf(a);
    draw_face_text(label, x, y + 0.047f, z, -0.0030f, 0xd8e5e3);
    draw_face_text(value, x, y - 0.049f, z, -0.0042f, 0xe5f0e9);
    color(ink);
    glVertex3f(x - 0.004f * dy, y + 0.004f * dx, z);
    glVertex3f(x + 0.004f * dy, y - 0.004f * dx, z);
    glVertex3f(x + 0.078f * dx + 0.001f * dy, y + 0.078f * dy - 0.001f * dx, z);
    glVertex3f(x + 0.078f * dx - 0.001f * dy, y + 0.078f * dy + 0.001f * dx, z);
    color(0xc2cbd0);
    glVertex3f(x - 0.008f, y - 0.008f, z - 0.002f);
    glVertex3f(x + 0.008f, y - 0.008f, z - 0.002f);
    glVertex3f(x + 0.008f, y + 0.008f, z - 0.002f);
    glVertex3f(x - 0.008f, y + 0.008f, z - 0.002f);
}

static void draw_cockpit(scr_aros_mesa *mesa, const race_state *state, unsigned driver) {
    const race_car *car = &state->car[driver];
    if (state->tick == (unsigned)mesa->previous_tick + 1u) {
        int lane_change = (int)mesa->previous_lane - (int)car->lane;
        mesa->steering = mesa->steering * 0.53f + (GLfloat)lane_change * 11.0f;
    } else if (state->tick != mesa->previous_tick || !state->tick) {
        mesa->steering = 0.0f;
    }
    mesa->previous_tick = state->tick;
    mesa->previous_lane = car->lane;

    /* The cockpit stays fixed relative to the driver as the camera follows the course. */
    glClear(GL_DEPTH_BUFFER_BIT);
    glDisable(GL_FOG);
    glLoadIdentity();
    glRotatef(-2.12f, 1.0f, 0.0f, 0.0f);
    glRotatef(180.0f, 0.0f, 1.0f, 0.0f);
    glTranslatef(0.0f, -1.185f, 0.825f);
    draw_buggy(mesa, driver, mesa->steering, 1);

    char speed[8], progress[8];
    (void)snprintf(speed, sizeof(speed), "%03u", (unsigned)car->speed);
    (void)snprintf(progress, sizeof(progress), "%u%%", 100u * car->distance / COURSE_LENGTH);
    glBegin(GL_QUADS);
    draw_gauge(0.275f, (GLfloat)car->speed / RACE_MAX_SPEED, 0xffbd67, "SPEED", speed);
    draw_gauge(-0.275f, (GLfloat)car->distance / COURSE_LENGTH, 0x69eac7, "COURSE", progress);
    glEnd();
}

static void draw_sky(void) {
    glBegin(GL_QUADS);
    color(0xc4dada);
    glVertex2f(-1.0f, -1.0f);
    glVertex2f(1.0f, -1.0f);
    color(0x78a8c5);
    glVertex2f(1.0f, 1.0f);
    glVertex2f(-1.0f, 1.0f);
    glEnd();
}

scr_aros_mesa *scr_aros_mesa_open(struct Screen *screen) {
    struct TagItem tags[] = {
        {GLA_Screen, (IPTR)screen},
        {GLA_Width, VIEW_WIDTH}, {GLA_Height, VIEW_HEIGHT},
        {GLA_ContextMajorVersion, 2}, {GLA_ContextMinorVersion, 0},
        {TAG_DONE, 0}
    };
    scr_aros_mesa *mesa = calloc(1, sizeof(*mesa));
    if (!mesa) return NULL;
    GLBase = OpenLibrary((CONST_STRPTR)"gl.library", 0);
    if (GLBase) mesa->context = glACreateContext(tags);
    if (!mesa->context) {
        scr_aros_mesa_close(mesa);
        return NULL;
    }
    make_buggy_colors(mesa);
    return mesa;
}

int scr_aros_mesa_draw(scr_aros_mesa *mesa, uint8_t *pixels, const race_state *state, unsigned driver) {
    static const GLfloat sky[] = {0.75f, 0.81f, 0.82f, 1.0f};
    const race_car *local = &state->car[driver], *peer = &state->car[1u - driver];
    GLfloat along = (GLfloat)local->distance * distance_scale;
    GLfloat peer_along = (GLfloat)peer->distance * distance_scale;
    const GLdouble clip = 0.15, half_height = clip * 0.593;
    const GLdouble extent = half_height * VIEW_WIDTH / VIEW_HEIGHT;
    const GLubyte *version = NULL;

    glAMakeCurrent(mesa->context);
    if (!mesa->reported) {
        version = glGetString(GL_VERSION);
        if (!version) return 0;
    }
    glViewport(0, 0, VIEW_WIDTH, VIEW_HEIGHT);
    glClearColor(sky[0], sky[1], sky[2], sky[3]);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glDisable(GL_DEPTH_TEST);
    draw_sky();
    glEnable(GL_DEPTH_TEST);
    glMatrixMode(GL_PROJECTION);
    glFrustum(-extent, extent, -half_height, half_height, clip, 140.0);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    driver_camera(along, lane_x(local->lane));
    glFogi(GL_FOG_MODE, GL_LINEAR);
    glFogfv(GL_FOG_COLOR, sky);
    glFogf(GL_FOG_START, 38.0f);
    glFogf(GL_FOG_END, 140.0f);
    glEnable(GL_FOG);

    glBegin(GL_QUADS);
    draw_valley(along);
    draw_deck(along);
    draw_gates(state, driver, along);
    glEnd();
    if (peer_along > along - 4.0f && peer_along < along + 140.0f) {
        draw_car(mesa, peer, 1u - driver, peer_along);
    }
    draw_cockpit(mesa, state, driver);

    glReadPixels(0, 0, VIEW_WIDTH, VIEW_HEIGHT, GL_RGBA, GL_UNSIGNED_BYTE, mesa->rgba);
    if (glGetError() != GL_NO_ERROR) return 0;
    for (unsigned row = 0; row < VIEW_HEIGHT; ++row) {
        const GLubyte *src = mesa->rgba + (VIEW_HEIGHT - 1u - row) * VIEW_WIDTH * 4u;
        uint8_t *dst = pixels + ((VIEW_Y + row) * SWITCHYARD_WIDTH + VIEW_X) * 3u;
        for (unsigned col = 0; col < VIEW_WIDTH; ++col, src += 4, dst += 3) {
            dst[0] = src[0];
            dst[1] = src[1];
            dst[2] = src[2];
        }
    }
    if (version) {
        const GLubyte *renderer = glGetString(GL_RENDERER);
        printf("SWITCHYARD_MESA frame renderer=%s version=%s\n",
            renderer ? (const char *)renderer : "unknown", (const char *)version);
        printf("SWITCHYARD_MESA viewport=%ux%u\n", (unsigned)VIEW_WIDTH, (unsigned)VIEW_HEIGHT);
        fflush(stdout);
        mesa->reported = 1;
    }
    return 1;
}

void scr_aros_mesa_close(scr_aros_mesa *mesa) {
    if (!mesa) return;
    if (mesa->context) {
        glAMakeCurrent(NULL);
        glADestroyContext(mesa->context);
    }
    if (GLBase) {
        CloseLibrary(GLBase);
        GLBase = NULL;
    }
    free(mesa);
}
