#ifndef SCR_AROS_TCP_RACE_H
#define SCR_AROS_TCP_RACE_H

#include <stdint.h>

enum { SWITCHYARD_WIDTH = 720, SWITCHYARD_HEIGHT = 567,
    SWITCHYARD_RGB_SIZE = SWITCHYARD_WIDTH * SWITCHYARD_HEIGHT * 3 };

/* Layout coordinates on the 320x200 HUD grid. */
enum { SWITCHYARD_VIEW_LEFT = 4, SWITCHYARD_VIEW_RIGHT = 316,
    SWITCHYARD_VIEW_TOP = 22, SWITCHYARD_VIEW_BOTTOM = 192 };

/* Entry after the TCP subcommand. Runs the original Switchyard LAN mode. */
int scr_aros_tcp_race(int argc, char **argv);
/* Returns 1 to open the local game, 0 on quit, or -1 on a display failure. */
int scr_aros_race_menu(const char *disk_path);
const uint8_t *scr_switchyard_glyph(char character);

#endif
