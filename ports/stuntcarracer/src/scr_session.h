#ifndef SCR_SESSION_H
#define SCR_SESSION_H
#include "scr_loop.h"
#include "scr_menu.h"
#include "scr_save.h"

typedef struct scr_session scr_session;
typedef enum {
    SCR_SESSION_MENU,SCR_SESSION_MATCHUP,SCR_SESSION_DRIVING,SCR_SESSION_FINISH,
    SCR_SESSION_RESULTS,SCR_SESSION_STANDINGS,SCR_SESSION_PROMOTION,SCR_SESSION_QUIT,
    SCR_SESSION_PREVIEW
} scr_session_phase;
/* Copies recovered data. direct_track=-1 starts the original game-mode/name
 * menu; 0..7 starts practice for compatibility with the earlier CLI.
 */
scr_session *scr_session_create(const uint8_t *game,size_t size,int ntsc,
    int direct_track,scr_status *status);
void scr_session_destroy(scr_session *session);
scr_session_phase scr_session_current_phase(const scr_session *session);
scr_menu_page scr_session_current_menu(const scr_session *session);
scr_practice_loop *scr_session_gameplay(scr_session *session);
const uint8_t *scr_session_state(const scr_session *session);
const scr_records *scr_session_records(const scr_session *session);
int scr_session_is_competitive(const scr_session *session);
/* Key handling and advance only queue transitions. The host MUST close AHI
 * before commit, because commit may replace/destroy the mixer-owning loop.
 * No transition can invalidate audio buffers from a key or timer callback.
 */
scr_status scr_session_rawkey(scr_session *session,uint8_t rawkey,uint8_t ascii);
scr_status scr_session_advance(scr_session *session,uint8_t elapsed,unsigned *steps);
int scr_session_transition_pending(const scr_session *session);
scr_status scr_session_commit(scr_session *session);
scr_status scr_session_render(scr_session *session,const uint8_t **rgb);
/* A single native save file. Paths are owned/copied. Save/load failures are
 * displayed in the menu without losing the existing career or terminating.
 */
scr_status scr_session_storage_path(scr_session *session,const char *path);
scr_status scr_session_export(const scr_session *session,uint8_t *output,size_t capacity);
scr_status scr_session_import(scr_session *session,const uint8_t *input,size_t length);
#endif
