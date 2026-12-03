#pragma once

#include <furi.h>
#include <gui/gui.h>
#include <gui/view.h>
#include <gui/view_dispatcher.h>
#include <storage/storage.h>

#include "ble_spam_radio.h"

#define BLE_SPAM_NAME_COUNT 12
#define BLE_SPAM_MODE_COUNT 3

typedef enum {
    BleSpamViewMain,
} BleSpamViewId;

typedef enum {
    BleSpamScreenIntro,
    BleSpamScreenMenu,
} BleSpamScreen;

typedef enum {
    BleSpamModeNames, /* rotate Kinetic-branded names only */
    BleSpamModePayloads, /* fixed name + Kinetic manufacturer test payload */
    BleSpamModeBoth, /* rotate names and carry the payload */
    BleSpamModeCount,
} BleSpamMode;

typedef enum {
    BleSpamRowNames,
    BleSpamRowPayloads,
    BleSpamRowBoth,
    BleSpamRowInterval,
    BleSpamRowCount,
} BleSpamRow;

typedef enum {
    BleSpamEventSave = 1,
} BleSpamEvent;

typedef struct {
    bool intro_seen;
    uint8_t interval_idx;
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
    uint32_t started_tick;
    uint32_t changed_tick;

    bool radio_error;
} BleSpamApp;

#define BLE_SPAM_INTERVAL_COUNT 4

extern const uint16_t ble_spam_interval_ms[BLE_SPAM_INTERVAL_COUNT];
extern const char* const ble_spam_interval_label[BLE_SPAM_INTERVAL_COUNT];
extern const char* const ble_spam_names[BLE_SPAM_NAME_COUNT];
extern const char* const ble_spam_mode_label[BLE_SPAM_MODE_COUNT];

/* Start spinning in `mode`. Call with the view model locked. */
void ble_spam_app_start(BleSpamApp* app, BleSpamMode mode);
void ble_spam_app_stop(BleSpamApp* app);
/* Seconds left before the 3-minute auto-off, 0 when stopped. */
uint32_t ble_spam_app_remaining_s(const BleSpamApp* app);

View* ble_spam_view_alloc(BleSpamApp* app);
void ble_spam_view_free(View* view);
