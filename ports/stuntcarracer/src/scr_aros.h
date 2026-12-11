#ifndef SCR_AROS_H
#define SCR_AROS_H
#include <stddef.h>
#include <stdint.h>
#include "scr_input.h"

/* Actual Intuition/cybergraphics backend. This header is host-neutral so a
 * caller can keep platform declarations out of game state. Implementation
 * requires real AROS headers/libraries and is not a portable host mock.
 */
typedef struct scr_aros scr_aros;
typedef enum {
    SCR_AROS_OK, SCR_AROS_BAD_ARGUMENT, SCR_AROS_NO_MEMORY,
    SCR_AROS_NO_INTUITION, SCR_AROS_NO_CYBERGRAPHICS,
    SCR_AROS_NO_PUBLIC_SCREEN, SCR_AROS_UNSUPPORTED_SCREEN,
    SCR_AROS_NO_WINDOW, SCR_AROS_DRAW_FAILED
} scr_aros_result;

typedef enum {
    SCR_AROS_EVENT_NONE, SCR_AROS_EVENT_RAWKEY, SCR_AROS_EVENT_CLOSE,
    SCR_AROS_EVENT_RESIZE, SCR_AROS_EVENT_REFRESH,
    SCR_AROS_EVENT_FOCUS_LOST, SCR_AROS_EVENT_FOCUS_GAINED
} scr_aros_event_kind;

typedef struct {
    scr_aros_event_kind kind;
    uint16_t rawkey, qualifier;
    scr_key_action key_action;
    uint16_t inner_width, inner_height;
    uint8_t repeated;
    scr_aros_result redraw_result;
} scr_aros_event;

/* Open on the current public RTG screen. inner_width/height are initial window
 * client dimensions (1..32700). scr_aros_open takes 320x200 RGB24 frames.
 * scr_aros_open_canvas uses the given RGB24 frame size and fits the initial
 * client area to the screen if needed.
 * Calls and cleanup must occur on the task that owns the returned window.
 * The handle owns a copied title and last-frame pixels. No caller buffer is
 * retained. Returns NULL with status on failure, unwinding acquired resources.
 */
scr_aros *scr_aros_open(const char *title, uint16_t inner_width,
                         uint16_t inner_height, scr_aros_result *status);
scr_aros *scr_aros_open_canvas(const char *title, uint16_t width, uint16_t height,
                              scr_aros_result *status);
void scr_aros_inner_size(const scr_aros *backend, uint16_t *width, uint16_t *height);
void scr_aros_close(scr_aros *backend);
scr_aros_result scr_aros_present_rgb(scr_aros *backend, const uint8_t *rgb,
                                     size_t rgb_size);
/* Nonblocking: 1 event, 0 empty, -1 bad arguments. Every dequeued IntuiMessage
 * is replied before return; the caller never receives or owns an OS message.
 * Closing is a request only; call scr_aros_close after leaving the game loop.
 */
int scr_aros_poll(scr_aros *backend, scr_input *input, scr_aros_event *event);
/* Exec signal bit mask for the current window UserPort. The caller may combine
 * it with a timer/audio/CTRL-C mask in Wait(); no timing policy is imposed here.
 */
uint32_t scr_aros_signal_mask(const scr_aros *backend);

struct Screen;
/* Borrowed until scr_aros_close. */
struct Screen *scr_aros_screen(const scr_aros *backend);
const char *scr_aros_result_string(scr_aros_result status);
#endif
