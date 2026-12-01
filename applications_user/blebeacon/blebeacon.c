#include "blebeacon.h"

#include <furi_hal_version.h>
#include <flipper_format/flipper_format.h>
#include <stdio.h>
#include <string.h>

#define TAG "BleBeacon"

#define BLEBEACON_CONFIG_PATH    APP_DATA_PATH("blebeacon.conf")
#define BLEBEACON_CONFIG_HEADER  "KineticOS BLE Beacon"
#define BLEBEACON_CONFIG_VERSION 1

#define BLEBEACON_TICK_MS 250

/* 100 ms is the fastest choice and is never the default. */
const uint16_t blebeacon_interval_ms[BLEBEACON_INTERVAL_COUNT] = {100, 250, 500, 1000};
const char* const blebeacon_interval_label[BLEBEACON_INTERVAL_COUNT] =
    {"100ms", "250ms", "500ms", "1s"};
const uint8_t blebeacon_auto_off_min[BLEBEACON_AUTO_OFF_COUNT] = {1, 5, 15};

#define BLEBEACON_DEFAULT_INTERVAL_IDX 1 /* 250 ms */
#define BLEBEACON_DEFAULT_AUTO_OFF_IDX 1 /* 5 min */

/* ---- names ---- */

static bool blebeacon_name_sanitize(char* dst, const char* src) {
    size_t n = 0;
    while(*src == ' ')
        src++;
    for(; *src && n < BLEBEACON_NAME_MAX; src++) {
        if(*src >= 0x20 && *src <= 0x7E) dst[n++] = *src;
    }
    while(n > 0 && dst[n - 1] == ' ')
        n--;
    dst[n] = '\0';
    return n > 0;
}

static void blebeacon_default_name(char* dst, size_t size, const char* prefix) {
    const uint8_t* mac = furi_hal_version_get_ble_mac();
    snprintf(dst, size, "%s-%02X%02X", prefix, mac[1], mac[0]);
}

static void blebeacon_settings_defaults(BleBeaconSettings* settings) {
    static const char* const prefixes[BLEBEACON_NAME_SLOTS] =
        {"KineticOS", "Flipper", "Beacon", "Demo"};
    memset(settings, 0, sizeof(*settings));
    settings->interval_idx = BLEBEACON_DEFAULT_INTERVAL_IDX;
    settings->auto_off_idx = BLEBEACON_DEFAULT_AUTO_OFF_IDX;
    for(size_t i = 0; i < BLEBEACON_NAME_SLOTS; i++) {
        blebeacon_default_name(settings->names[i], sizeof(settings->names[i]), prefixes[i]);
    }
}

/* ---- settings file ---- */

static void blebeacon_settings_load(BleBeaconApp* app) {
    BleBeaconSettings* settings = &app->settings;
    blebeacon_settings_defaults(settings);

    FlipperFormat* file = flipper_format_file_alloc(app->storage);
    FuriString* text = furi_string_alloc();
    do {
        if(!flipper_format_file_open_existing(file, BLEBEACON_CONFIG_PATH)) break;
        uint32_t version = 0;
        if(!flipper_format_read_header(file, text, &version)) break;
        if(furi_string_cmp_str(text, BLEBEACON_CONFIG_HEADER) != 0 ||
           version != BLEBEACON_CONFIG_VERSION)
            break;

        bool intro = false;
        uint32_t value = 0;
        if(flipper_format_read_bool(file, "Intro", &intro, 1)) settings->intro_seen = intro;
        if(flipper_format_read_uint32(file, "Interval", &value, 1) &&
           value < BLEBEACON_INTERVAL_COUNT)
            settings->interval_idx = (uint8_t)value;
        if(flipper_format_read_uint32(file, "AutoOff", &value, 1) &&
           value < BLEBEACON_AUTO_OFF_COUNT)
            settings->auto_off_idx = (uint8_t)value;
        if(flipper_format_read_uint32(file, "Name", &value, 1) && value < BLEBEACON_NAME_SLOTS)
            settings->name_idx = (uint8_t)value;

        /* Slot 0 is always the device default; slots 1..3 are editable. */
        for(size_t i = 1; i < BLEBEACON_NAME_SLOTS; i++) {
            char key[8];
            char clean[BLEBEACON_NAME_MAX + 1];
            snprintf(key, sizeof(key), "Name%u", (unsigned)i);
            if(flipper_format_read_string(file, key, text) &&
               blebeacon_name_sanitize(clean, furi_string_get_cstr(text))) {
                strlcpy(settings->names[i], clean, sizeof(settings->names[i]));
            }
        }
    } while(false);
    furi_string_free(text);
    flipper_format_free(file);
}

