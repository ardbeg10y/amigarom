/* Real AROS API implementation, built with the MACPPC PPC64 SDK.
 * See docs/AROS.md for API references and validation boundaries.
 */
#ifndef __AROS__
#error "scr_aros.c requires a real AROS SDK; it is not a host backend"
#endif

#include "scr_aros.h"
#include "scr_data.h"
#include <stdlib.h>
#include <string.h>
#include <exec/types.h>
#include <exec/ports.h>
#include <intuition/intuition.h>
#include <cybergraphx/cybergraphics.h>
#include <devices/inputevent.h>
#include <utility/tagitem.h>

struct scr_aros {
    struct IntuitionBase *intuition;
    struct Library *cybergraphics;
    struct Screen *screen;
    struct Window *window;
    uint8_t *last_rgb;
    uint8_t *scaled_tile;
    unsigned frame_width, frame_height;
    size_t frame_size;
    char title[128];
};

/* Per-context bases, supported by the SDK's generated proto/inline headers.
 * Exec's SysBase is supplied by the target's normal application startup.
 */
#define __INTUITION_NOLIBBASE__
#define __CYBERGRAPHICS_NOLIBBASE__
#define __INTUITION_LIBBASE (backend->intuition)
#define __CYBERGRAPHICS_LIBBASE (backend->cybergraphics)
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/cybergraphics.h>

void scr_aros_inner_size(const scr_aros *backend, uint16_t *width, uint16_t *height) {
    int w = (int)backend->window->Width - backend->window->BorderLeft - backend->window->BorderRight;
    int h = (int)backend->window->Height - backend->window->BorderTop - backend->window->BorderBottom;
    *width = w > 0 ? (uint16_t)w : 0;
    *height = h > 0 ? (uint16_t)h : 0;
}

static scr_aros_result redraw(scr_aros *backend) {
    uint16_t width, height;
    unsigned tile_x, tile_y;
    scr_aros_inner_size(backend, &width, &height);
    if (!width || !height) return SCR_AROS_OK;
    if (width == backend->frame_width && height == backend->frame_height && width <= UINT16_MAX / 3u) {
        (void)WritePixelArray(backend->last_rgb, 0, 0, (UWORD)(width * 3u),
            backend->window->RPort, (UWORD)backend->window->BorderLeft,
            (UWORD)backend->window->BorderTop, width, height, (UBYTE)RECTFMT_RGB);
        return SCR_AROS_OK;
    }
    /* The firmware framebuffer cannot create the temporary bitmaps used by
     * ScalePixelArray. Scale explicit RGB bytes here, then write bounded tiles
     * directly. A tile's stride fits UWORD even for very wide resized windows.
     * Integer nearest-neighbour sampling preserves the original pixel artwork.
     */
    for (tile_y = 0; tile_y < height; tile_y += 16u) {
        unsigned tile_h = (unsigned)height - tile_y;
        if (tile_h > 16u) tile_h = 16u;
        for (tile_x = 0; tile_x < width; tile_x += 4096u) {
            unsigned tile_w = (unsigned)width - tile_x, x, y;
            if (tile_w > 4096u) tile_w = 4096u;
            for (y = 0; y < tile_h; ++y) {
                unsigned source_y = (tile_y + y) * backend->frame_height / height;
                for (x = 0; x < tile_w; ++x) {
                    unsigned source_x = (tile_x + x) * backend->frame_width / width;
                    memcpy(backend->scaled_tile + (y * tile_w + x) * 3u,
                           backend->last_rgb + (source_y * backend->frame_width + source_x) * 3u, 3);
                }
            }
            /* Zero is valid for a fully clipped/hidden tile. The API returns
             * a pixel count, not an error code or proof of display delivery.
             */
            (void)WritePixelArray(backend->scaled_tile, 0, 0, (UWORD)(tile_w * 3u),
                backend->window->RPort,
                (UWORD)((int)tile_x + backend->window->BorderLeft),
                (UWORD)((int)tile_y + backend->window->BorderTop),
                (UWORD)tile_w, (UWORD)tile_h, (UBYTE)RECTFMT_RGB);
        }
    }
    return SCR_AROS_OK;
}

