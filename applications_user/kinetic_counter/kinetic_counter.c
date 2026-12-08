// SPDX-License-Identifier: GPL-3.0-only
// KineticOS Counter: portrait tap counter with a big number. Clean-room implementation.
#include <furi.h>
#include <gui/gui.h>
#include <input/input.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* 64 x 128 portrait layout, following documentation/UI-Kit.md.
 *   Header   0..15    FontPrimary title at x = 4, top y = 4; rule at y = 15
 *   Content  16..111  number centered on y = 64 (FontBigNumbers, FontPrimary if too wide)
 *   Hint     101      "Hold Back" reset gesture, one line of body text
 *   Footer   112..127 12 px slots at y = 116: center x = 26 (tap), right x = 49 (Back)
 */
#define SCREEN_W      64
#define MARGIN        4
#define CONTENT_W     (SCREEN_W - 2 * MARGIN)
#define TITLE_Y       4
#define RULE_Y        15
#define NUMBER_X      (SCREEN_W / 2)
#define NUMBER_Y      64
#define HINT_Y        101
#define FOOTER_Y      116
#define ICON_CENTER_X 26
#define ICON_RIGHT_X  49

/* Input poll is event driven; no timer is needed. */
#define KINETIC_COUNTER_MAX 999999u /* Six digits always fit the screen. */

typedef struct {
    Gui* gui;
    ViewPort* view_port;
    FuriMessageQueue* queue;
    FuriMutex* mutex;
    uint32_t count;
} KineticCounterApp;

/* ---- drawing ---- */

static void kinetic_counter_draw_plus(Canvas* canvas, int32_t x, int32_t y) {
    /* Two-pixel cross in a 10 px box. */
    canvas_draw_box(canvas, x + 4, y, 2, 10);
    canvas_draw_box(canvas, x, y + 4, 10, 2);
}

static void kinetic_counter_draw_back(Canvas* canvas, int32_t x, int32_t y) {
    /* Corner arrow: head at the left, hook down the right side. */
    canvas_draw_line(canvas, x + 1, y + 4, x + 9, y + 4);
    canvas_draw_line(canvas, x + 1, y + 4, x + 4, y + 1);
    canvas_draw_line(canvas, x + 1, y + 4, x + 4, y + 7);
    canvas_draw_line(canvas, x + 9, y + 4, x + 10, y + 5);
    canvas_draw_line(canvas, x + 10, y + 5, x + 10, y + 8);
    canvas_draw_line(canvas, x + 10, y + 8, x + 9, y + 9);
    canvas_draw_line(canvas, x + 9, y + 9, x + 3, y + 9);
}

static void kinetic_counter_draw_callback(Canvas* canvas, void* context) {
    KineticCounterApp* app = context;
    char text[12];
    snprintf(text, sizeof(text), "%u", (unsigned)app->count);

    furi_mutex_acquire(app->mutex, FuriWaitForever);

    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, MARGIN, TITLE_Y, AlignLeft, AlignTop, "Count");
    canvas_draw_line(canvas, MARGIN, RULE_Y, SCREEN_W - MARGIN - 1, RULE_Y);

    canvas_set_font(canvas, FontBigNumbers);
    if(canvas_string_width(canvas, text) > CONTENT_W) canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, NUMBER_X, NUMBER_Y, AlignCenter, AlignCenter, text);

    canvas_set_font(canvas, FontSecondary);
    if(canvas_string_width(canvas, "Hold Back reset") <= CONTENT_W) {
        canvas_draw_str_aligned(
            canvas, NUMBER_X, HINT_Y, AlignCenter, AlignTop, "Hold Back reset");
    } else {
        canvas_draw_str_aligned(canvas, NUMBER_X, HINT_Y, AlignCenter, AlignTop, "Hold Back");
    }

    kinetic_counter_draw_plus(canvas, ICON_CENTER_X, FOOTER_Y);
    kinetic_counter_draw_back(canvas, ICON_RIGHT_X, FOOTER_Y);

    furi_mutex_release(app->mutex);
}

static void kinetic_counter_input_callback(InputEvent* event, void* context) {
    KineticCounterApp* app = context;
    furi_message_queue_put(app->queue, event, FuriWaitForever);
}

/* ---- input ---- */

/* Returns true when the app should exit. */
static bool kinetic_counter_handle_input(KineticCounterApp* app, const InputEvent* event) {
    if(event->key == InputKeyBack) {
        /* Short Back exits. Long Back resets; the firmware sends no Short after a Long. */
        if(event->type == InputTypeShort) return true;
        if(event->type == InputTypeLong) app->count = 0;
        return false;
    }

    if(event->type == InputTypeShort && event->key == InputKeyOk) {
        if(app->count < KINETIC_COUNTER_MAX) app->count++;
    }
    return false;
}

/* ---- entry point ---- */

int32_t kinetic_counter_app(void* p) {
    UNUSED(p);
    KineticCounterApp* app = malloc(sizeof(KineticCounterApp));
    memset(app, 0, sizeof(*app));

    app->queue = furi_message_queue_alloc(8, sizeof(InputEvent));
    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);

    app->view_port = view_port_alloc();
    view_port_set_orientation(app->view_port, ViewPortOrientationVertical);
    view_port_draw_callback_set(app->view_port, kinetic_counter_draw_callback, app);
    view_port_input_callback_set(app->view_port, kinetic_counter_input_callback, app);

    app->gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);

    InputEvent event;
    bool exit = false;
    while(!exit) {
        if(furi_message_queue_get(app->queue, &event, FuriWaitForever) == FuriStatusOk) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            exit = kinetic_counter_handle_input(app, &event);
            furi_mutex_release(app->mutex);
            if(!exit) view_port_update(app->view_port);
        }
    }

    view_port_enabled_set(app->view_port, false);
    gui_remove_view_port(app->gui, app->view_port);
    furi_record_close(RECORD_GUI);
    view_port_free(app->view_port);
    furi_mutex_free(app->mutex);
    furi_message_queue_free(app->queue);
    free(app);
    return 0;
}
