#pragma once

#include <furi.h>
#include <gui/gui.h>
#include <gui/view.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/text_input.h>
#include <storage/storage.h>

#include "blebeacon_radio.h"

#define BLEBEACON_NAME_SLOTS 4
/* 16 characters always fit the 31-byte advertising payload and two 56 px lines. */
#define BLEBEACON_NAME_MAX   16

typedef enum {
    BleBeaconViewMain,
    BleBeaconViewTextInput,
} BleBeaconViewId;

typedef enum {
    BleBeaconScreenIntro,
    BleBeaconScreenMenu,
    BleBeaconScreenNames,
    BleBeaconScreenScan,
} BleBeaconScreen;

typedef enum {
    BleBeaconRowBeacon,
    BleBeaconRowName,
    BleBeaconRowInterval,
    BleBeaconRowAutoOff,
    BleBeaconRowScan,
    BleBeaconRowCount,
} BleBeaconRow;

typedef enum {
    BleBeaconEventEditName = 1,
    BleBeaconEventSave,
} BleBeaconEvent;

typedef struct {
    bool intro_seen;
    uint8_t interval_idx;
    uint8_t auto_off_idx;
    uint8_t name_idx;
    char names[BLEBEACON_NAME_SLOTS][BLEBEACON_NAME_MAX + 1];
} BleBeaconSettings;

typedef struct {
    Gui* gui;
    Storage* storage;
    ViewDispatcher* view_dispatcher;
    View* view;
    TextInput* text_input;
    BleBeaconViewId current_view;

    BleBeaconSettings settings;
    BleBeaconRadioSnapshot snapshot;

    BleBeaconScreen screen;
    uint8_t menu_cursor;
    uint8_t names_cursor;
    uint8_t scan_cursor;

    bool active;
    bool radio_error;
    uint32_t started_tick;

    uint8_t edit_slot;
    char edit_buffer[BLEBEACON_NAME_MAX + 1];
} BleBeaconApp;

#define BLEBEACON_INTERVAL_COUNT 4
#define BLEBEACON_AUTO_OFF_COUNT 3

extern const uint16_t blebeacon_interval_ms[BLEBEACON_INTERVAL_COUNT];
extern const char* const blebeacon_interval_label[BLEBEACON_INTERVAL_COUNT];
extern const uint8_t blebeacon_auto_off_min[BLEBEACON_AUTO_OFF_COUNT];

/* Beacon control. Call with the view model locked. */
void blebeacon_app_start(BleBeaconApp* app);
void blebeacon_app_stop(BleBeaconApp* app);
void blebeacon_app_reapply(BleBeaconApp* app);
/* Seconds left before auto-off, 0 when stopped. */
uint32_t blebeacon_app_remaining_s(const BleBeaconApp* app);

View* blebeacon_view_alloc(BleBeaconApp* app);
void blebeacon_view_free(View* view);
