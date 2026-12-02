// SPDX-License-Identifier: GPL-3.0-only
// KineticOS Field Scan: detects nearby NFC and RFID reader fields. Clean-room implementation.
#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <input/input.h>
#include <notification/notification.h>
#include <notification/notification_messages.h>

#include <stdio.h>
#include <string.h>

/* Poll period. Each tick alternates NFC (13.56 MHz) and RFID (125 kHz)
 * field detection because both HALs share TIM1 and gpio_nfc_irq_rfid_pull. */
#define KINETIC_DETECTOR_POLL_MS 120

/* 64 x 128 portrait layout, following documentation/UI-Kit.md.
 *   Header   0..15    FontPrimary title at x = 4, top y = 4; rule at y = 15, x = 4..59
 *   Content  16..111  two stacked chips (y = 20, 39), status at y = 62/74,
 *                     hit count at y = 88, alert hint at y = 101
 *   Footer   112..127 12 px slots at y = 116: center x = 26 (OK), right x = 49 (Back)
 */
#define SCREEN_W       64
#define MARGIN         4
#define CONTENT_W      (SCREEN_W - 2 * MARGIN)
#define TITLE_Y        4
#define RULE_Y         15
#define CHIP_NFC_Y     20
#define CHIP_RFID_Y    39 /* First chip bottom + 4 px gap. */
#define CHIP_H         15
#define CHIP_PAD       8
#define CHIP_TEXT_BASE 11 /* Baseline inside the chip: 4 px clear above and below. */
#define STATUS_Y       62 /* Second chip bottom + 8 px gap. */
#define STATUS_PITCH   12
#define COUNT_Y        88
#define HINT_Y         101
#define FOOTER_Y       116
#define ICON_CENTER_X  26
#define ICON_RIGHT_X   49

typedef struct {
    bool nfc_ready; /* NFC HAL acquired and field detection running. */
    bool nfc_field;
    bool rfid_field;
    bool alerts;
    uint32_t hits; /* Rising edges of "any field present". */
} KineticDetectorState;

typedef struct {
    Gui* gui;
    ViewPort* view_port;
    NotificationApp* notifications;
    FuriMessageQueue* queue;
    FuriMutex* mutex;
    KineticDetectorState state;
} KineticDetectorApp;

/* Short buzz and beep with a green blink. The notification service honours
 * the user's global vibro and sound settings. */
static const NotificationSequence kinetic_detector_alert = {
    &message_green_255,
    &message_vibro_on,
    &message_note_c7,
    &message_delay_50,
    &message_sound_off,
    &message_vibro_off,
    &message_green_0,
    NULL,
};

/* ---- hardware ---- */

static bool kinetic_detector_nfc_probe(bool* nfc_available) {
    if(furi_hal_nfc_is_hal_ready() != FuriHalNfcErrorNone) {
        *nfc_available = false;
        return false;
    }
    if(furi_hal_nfc_acquire() != FuriHalNfcErrorNone) {
        *nfc_available = false;
        return false;
    }
    *nfc_available = true;
    bool present = false;
    if(furi_hal_nfc_low_power_mode_stop() == FuriHalNfcErrorNone) {
        furi_hal_nfc_field_detect_start();
        furi_delay_ms(5);
        present = furi_hal_nfc_field_is_present();
        furi_hal_nfc_field_detect_stop();
    }
    furi_hal_nfc_low_power_mode_start();
    furi_hal_nfc_release();
    return present;
}

static bool kinetic_detector_rfid_probe(void) {
    furi_hal_rfid_field_detect_start();
    furi_delay_ms(110);
    uint32_t frequency = 0;
    const bool present = furi_hal_rfid_field_is_present(&frequency);
    furi_hal_rfid_field_detect_stop();
    return present;
}

/* ---- drawing ---- */

static void draw_header(Canvas* canvas, const char* title) {
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, MARGIN, TITLE_Y, AlignLeft, AlignTop, title);
    canvas_draw_line(canvas, MARGIN, RULE_Y, SCREEN_W - MARGIN - 1, RULE_Y);
}