static scr_aros *open_rgb_window(const char *title, uint16_t width, uint16_t height,
    unsigned frame_width, unsigned frame_height, BOOL fit_screen, scr_aros_result *status) {
    scr_aros *backend = NULL;
    scr_aros_result failure = SCR_AROS_OK;
    size_t i;
    if (status) *status = SCR_AROS_OK;
    if (!width || !height || width > 32700u || height > 32700u) {
        if (status) *status = SCR_AROS_BAD_ARGUMENT;
        return NULL;
    }
    backend = calloc(1, sizeof(*backend));
    if (!backend) { failure = SCR_AROS_NO_MEMORY; goto fail; }
    backend->frame_width = frame_width;
    backend->frame_height = frame_height;
    backend->frame_size = (size_t)frame_width * frame_height * 3u;
    backend->last_rgb = calloc(backend->frame_size, 1);
    if (!backend->last_rgb) { failure = SCR_AROS_NO_MEMORY; goto fail; }
    backend->scaled_tile = malloc(4096u * 16u * 3u);
    if (!backend->scaled_tile) { failure = SCR_AROS_NO_MEMORY; goto fail; }
    if (!title) title = "Stunt Car Racer";
    for (i = 0; i + 1u < sizeof(backend->title) && title[i]; ++i) backend->title[i] = title[i];
    backend->title[i] = '\0';
    backend->intuition = (struct IntuitionBase *)OpenLibrary((CONST_STRPTR)"intuition.library", 39);
    if (!backend->intuition) { failure = SCR_AROS_NO_INTUITION; goto fail; }
    backend->cybergraphics = OpenLibrary((CONST_STRPTR)"cybergraphics.library", 40);
    if (!backend->cybergraphics) { failure = SCR_AROS_NO_CYBERGRAPHICS; goto fail; }
    backend->screen = LockPubScreen(NULL);
    if (!backend->screen) { failure = SCR_AROS_NO_PUBLIC_SCREEN; goto fail; }
    if (!GetCyberMapAttr(backend->screen->RastPort.BitMap, CYBRMATTR_ISCYBERGFX) ||
        GetCyberMapAttr(backend->screen->RastPort.BitMap, CYBRMATTR_DEPTH) <= 8u) {
        failure = SCR_AROS_UNSUPPORTED_SCREEN;
        goto fail;
    }
    {
        struct TagItem tags[] = {
            {WA_CustomScreen, (IPTR)backend->screen},
            {WA_Title, (IPTR)backend->title},
            {WA_InnerWidth, (IPTR)width}, {WA_InnerHeight, (IPTR)height},
            {WA_AutoAdjust, (IPTR)fit_screen},
            {WA_MinWidth, 64}, {WA_MinHeight, 64},
            {WA_MaxWidth, (IPTR)-1}, {WA_MaxHeight, (IPTR)-1},
            {WA_DragBar, TRUE}, {WA_DepthGadget, TRUE}, {WA_CloseGadget, TRUE},
            {WA_SizeGadget, TRUE}, {WA_Activate, TRUE}, {WA_SmartRefresh, TRUE},
            {WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_RAWKEY | IDCMP_NEWSIZE |
                       IDCMP_REFRESHWINDOW | IDCMP_ACTIVEWINDOW | IDCMP_INACTIVEWINDOW},
            {TAG_DONE, 0}
        };
        backend->window = OpenWindowTagList(NULL, tags);
    }
    if (!backend->window) { failure = SCR_AROS_NO_WINDOW; goto fail; }
    failure = redraw(backend);
    if (failure != SCR_AROS_OK) goto fail;
    return backend;
fail:
    scr_aros_close(backend);
    if (status) *status = failure;
    return NULL;
}

scr_aros *scr_aros_open(const char *title, uint16_t width, uint16_t height, scr_aros_result *status) {
    return open_rgb_window(title, width, height, SCR_WIDTH, SCR_HEIGHT, FALSE, status);
}

scr_aros *scr_aros_open_canvas(const char *title, uint16_t width, uint16_t height,
    scr_aros_result *status) {
    return open_rgb_window(title, width, height, width, height, TRUE, status);
}

