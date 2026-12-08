// SPDX-License-Identifier: GPL-3.0-only
// KineticOS Beacon Scan: portrait list of nearby BLE advertisers. Clean-room implementation.
#include <furi.h>
#include <furi_hal_bt.h>
#include <gui/gui.h>
#include <input/input.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <bt/bt_service/bt.h>

/* 64 x 128 portrait layout, following documentation/UI-Kit.md.
 *   Header   0..15    FontPrimary title at x = 4, top y = 4; rule at y = 15
 *   List     16..111  six rows, pitch 16, 14 px tall, x = 2..61
 *   Detail   101      focused entry as "hash  dBm" under the list
 *   Footer   112..127 left position "n/m", center tap = scan, right = Back
 */
#define SCREEN_W       64
#define MARGIN         4
#define CONTENT_W      (SCREEN_W - 2 * MARGIN)
#define TITLE_Y        4
#define RULE_Y         15
#define ROW_TOP        16
#define ROW_PITCH      16
#define ROW_H          14
#define ROW_X          2
#define ROW_W          60
#define ROW_TEXT_X     6
#define ROW_RSSI_X     56
#define VISIBLE_ROWS   6u
#define DETAIL_Y       101
#define FOOTER_Y       116
#define ICON_LEFT_X    4
#define ICON_CENTER_X  26
#define ICON_RIGHT_X   49
#define NOTE_Y_1       44
#define NOTE_Y_2       56
#define NOTE_Y_3       68

/* 16-bit display hash of a 6-byte address (same FNV-1a fold as blebeacon). */
#define BLEBEACON_SCAN_NAME_MAX 16
#define BLEBEACON_SCAN_MAX      16

typedef struct {
    char name[BLEBEACON_SCAN_NAME_MAX + 1];
    uint16_t mac_hash;
    int8_t rssi;
} BleBeaconScanEntry;

static uint16_t kinetic_beacon_scan_mac_hash(const uint8_t mac[6]) {
    uint32_t hash = 2166136261u;
    for(size_t i = 0; i < 6; i++) {
        hash ^= mac[i];
        hash *= 16777619u;
    }
    return (uint16_t)((hash >> 16) ^ (hash & 0xFFFF));
}

typedef struct {
    BleBeaconScanEntry entries[BLEBEACON_SCAN_MAX];
    size_t count;
    size_t selected;
    size_t scroll;
    bool scanning;
} KineticBeaconScanState;

typedef struct {
    Gui* gui;
    Bt* bt;
    ViewPort* view_port;
    FuriMessageQueue* queue;
    FuriMutex* mutex;
    KineticBeaconScanState state;
} KineticBeaconScanApp;

/* ---- scan source ---- */

/* The BT service delivers each advertiser through the scan result callback.
 * The address is shown only as the 16-bit hash from blebeacon, matching the
 * project's privacy choice. */
static void kinetic_beacon_scan_on_result(
    const uint8_t mac[6],
    int8_t rssi,
    const uint8_t* data,
    uint8_t data_len,
    void* context) {
    KineticBeaconScanApp* app = context;
    UNUSED(data);
    UNUSED(data_len);

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    /* Replace a previous sighting of the same address, or append a new one. */
    for(size_t i = 0; i < app->state.count; i++) {
        if(app->state.entries[i].mac_hash == kinetic_beacon_scan_mac_hash(mac)) {
            app->state.entries[i].rssi = rssi;
            furi_mutex_release(app->mutex);
            return;
        }
    }
    if(app->state.count < BLEBEACON_SCAN_MAX) {
        BleBeaconScanEntry* entry = &app->state.entries[app->state.count];
        memset(entry, 0, sizeof(*entry));
        entry->mac_hash = kinetic_beacon_scan_mac_hash(mac);
        entry->name[0] = '\0';
        entry->rssi = rssi;
        app->state.count++;
    }
    furi_mutex_release(app->mutex);
}

static void kinetic_beacon_scan_run(KineticBeaconScanApp* app) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    memset(app->state.entries, 0, sizeof(app->state.entries));
    app->state.count = 0;
    app->state.selected = 0;
    app->state.scroll = 0;
    app->state.scanning = furi_hal_bt_start_observation();
    if(!app->state.scanning) {
        FURI_LOG_E("BeaconScan", "scan start failed");
    } else {
        FURI_LOG_I("BeaconScan", "scan started");
    }
    furi_mutex_release(app->mutex);
}