/* Square status chip, centered in the content column. Filled = field present. */
static void draw_chip(Canvas* canvas, int32_t y, const char* label, bool filled) {
    canvas_set_font(canvas, FontSecondary);
    int32_t width = (int32_t)canvas_string_width(canvas, label) + 2 * CHIP_PAD;
    if(width > CONTENT_W) width = CONTENT_W;
    int32_t x = (SCREEN_W - width) / 2;

    canvas_set_color(canvas, ColorBlack);
    if(filled) {
        canvas_draw_box(canvas, x, y, (size_t)width, CHIP_H);
        canvas_set_color(canvas, ColorWhite);
    } else {
        canvas_draw_frame(canvas, x, y, (size_t)width, CHIP_H);
    }
    canvas_draw_str_aligned(canvas, x + width / 2, y + CHIP_TEXT_BASE, AlignCenter, AlignBottom, label);
    canvas_set_color(canvas, ColorBlack);
}

/* Result line in FontPrimary, or FontSecondary when it would pass the column. */
static void draw_status_line(Canvas* canvas, int32_t y, const char* text) {
    canvas_set_font(canvas, FontPrimary);
    if(canvas_string_width(canvas, text) > CONTENT_W) canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, SCREEN_W / 2, y, AlignCenter, AlignTop, text);
}

static void draw_icon_toggle(Canvas* canvas, int32_t x, int32_t y) {
    /* Up and down chevrons: OK flips between two values. */
    for(int32_t d = 0; d < 2; d++) {
        canvas_draw_line(canvas, x + 2, y + 4 + d, x + 5, y + 1 + d);
        canvas_draw_line(canvas, x + 6, y + 1 + d, x + 9, y + 4 + d);
        canvas_draw_line(canvas, x + 2, y + 7 - d, x + 5, y + 10 - d);
        canvas_draw_line(canvas, x + 6, y + 10 - d, x + 9, y + 7 - d);
    }
}

static void draw_icon_back(Canvas* canvas, int32_t x, int32_t y) {
    /* Corner arrow: head at the left, hook down the right side. */
    canvas_draw_line(canvas, x + 1, y + 4, x + 9, y + 4);
    canvas_draw_line(canvas, x + 1, y + 4, x + 4, y + 1);
    canvas_draw_line(canvas, x + 1, y + 4, x + 4, y + 7);
    canvas_draw_line(canvas, x + 9, y + 4, x + 10, y + 5);
    canvas_draw_line(canvas, x + 10, y + 5, x + 10, y + 8);
    canvas_draw_line(canvas, x + 10, y + 8, x + 9, y + 9);
    canvas_draw_line(canvas, x + 9, y + 9, x + 3, y + 9);
}

static void kinetic_detector_draw(Canvas* canvas, const KineticDetectorState* state) {
    canvas_clear(canvas);
    draw_header(canvas, "Field Scan");
    draw_chip(canvas, CHIP_NFC_Y, "13.56 NFC", state->nfc_field);
    draw_chip(canvas, CHIP_RFID_Y, "125k RFID", state->rfid_field);

    const char* line1;
    const char* line2;
    if(state->nfc_field && state->rfid_field) {
        line1 = "Dual field";
        line2 = "found";
    } else if(state->nfc_field) {
        line1 = "NFC reader";
        line2 = "found";
    } else if(state->rfid_field) {
        line1 = "RFID reader";
        line2 = "found";
    } else if(!state->nfc_ready) {
        line1 = "NFC busy";
        line2 = "RFID only";
    } else {
        line1 = "Hold near";
        line2 = "reader";
    }
    draw_status_line(canvas, STATUS_Y, line1);
    draw_status_line(canvas, STATUS_Y + STATUS_PITCH, line2);

    char count[16];
    snprintf(count, sizeof(count), "Hits %u", (unsigned)(state->hits % 10000u));
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, SCREEN_W / 2, COUNT_Y, AlignCenter, AlignTop, count);
    canvas_draw_str_aligned(
        canvas, SCREEN_W / 2, HINT_Y, AlignCenter, AlignTop, state->alerts ? "Alert on" : "Alert off");

    draw_icon_toggle(canvas, ICON_CENTER_X, FOOTER_Y);
    draw_icon_back(canvas, ICON_RIGHT_X, FOOTER_Y);
}

