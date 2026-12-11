/* SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 AMIGAROM contributors
 */

#ifndef SCR_AROS_MESA_H
#define SCR_AROS_MESA_H

#include "race.h"

struct Screen;
typedef struct scr_aros_mesa scr_aros_mesa;

scr_aros_mesa *scr_aros_mesa_open(struct Screen *screen);
int scr_aros_mesa_draw(scr_aros_mesa *mesa, uint8_t *pixels, const race_state *state, unsigned driver);
void scr_aros_mesa_close(scr_aros_mesa *mesa);

#endif