static void kinetic_beacon_scan_stop(KineticBeaconScanApp* app) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    if(app->state.scanning) {
        furi_hal_bt_stop_observation();
        app->state.scanning = false;
    }
    furi_mutex_release(app->mutex);
}
/* ---- drawing helpers ---- */

static void kinetic_beacon_scan_draw_chrome(Canvas* canvas, const KineticBeaconScanState* state) {
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, MARGIN, TITLE_Y, AlignLeft, AlignTop, "Nearby");
    canvas_draw_line(canvas, MARGIN, RULE_Y, SCREEN_W - MARGIN - 1, RULE_Y);

    /* Footer: position in the list, scan icon, Back icon. */
    canvas_set_font(canvas, FontSecondary);
    if(state->count > 0) {
        char position[24];
        snprintf(
            position,
            sizeof(position),
            "%u/%u",
            (unsigned)(state->selected + 1),
            (unsigned)state->count);
        canvas_draw_str_aligned(canvas, ICON_LEFT_X, FOOTER_Y + 2, AlignLeft, AlignTop, position);
    }

    /* Scan: circular arrow, a ring with an arrow tip. */
    canvas_draw_circle(canvas, ICON_CENTER_X + 5, FOOTER_Y + 5, 4);
    canvas_draw_box(canvas, ICON_CENTER_X + 8, FOOTER_Y + 0, 2, 3);

    /* Back: corner arrow, head at the left, hook down the right side. */
    const int32_t x = ICON_RIGHT_X;
    const int32_t y = FOOTER_Y;
    canvas_draw_line(canvas, x + 1, y + 4, x + 9, y + 4);
    canvas_draw_line(canvas, x + 1, y + 4, x + 4, y + 1);
    canvas_draw_line(canvas, x + 1, y + 4, x + 4, y + 7);
    canvas_draw_line(canvas, x + 9, y + 4, x + 10, y + 5);
    canvas_draw_line(canvas, x + 10, y + 5, x + 10, y + 8);
    canvas_draw_line(canvas, x + 10, y + 8, x + 9, y + 9);
    canvas_draw_line(canvas, x + 9, y + 9, x + 3, y + 9);
}

/* Draws the name (or the address hash when unnamed) and RSSI in one row. */
static void kinetic_beacon_scan_draw_row(
    Canvas* canvas,
    const BleBeaconScanEntry* entry,
    int32_t y,
    bool focused) {
    char label[BLEBEACON_SCAN_NAME_MAX + 1];
    char rssi[8];
    char hash[8];

    snprintf(hash, sizeof(hash), "%04X", (unsigned)entry->mac_hash);
    if(entry->name[0] != '\0') {
        snprintf(label, sizeof(label), "%s", entry->name);
    } else {
        snprintf(label, sizeof(label), "%s", hash);
    }
    snprintf(rssi, sizeof(rssi), "%d", (int)entry->rssi);

    canvas_set_font(canvas, FontSecondary);
    const int32_t rssi_w = (int32_t)canvas_string_width(canvas, rssi);
    const int32_t max_w = ROW_RSSI_X - ROW_TEXT_X - rssi_w - 2;
    /* Trim the label from the end until it fits beside the RSSI. */
    while(label[0] != '\0' && (int32_t)canvas_string_width(canvas, label) > max_w) {
        label[strlen(label) - 1] = '\0';
    }

    canvas_set_color(canvas, ColorBlack);
    if(focused) canvas_draw_rbox(canvas, ROW_X, y, ROW_W, ROW_H, 4);
    canvas_set_color(canvas, focused ? ColorWhite : ColorBlack);
    canvas_draw_str_aligned(canvas, ROW_TEXT_X, y + 2, AlignLeft, AlignTop, label);
    canvas_draw_str_aligned(canvas, ROW_RSSI_X, y + 2, AlignRight, AlignTop, rssi);
    canvas_set_color(canvas, ColorBlack);
}

static void kinetic_beacon_scan_draw_list(Canvas* canvas, const KineticBeaconScanState* state) {
    for(size_t row = 0; row < VISIBLE_ROWS; row++) {
        const size_t index = state->scroll + row;
        if(index >= state->count) break;
        kinetic_beacon_scan_draw_row(
            canvas,
            &state->entries[index],
            ROW_TOP + (int32_t)row * ROW_PITCH,
            index == state->selected);
    }

    /* Full address hash and signal strength for the focused entry. */
    const BleBeaconScanEntry* focus = &state->entries[state->selected];
    char detail[24];
    snprintf(
        detail, sizeof(detail), "%04X  %d dBm", (unsigned)focus->mac_hash, (int)focus->rssi);
    canvas_set_font(canvas, FontSecondary);
    if(canvas_string_width(canvas, detail) > CONTENT_W) {
        snprintf(detail, sizeof(detail), "%04X", (unsigned)focus->mac_hash);
    }
    canvas_draw_str_aligned(canvas, SCREEN_W / 2, DETAIL_Y, AlignCenter, AlignTop, detail);
}

