/* SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 AMIGAROM contributors
 */

#ifndef SCR_AROS_COURSE_H
#define SCR_AROS_COURSE_H

static const float distance_scale = 0.026f;

typedef struct {
    float x, height, bank;
} course_section;

static inline float course_curve(float a, float b, float c, float d, float t) {
    float m0 = 0.5f * (c - a), m1 = 0.5f * (d - b);
    return b + t * (m0 + t * (3.0f * (c - b) - 2.0f * m0 - m1 +
        t * (2.0f * (b - c) + m0 + m1)));
}

static inline course_section sample_course(float along) {
    /* Cross-sections every 16 world units, shared by the 3D deck and the map. */
    static const course_section course[] = {
        {0, 9, 0}, {4, 10, 0.20f}, {14, 17, 0.04f}, {23, 16, -0.22f},
        {19, 9, -0.17f}, {6, 8, 0.05f}, {-5, 13, 0.21f}, {-4, 19, 0.12f},
        {7, 16, -0.10f}, {15, 8, -0.25f}, {12, 7, -0.13f}, {0, 12, 0.10f},
        {-13, 19, 0.12f}, {-15, 15, 0.21f}, {-8, 10, 0.05f}, {0, 11, -0.12f},
        {2, 11, 0}
    };
    enum { SECTIONS = sizeof(course) / sizeof(course[0]) };
    float position = along / 16.0f;
    if (position <= 0.0f) return course[0];
    if (position >= (float)(SECTIONS - 1)) return course[SECTIONS - 1];
    unsigned i = (unsigned)position;
    float t = position - (float)i;
    course_section a = course[i ? i - 1u : i];
    course_section b = course[i], c = course[i + 1u];
    course_section d = course[i + (i + 2u < SECTIONS ? 2u : 1u)];
    return (course_section){course_curve(a.x, b.x, c.x, d.x, t),
        course_curve(a.height, b.height, c.height, d.height, t),
        course_curve(a.bank, b.bank, c.bank, d.bank, t)};
}

#endif
