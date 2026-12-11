#ifndef SCR_LEAGUE_H
#define SCR_LEAGUE_H
#include "scr_data.h"

typedef struct {
    uint8_t player1,player2,human,opponent,track,division,race;
    int human_race;
} scr_league_pair;
typedef struct {
    uint8_t previous_division,next_division,winner,relegated;
    int championship,super_league;
} scr_league_season;

/* Original local career routines. All addresses in game remain byte offsets;
 * graphics, blocking UI, WHDLoad and network transport are caller boundaries.
 */
scr_status scr_league_initialize_tables(uint8_t *game,size_t size);
scr_status scr_league_game_configuration(uint8_t *game,size_t size);
scr_status scr_league_configure_players(uint8_t *game,size_t size);
scr_status scr_league_handicap(uint8_t *game,size_t size);
scr_status scr_league_sort(uint8_t *game,size_t size);
scr_status scr_league_random_results(uint8_t *game,size_t size);
scr_status scr_league_finish_season(uint8_t *game,size_t size,scr_league_season *result);

/* Narrow original loadPlayerConfiguration data path. Keeps league tables,
 * player IDs and expanded track intact. Caller supplies expanded track fuel,
 * runs matrix/palette/input/audio setup and spawns the physical player.
 */
scr_status scr_league_load_player(uint8_t *game,size_t size);
/* Native event-driven composition of the original local season loop. A season
 * contains six pairings, four involving the human. Resolve non-human pairings
 * without entering the driving screen. next_pairing sets current track/IDs.
 * outcome is original raceOutcomeFlags: bit7 human loss, bit6 opponent fastest
 * lap (0 human win+fastest lap, 0x40 win, 0x80 loss+fastest lap, 0xc0 abort).
 */
scr_status scr_league_new_career(uint8_t *game,size_t size);
scr_status scr_league_begin_season(uint8_t *game,size_t size);
scr_status scr_league_next_pairing(uint8_t *game,size_t size,scr_league_pair *pair);
scr_status scr_league_resolve_round(uint8_t *game,size_t size,uint8_t outcome);
scr_status scr_league_advance_round(uint8_t *game,size_t size,int *season_complete);

/* Logical original 27-byte season state (e2b6:e2d1). This is plaintext state,
 * not the original WHDLoad obfuscated save-file format. Caller must version,
 * frame and validate its native storage container. Records/names are separate.
 */
#define SCR_LEAGUE_STATE_BYTES 27u
scr_status scr_league_export_state(const uint8_t *game,size_t size,uint8_t *state,size_t capacity);
scr_status scr_league_import_state(uint8_t *game,size_t size,const uint8_t *state,size_t length);
#endif