static void kinetic_beacon_scan_draw_unsupported(Canvas* canvas) {
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(
        canvas, SCREEN_W / 2, NOTE_Y_1, AlignCenter, AlignTop, "Scan is not");
    canvas_draw_str_aligned(
        canvas, SCREEN_W / 2, NOTE_Y_2, AlignCenter, AlignTop, "available on");
    canvas_draw_str_aligned(
        canvas, SCREEN_W / 2, NOTE_Y_3, AlignCenter, AlignTop, "this firmware");
}

static void kinetic_beacon_scan_draw_callback(Canvas* canvas, void* context) {
    KineticBeaconScanApp* app = context;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    kinetic_beacon_scan_draw_chrome(canvas, &app->state);
    if(!app->state.scanning && app->state.count == 0) {
        kinetic_beacon_scan_draw_unsupported(canvas);
    } else if(app->state.count == 0) {
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(
            canvas, SCREEN_W / 2, NOTE_Y_2, AlignCenter, AlignTop, "No devices");
    } else {
        kinetic_beacon_scan_draw_list(canvas, &app->state);
    }
    furi_mutex_release(app->mutex);
}

static void kinetic_beacon_scan_input_callback(InputEvent* event, void* context) {
    KineticBeaconScanApp* app = context;
    furi_message_queue_put(app->queue, event, FuriWaitForever);
}

/* ---- input ---- */

static void kinetic_beacon_scan_move(KineticBeaconScanState* state, bool up) {
    if(state->count == 0) return;
    if(up) {
        if(state->selected > 0) state->selected--;
    } else if(state->selected + 1 < state->count) {
        state->selected++;
    }
    /* Keep the focused row inside the visible window. */
    if(state->selected < state->scroll) state->scroll = state->selected;
    if(state->selected >= state->scroll + VISIBLE_ROWS) {
        state->scroll = state->selected + 1 - VISIBLE_ROWS;
    }
}

/* Returns true when the app should exit. */
static bool kinetic_beacon_scan_handle_input(KineticBeaconScanApp* app, const InputEvent* event) {
    const bool press = event->type == InputTypeShort;
    const bool step = press || event->type == InputTypeRepeat;

    if(press && event->key == InputKeyBack) return true;

    if(press && event->key == InputKeyOk) {
        kinetic_beacon_scan_run(app);
    } else if(step && (event->key == InputKeyUp || event->key == InputKeyDown)) {
        kinetic_beacon_scan_move(&app->state, event->key == InputKeyUp);
    }
    return false;
}

/* ---- entry point ---- */

int32_t kinetic_beacon_scan_app(void* p) {
    UNUSED(p);
    KineticBeaconScanApp* app = malloc(sizeof(KineticBeaconScanApp));
    memset(app, 0, sizeof(*app));

    app->bt = furi_record_open(RECORD_BT);
    bt_set_scan_result_callback(app->bt, kinetic_beacon_scan_on_result, app);

    app->queue = furi_message_queue_alloc(8, sizeof(InputEvent));
    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);

    app->view_port = view_port_alloc();
    view_port_set_orientation(app->view_port, ViewPortOrientationVertical);
    view_port_draw_callback_set(app->view_port, kinetic_beacon_scan_draw_callback, app);
    view_port_input_callback_set(app->view_port, kinetic_beacon_scan_input_callback, app);

    app->gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);

    InputEvent event;
    bool exit = false;
    while(!exit) {
        if(furi_message_queue_get(app->queue, &event, FuriWaitForever) == FuriStatusOk) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            exit = kinetic_beacon_scan_handle_input(app, &event);
            furi_mutex_release(app->mutex);
            if(!exit) view_port_update(app->view_port);
        }
    }

    kinetic_beacon_scan_stop(app);
    bt_set_scan_result_callback(app->bt, NULL, NULL);
    furi_record_close(RECORD_BT);

    view_port_enabled_set(app->view_port, false);
    gui_remove_view_port(app->gui, app->view_port);
    furi_record_close(RECORD_GUI);
    view_port_free(app->view_port);
    furi_mutex_free(app->mutex);
    furi_message_queue_free(app->queue);
    free(app);
    return 0;
}