/* ---- view port callbacks ---- */

static void kinetic_detector_draw_callback(Canvas* canvas, void* context) {
    KineticDetectorApp* app = context;
    KineticDetectorState snapshot;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    snapshot = app->state;
    furi_mutex_release(app->mutex);
    kinetic_detector_draw(canvas, &snapshot);
}

static void kinetic_detector_input_callback(InputEvent* event, void* context) {
    KineticDetectorApp* app = context;
    furi_message_queue_put(app->queue, event, FuriWaitForever);
}

/* ---- entry point ---- */

int32_t kinetic_detector_app(void* p) {
    UNUSED(p);
    KineticDetectorApp* app = malloc(sizeof(KineticDetectorApp));
    memset(app, 0, sizeof(*app));
    app->state.alerts = true;

    app->queue = furi_message_queue_alloc(8, sizeof(InputEvent));
    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->notifications = furi_record_open(RECORD_NOTIFICATION);
    app->state.nfc_ready = true;

    app->view_port = view_port_alloc();
    view_port_set_orientation(app->view_port, ViewPortOrientationVertical);
    view_port_draw_callback_set(app->view_port, kinetic_detector_draw_callback, app);
    view_port_input_callback_set(app->view_port, kinetic_detector_input_callback, app);

    app->gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);
    view_port_update(app->view_port);

    bool any_before = false;
    bool exit = false;
    InputEvent event;
    while(!exit) {
        bool toggle = false;
        while(furi_message_queue_get(app->queue, &event, 0) == FuriStatusOk) {
            if(event.type == InputTypeShort && event.key == InputKeyBack) {
                exit = true;
            } else if(event.type == InputTypeShort && event.key == InputKeyOk) {
                toggle = true;
            }
        }
        if(exit) break;

        /* Probe NFC then RFID sequentially (both share TIM1 + IRQ/pull pin). */
        bool nfc_ready = false;
        const bool nfc = kinetic_detector_nfc_probe(&nfc_ready);
        const bool rfid = kinetic_detector_rfid_probe();
        const bool any = nfc || rfid;

        furi_mutex_acquire(app->mutex, FuriWaitForever);
        if(toggle) app->state.alerts = !app->state.alerts;
        app->state.nfc_ready = nfc_ready;
        app->state.nfc_field = nfc;
        app->state.rfid_field = rfid;
        if(any && !any_before && app->state.hits < UINT32_MAX) app->state.hits++;
        const bool alert = any && !any_before && app->state.alerts;
        furi_mutex_release(app->mutex);

        if(alert) notification_message(app->notifications, &kinetic_detector_alert);
        any_before = any;
        view_port_update(app->view_port);

        /* Wait briefly for input before next probe cycle. */
        if(furi_message_queue_get(app->queue, &event, KINETIC_DETECTOR_POLL_MS) == FuriStatusOk) {
            if(event.type == InputTypeShort && event.key == InputKeyBack) {
                exit = true;
            } else if(event.type == InputTypeShort && event.key == InputKeyOk) {
                furi_mutex_acquire(app->mutex, FuriWaitForever);
                app->state.alerts = !app->state.alerts;
                furi_mutex_release(app->mutex);
                view_port_update(app->view_port);
            }
        }
    }

    notification_message(app->notifications, &sequence_reset_vibro);
    notification_message(app->notifications, &sequence_reset_sound);
    notification_message(app->notifications, &sequence_reset_green);

    view_port_enabled_set(app->view_port, false);
    gui_remove_view_port(app->gui, app->view_port);
    furi_record_close(RECORD_GUI);
    furi_record_close(RECORD_NOTIFICATION);
    view_port_free(app->view_port);
    furi_mutex_free(app->mutex);
    furi_message_queue_free(app->queue);
    free(app);
    return 0;
}