static void blebeacon_settings_save(BleBeaconApp* app) {
    /* Copy under the model lock, write without it. */
    BleBeaconSettings settings;
    with_view_model(
        app->view, void** model, { UNUSED(model); settings = app->settings; }, false);

    storage_simply_mkdir(app->storage, APP_DATA_PATH(""));
    FlipperFormat* file = flipper_format_file_alloc(app->storage);
    do {
        if(!flipper_format_file_open_always(file, BLEBEACON_CONFIG_PATH)) break;
        if(!flipper_format_write_header_cstr(
               file, BLEBEACON_CONFIG_HEADER, BLEBEACON_CONFIG_VERSION))
            break;
        uint32_t value = settings.interval_idx;
        if(!flipper_format_write_bool(file, "Intro", &settings.intro_seen, 1)) break;
        if(!flipper_format_write_uint32(file, "Interval", &value, 1)) break;
        value = settings.auto_off_idx;
        if(!flipper_format_write_uint32(file, "AutoOff", &value, 1)) break;
        value = settings.name_idx;
        if(!flipper_format_write_uint32(file, "Name", &value, 1)) break;
        for(size_t i = 1; i < BLEBEACON_NAME_SLOTS; i++) {
            char key[8];
            snprintf(key, sizeof(key), "Name%u", (unsigned)i);
            if(!flipper_format_write_string_cstr(file, key, settings.names[i])) break;
        }
    } while(false);
    flipper_format_free(file);
}

/* ---- beacon control (model locked by the caller) ---- */

static uint32_t blebeacon_duration_ticks(const BleBeaconApp* app) {
    return furi_ms_to_ticks((uint32_t)blebeacon_auto_off_min[app->settings.auto_off_idx] * 60000u);
}

void blebeacon_app_start(BleBeaconApp* app) {
    const BleBeaconSettings* settings = &app->settings;
    app->active = blebeacon_radio_start(
        settings->names[settings->name_idx], blebeacon_interval_ms[settings->interval_idx]);
    app->radio_error = !app->active;
    app->started_tick = furi_get_tick();
}

void blebeacon_app_stop(BleBeaconApp* app) {
    blebeacon_radio_stop();
    app->active = false;
}

void blebeacon_app_reapply(BleBeaconApp* app) {
    if(!app->active) return;
    /* Keep the running countdown; only the payload or timing changes. */
    uint32_t started = app->started_tick;
    blebeacon_app_start(app);
    app->started_tick = started;
}

uint32_t blebeacon_app_remaining_s(const BleBeaconApp* app) {
    if(!app->active) return 0;
    uint32_t duration = blebeacon_duration_ticks(app);
    uint32_t elapsed = furi_get_tick() - app->started_tick;
    if(elapsed >= duration) return 0;
    uint32_t freq = furi_kernel_get_tick_frequency();
    return (duration - elapsed + freq - 1) / freq;
}

/* ---- view dispatcher ---- */

static void blebeacon_text_input_done(void* context) {
    BleBeaconApp* app = context;
    with_view_model(
        app->view,
        void** model,
        {
            UNUSED(model);
            char clean[BLEBEACON_NAME_MAX + 1];
            if(app->edit_slot > 0 && app->edit_slot < BLEBEACON_NAME_SLOTS &&
               blebeacon_name_sanitize(clean, app->edit_buffer)) {
                strlcpy(
                    app->settings.names[app->edit_slot],
                    clean,
                    sizeof(app->settings.names[app->edit_slot]));
                if(app->edit_slot == app->settings.name_idx) blebeacon_app_reapply(app);
            }
        },
        true);
    blebeacon_settings_save(app);
    app->current_view = BleBeaconViewMain;
    view_dispatcher_switch_to_view(app->view_dispatcher, BleBeaconViewMain);
}

