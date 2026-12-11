#ifndef SCR_MENU_H
#define SCR_MENU_H
#include "scr_data.h"

typedef struct scr_menu scr_menu;
typedef enum {
    SCR_MENU_MAIN, SCR_MENU_GAME_MODE, SCR_MENU_DIVISION, SCR_MENU_TRACK,
    SCR_MENU_STORAGE, SCR_MENU_RECORDS, SCR_MENU_NAME, SCR_MENU_MATCHUP,
    SCR_MENU_RESULTS, SCR_MENU_STANDINGS, SCR_MENU_PROMOTION, SCR_MENU_PREVIEW
} scr_menu_page;
typedef enum {
    SCR_MENU_ACTION_NONE, SCR_MENU_ACTION_PRACTICE, SCR_MENU_ACTION_START_SEASON,
    SCR_MENU_ACTION_LOAD, SCR_MENU_ACTION_SAVE, SCR_MENU_ACTION_REPLAY,
    SCR_MENU_ACTION_SINGLE_PLAYER, SCR_MENU_ACTION_MULTIPLAYER,
    SCR_MENU_ACTION_COMPUTER_LINK, SCR_MENU_ACTION_CONTINUE, SCR_MENU_ACTION_EXIT,
    SCR_MENU_ACTION_CANCEL
} scr_menu_action_kind;
typedef struct {
    scr_menu_action_kind kind;
    unsigned track_index,division,player_id,selected;
} scr_menu_action;

/* Caller retains ownership of complete decoded game data. Context owns its
 * planar/RGB buffers. This is a nonblocking translation of local menus; host
 * key repeat/press edges replace the original busy-wait input/delay loops.
 */
scr_menu *scr_menu_create(uint8_t *game,size_t size,scr_menu_page page,scr_status *status);
void scr_menu_destroy(scr_menu *menu);
scr_status scr_menu_show(scr_menu *menu,scr_menu_page page);
/* Original record buffers: each 256-byte table holds two 128-byte league
 * contexts, eight 16-byte entries each (12-byte name, minute, BCD seconds,
 * BCD hundredths, spare). Defaults use the original "------------/9:00.00".
 */
scr_status scr_menu_set_records(scr_menu *menu,const uint8_t *lap,size_t lap_size,
                                 const uint8_t *race,size_t race_size);
/* Native file/network status, up to 40 printable characters. NULL clears it.
 * This is host status text, not an original-game menu resource. */
scr_status scr_menu_set_notice(scr_menu *menu,const char *text);
scr_menu_page scr_menu_current_page(const scr_menu *menu);
const uint8_t *scr_menu_rgb(const scr_menu *menu);
const uint8_t *scr_menu_planar(const scr_menu *menu);
/* Raw Amiga keys, including release bit. ascii is used only for NAME; zero
 * uses the supplied disk's uppercase keyboard table. Number keys select an
 * option; Return/Space confirms. Escape backs up or exits the top-level menu.
 */
scr_status scr_menu_rawkey(scr_menu *menu,uint8_t rawkey,uint8_t ascii,scr_menu_action *action);

/* Original, independently testable leaves; maxMenuIndex stores count-1 but
 * the drawn/selectable range is inclusive 0..count, as in the original code.
 */
scr_status scr_menu_move(uint8_t *game,size_t size,uint8_t input_flags);
scr_status scr_menu_set_track(uint8_t *game,size_t size,unsigned lookup_index);
scr_status scr_menu_frame(uint8_t *game,size_t size,uint8_t *planar,size_t capacity);
scr_status scr_menu_cursor(uint8_t *game,size_t size,uint8_t *planar,size_t capacity,uint8_t segments);
/* displayMenu through the complete renderAllMenuOptions loop, before buffer
 * duplication, busy delay and input polling. count is original D2 (1..3),
 * yielding count+1 entries, selected is original D0, string_group original D1.
 */
scr_status scr_menu_draw_options(uint8_t *game,size_t size,uint8_t *planar,size_t capacity,
                                    uint8_t selected,uint8_t string_group,uint8_t count);
/* Original local unmasked portrait plus human alternate-font name. The
 * original framebuffer pointer scratch at4ab4c is a native byte offset here.
 */
scr_status scr_menu_draw_portrait(uint8_t *game,size_t size,uint8_t *planar,size_t capacity,
                                     unsigned driver,unsigned layout);
#endif
