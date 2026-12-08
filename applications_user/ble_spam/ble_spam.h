#pragma once

#include <furi.h>
#include <gui/gui.h>
#include <gui/view.h>
#include <gui/view_dispatcher.h>
#include <storage/storage.h>

#include "ble_spam_radio.h"

#define BLE_SPAM_NAME_COUNT 12
#define BLE_SPAM_MODE_COUNT 3

/* Flood targets. Each one advertises a specific protocol record so a real
 * device family reacts: Apple devices pop up Continuity prompts, Android
 * shows Fast Pair, Samsung shows EasySetup, Windows shows Swift Pair.
 * "Everything" rotates all of them; the BT-name modes spin names only. */
typedef enum {
    BleSpamFloodApple,
    BleSpamFloodAndroid,
    BleSpamFloodSamsung,
    BleSpamFloodWindows,
    BleSpamFloodToys,
    BleSpamFloodEverything,
    BleSpamFloodCount,
} BleSpamFlood;

typedef enum {
    BleSpamViewMain,
} BleSpamViewId;

typedef enum {
    BleSpamScreenIntro,
    BleSpamScreenMenu,
} BleSpamScreen;

typedef enum {
    BleSpamModeNames, /* rotate Kinetic-branded names only */
    BleSpamModeHid, /* fixed name, HID profile: shows in BT device lists */
    BleSpamModeFlood, /* rotate protocol records for the chosen target */
    BleSpamModeCount,
} BleSpamMode;

typedef enum {
    BleSpamRowMode,
    BleSpamRowTarget,
    BleSpamRowInterval,
    BleSpamRowCount,
} BleSpamRow;

/* The menu shows five rows: three mode starters, then interval and target.
 * Rows 3 and 4 are the interval and target steppers. */
#define BLE_SPAM_MENU_ROWS 5

typedef enum {
    BleSpamEventSave = 1,
} BleSpamEvent;

typedef struct {
    bool intro_seen;
    uint8_t interval_idx;
    uint8_t target_idx;
} BleSpamSettings;

typedef struct {
    Gui* gui;
    Storage* storage;
    ViewDispatcher* view_dispatcher;
    View* view;
    BleSpamViewId current_view;

    BleSpamSettings settings;
    BleSpamRadioSnapshot snapshot;

    BleSpamScreen screen;
    uint8_t menu_cursor;

    bool active;
    BleSpamMode active_mode;
    uint32_t counter;
    uint8_t name_idx;
    uint8_t flood_idx; /* rotates through the flood records when active */
    uint32_t started_tick;
    uint32_t changed_tick;

    bool radio_error;
} BleSpamApp;

#define BLE_SPAM_INTERVAL_COUNT 4

extern const uint16_t ble_spam_interval_ms[BLE_SPAM_INTERVAL_COUNT];
extern const char* const ble_spam_interval_label[BLE_SPAM_INTERVAL_COUNT];
extern const char* const ble_spam_names[BLE_SPAM_NAME_COUNT];
extern const char* const ble_spam_mode_label[BleSpamModeCount];
extern const char* const ble_spam_target_label[BleSpamFloodCount];

/* Short labels that always fit the 64 px portrait column, even beside a value. */
extern const char* const ble_spam_row_label[BleSpamModeCount + 2];

/* Start spinning in `mode`. Call with the view model locked. */
void ble_spam_app_start(BleSpamApp* app, BleSpamMode mode);
void ble_spam_app_stop(BleSpamApp* app);
/* Seconds left before the 3-minute auto-off, 0 when stopped. */
uint32_t ble_spam_app_remaining_s(const BleSpamApp* app);

View* ble_spam_view_alloc(BleSpamApp* app);
void ble_spam_view_free(View* view);