void scr_aros_close(scr_aros *backend) {
    if (!backend) return;
    /* This window has its own Intuition-created UserPort. AROS CloseWindow
     * stops delivery, replies any remaining queued messages and deletes that
     * port. We never hold an unreplied message across a public API call.
     */
    if (backend->window) {
        CloseWindow(backend->window);
        backend->window = NULL;
    }
    if (backend->screen) {
        UnlockPubScreen(NULL, backend->screen);
        backend->screen = NULL;
    }
    if (backend->cybergraphics) CloseLibrary(backend->cybergraphics);
    if (backend->intuition) CloseLibrary((struct Library *)backend->intuition);
    free(backend->scaled_tile);
    free(backend->last_rgb);
    free(backend);
}

scr_aros_result scr_aros_present_rgb(scr_aros *backend, const uint8_t *rgb,
                                     size_t size) {
    if (!backend || !backend->window || !rgb || size != backend->frame_size) return SCR_AROS_BAD_ARGUMENT;
    memcpy(backend->last_rgb, rgb, size);
    return redraw(backend);
}

int scr_aros_poll(scr_aros *backend, scr_input *input, scr_aros_event *event) {
    struct IntuiMessage *message;
    ULONG message_class;
    UWORD code, qualifier;
    if (!backend || !backend->window || !input || !event) return -1;
    memset(event, 0, sizeof(*event));
    for (;;) {
        message = (struct IntuiMessage *)GetMsg(backend->window->UserPort);
        if (!message) return 0;
        message_class = message->Class;
        code = message->Code;
        qualifier = message->Qualifier;
        ReplyMsg((struct Message *)message);
        scr_aros_inner_size(backend, &event->inner_width, &event->inner_height);
        switch (message_class) {
        case IDCMP_RAWKEY:
            event->kind = SCR_AROS_EVENT_RAWKEY;
            event->rawkey = (uint16_t)code;
            event->qualifier = (uint16_t)qualifier;
            event->repeated = (qualifier & IEQUALIFIER_REPEAT) != 0;
            /* OS-generated repeat is not another physical press in the
             * original CIA handler; do not retrigger trainers or consumed keys.
             */
            if (!event->repeated && code <= 0xffu)
                event->key_action = scr_input_rawkey(input, (uint8_t)code);
            return 1;
        case IDCMP_CLOSEWINDOW:
            event->kind = SCR_AROS_EVENT_CLOSE;
            return 1;
        case IDCMP_NEWSIZE:
            event->kind = SCR_AROS_EVENT_RESIZE;
            event->redraw_result = redraw(backend);
            return 1;
        case IDCMP_REFRESHWINDOW:
            event->kind = SCR_AROS_EVENT_REFRESH;
            BeginRefresh(backend->window);
            event->redraw_result = redraw(backend);
            EndRefresh(backend->window, TRUE);
            return 1;
        case IDCMP_INACTIVEWINDOW:
            event->kind = SCR_AROS_EVENT_FOCUS_LOST;
            memset(input->keyboard, 0, sizeof(input->keyboard));
            scr_input_set_joystick(input, 0);
            return 1;
        case IDCMP_ACTIVEWINDOW:
            event->kind = SCR_AROS_EVENT_FOCUS_GAINED;
            return 1;
        default:
            break;
        }
    }
}

uint32_t scr_aros_signal_mask(const scr_aros *backend) {
    if (!backend || !backend->window || !backend->window->UserPort ||
        backend->window->UserPort->mp_SigBit >= 32u) return 0;
    return UINT32_C(1) << backend->window->UserPort->mp_SigBit;
}

struct Screen *scr_aros_screen(const scr_aros *backend) {
    return backend->screen;
}

const char *scr_aros_result_string(scr_aros_result status) {
    switch (status) {
    case SCR_AROS_OK: return "ok";
    case SCR_AROS_BAD_ARGUMENT: return "invalid AROS backend arguments";
    case SCR_AROS_NO_MEMORY: return "cannot allocate AROS backend buffers";
    case SCR_AROS_NO_INTUITION: return "cannot open intuition.library V39";
    case SCR_AROS_NO_CYBERGRAPHICS: return "cannot open cybergraphics.library V40";
    case SCR_AROS_NO_PUBLIC_SCREEN: return "cannot lock public screen";
    case SCR_AROS_UNSUPPORTED_SCREEN: return "requires an RTG public screen deeper than 8 bits";
    case SCR_AROS_NO_WINDOW: return "cannot open Intuition window";
    case SCR_AROS_DRAW_FAILED: return "ScalePixelArray reported failure";
    default: return "unknown AROS backend error";
    }
}