static bool blebeacon_custom_event(void* context, uint32_t event) {
    BleBeaconApp* app = context;
    if(event == BleBeaconEventSave) {
        blebeacon_settings_save(app);
        return true;
    }
    if(event == BleBeaconEventEditName) {
        with_view_model(
            app->view,
            void** model,
            {
                UNUSED(model);
                app->edit_slot = app->names_cursor;
                strlcpy(
                    app->edit_buffer,
                    app->settings.names[app->edit_slot],
                    sizeof(app->edit_buffer));
            },
            false);
        text_input_reset(app->text_input);
        text_input_set_header_text(app->text_input, "Beacon name");
        text_input_set_result_callback(
            app->text_input,
            blebeacon_text_input_done,
            app,
            app->edit_buffer,
            sizeof(app->edit_buffer),
            false);
        app->current_view = BleBeaconViewTextInput;
        view_dispatcher_switch_to_view(app->view_dispatcher, BleBeaconViewTextInput);
        return true;
    }
    return false;
}

static bool blebeacon_navigation_event(void* context) {
    BleBeaconApp* app = context;
    if(app->current_view == BleBeaconViewTextInput) {
        app->current_view = BleBeaconViewMain;
        view_dispatcher_switch_to_view(app->view_dispatcher, BleBeaconViewMain);
        return true;
    }
    /* Back on the intro or the menu leaves the app. */
    return false;
}

static void blebeacon_tick_event(void* context) {
    BleBeaconApp* app = context;
    bool redraw = false;
    with_view_model(
        app->view,
        void** model,
        {
            UNUSED(model);
            if(app->active) {
                redraw = true;
                if(blebeacon_app_remaining_s(app) == 0) blebeacon_app_stop(app);
            }
        },
        redraw);
}

int32_t blebeacon_app(void* p) {
    UNUSED(p);
    BleBeaconApp* app = malloc(sizeof(BleBeaconApp));
    memset(app, 0, sizeof(*app));

    app->gui = furi_record_open(RECORD_GUI);
    app->storage = furi_record_open(RECORD_STORAGE);

    blebeacon_settings_load(app);
    app->screen = app->settings.intro_seen ? BleBeaconScreenMenu : BleBeaconScreenIntro;

    /* Remember whatever another app left on the extra beacon, and take it over. */
    blebeacon_radio_snapshot(&app->snapshot);
    blebeacon_radio_stop();

    app->view_dispatcher = view_dispatcher_alloc();
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_custom_event_callback(app->view_dispatcher, blebeacon_custom_event);
    view_dispatcher_set_navigation_event_callback(
        app->view_dispatcher, blebeacon_navigation_event);
    view_dispatcher_set_tick_event_callback(
        app->view_dispatcher, blebeacon_tick_event, BLEBEACON_TICK_MS);

    app->view = blebeacon_view_alloc(app);
    view_dispatcher_add_view(app->view_dispatcher, BleBeaconViewMain, app->view);

    app->text_input = text_input_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, BleBeaconViewTextInput, text_input_get_view(app->text_input));

    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);
    app->current_view = BleBeaconViewMain;
    view_dispatcher_switch_to_view(app->view_dispatcher, BleBeaconViewMain);

    view_dispatcher_run(app->view_dispatcher);

    /* Leaving always ends this app's advertising. */
    blebeacon_radio_restore(&app->snapshot);

    view_dispatcher_remove_view(app->view_dispatcher, BleBeaconViewTextInput);
    view_dispatcher_remove_view(app->view_dispatcher, BleBeaconViewMain);
    text_input_free(app->text_input);
    blebeacon_view_free(app->view);
    view_dispatcher_free(app->view_dispatcher);

    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_GUI);
    free(app);
    return 0;
}
