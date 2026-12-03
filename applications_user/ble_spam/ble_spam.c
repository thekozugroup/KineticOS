#include "ble_spam.h"

#include <furi_hal_version.h>
#include <flipper_format/flipper_format.h>
#include <stdio.h>
#include <string.h>

#define TAG "BleSpam"

#define BLE_SPAM_CONFIG_PATH    APP_DATA_PATH("ble_spam.conf")
#define BLE_SPAM_CONFIG_HEADER  "KineticOS BLE Spam"
#define BLE_SPAM_CONFIG_VERSION 1

#define BLE_SPAM_TICK_MS 250

/* Three minutes, never longer. The operator is expected to keep it brief. */
#define BLE_SPAM_AUTO_OFF_MS (3u * 60000u)

/* 100 ms is the fastest choice and is never the default. */
const uint16_t ble_spam_interval_ms[BLE_SPAM_INTERVAL_COUNT] = {100, 250, 500, 1000};
const char* const ble_spam_interval_label[BLE_SPAM_INTERVAL_COUNT] =
    {"100ms", "250ms", "500ms", "1s"};

/* Harmless prank names in the spirit of name-spinner apps: silly strings and
 * made-up Kinetic-branded gadgets. None of these copies a real vendor's
 * advertising format; they are only strings for the name spinner. Keep each
 * name at most BLE_SPAM_NAME_MAX characters. */
const char* const ble_spam_names[BLE_SPAM_NAME_COUNT] = {
    "Kinetic Pod",
    "Kinetic Air",
    "YAP YAP YAP",
    "Hello There",
    "Unknown Device",
    "Scan Me",
    "Connect Me",
    "Virus Detected",
    "Battery 1%",
    "Reconnect Me",
    "Where Am I?",
    "Not A Drone",
};

const char* const ble_spam_mode_label[BLE_SPAM_MODE_COUNT] =
    {"Spin Names", "Test Payloads", "Spin + Payloads"};

#define BLE_SPAM_PAYLOAD_NAME "Kinetic Test"

static uint32_t ble_spam_duration_ticks(void) {
    return furi_ms_to_ticks(BLE_SPAM_AUTO_OFF_MS);
}

static void ble_spam_settings_defaults(BleSpamSettings* settings) {
    memset(settings, 0, sizeof(*settings));
    settings->interval_idx = 1; /* 250 ms */
}

/* ---- settings file ---- */

static void ble_spam_settings_load(BleSpamApp* app) {
    BleSpamSettings* settings = &app->settings;
    ble_spam_settings_defaults(settings);

    FlipperFormat* file = flipper_format_file_alloc(app->storage);
    FuriString* text = furi_string_alloc();
    do {
        if(!flipper_format_file_open_existing(file, BLE_SPAM_CONFIG_PATH)) break;
        uint32_t version = 0;
        if(!flipper_format_read_header(file, text, &version)) break;
        if(furi_string_cmp_str(text, BLE_SPAM_CONFIG_HEADER) != 0 ||
           version != BLE_SPAM_CONFIG_VERSION)
            break;

        bool intro = false;
        uint32_t value = 0;
        if(flipper_format_read_bool(file, "Intro", &intro, 1)) settings->intro_seen = intro;
        if(flipper_format_read_uint32(file, "Interval", &value, 1) &&
           value < BLE_SPAM_INTERVAL_COUNT)
            settings->interval_idx = (uint8_t)value;
    } while(false);
    furi_string_free(text);
    flipper_format_free(file);
}

static void ble_spam_settings_save(BleSpamApp* app) {
    /* Copy under the model lock, write without it. */
    BleSpamSettings settings;
    with_view_model(
        app->view, void** model, { UNUSED(model); settings = app->settings; }, false);

    storage_simply_mkdir(app->storage, APP_DATA_PATH(""));
    FlipperFormat* file = flipper_format_file_alloc(app->storage);
    do {
        if(!flipper_format_file_open_always(file, BLE_SPAM_CONFIG_PATH)) break;
        if(!flipper_format_write_header_cstr(
               file, BLE_SPAM_CONFIG_HEADER, BLE_SPAM_CONFIG_VERSION))
            break;
        if(!flipper_format_write_bool(file, "Intro", &settings.intro_seen, 1)) break;
        uint32_t value = settings.interval_idx;
        if(!flipper_format_write_uint32(file, "Interval", &value, 1)) break;
    } while(false);
    flipper_format_free(file);
}

/* ---- spinning control (model locked by the caller) ---- */

static const char* ble_spam_current_name(const BleSpamApp* app, BleSpamMode mode) {
    if(mode == BleSpamModePayloads) return BLE_SPAM_PAYLOAD_NAME;
    return ble_spam_names[app->name_idx % BLE_SPAM_NAME_COUNT];
}

void ble_spam_app_start(BleSpamApp* app, BleSpamMode mode) {
    const bool with_payload = (mode != BleSpamModeNames);
    app->active = ble_spam_radio_start(
        ble_spam_current_name(app, mode),
        with_payload,
        app->counter,
        ble_spam_interval_ms[app->settings.interval_idx]);
    app->radio_error = !app->active;
    if(app->active) {
        app->active_mode = mode;
        app->started_tick = furi_get_tick();
        app->changed_tick = app->started_tick;
    }
}

void ble_spam_app_stop(BleSpamApp* app) {
    ble_spam_radio_stop();
    app->active = false;
}

uint32_t ble_spam_app_remaining_s(const BleSpamApp* app) {
    if(!app->active) return 0;
    uint32_t duration = ble_spam_duration_ticks();
    uint32_t elapsed = furi_get_tick() - app->started_tick;
    if(elapsed >= duration) return 0;
    uint32_t freq = furi_kernel_get_tick_frequency();
    return (duration - elapsed + freq - 1) / freq;
}

/* Advances to the next name / counter value. Returns false when the radio
 * cannot be kept running any more. */
static bool ble_spam_app_spin(BleSpamApp* app) {
    const bool with_payload = (app->active_mode != BleSpamModeNames);
    if(app->active_mode != BleSpamModePayloads) {
        app->name_idx = (uint8_t)((app->name_idx + 1) % BLE_SPAM_NAME_COUNT);
    }
    app->counter++;

    const char* name = ble_spam_current_name(app, app->active_mode);
    if(ble_spam_radio_update(name, with_payload, app->counter)) return true;

    /* The beacon must have been taken over or dropped: try a full restart. */
    app->active = ble_spam_radio_start(
        name, with_payload, app->counter, ble_spam_interval_ms[app->settings.interval_idx]);
    app->radio_error = !app->active;
    return app->active;
}

/* ---- view dispatcher ---- */

static bool ble_spam_custom_event(void* context, uint32_t event) {
    BleSpamApp* app = context;
    if(event == BleSpamEventSave) {
        ble_spam_settings_save(app);
        return true;
    }
    return false;
}

static bool ble_spam_navigation_event(void* context) {
    UNUSED(context);
    /* Back on the intro or the menu leaves the app. While spinning, the view
     * swallows Back first so one press only stops the beacon. */
    return false;
}

static void ble_spam_tick_event(void* context) {
    BleSpamApp* app = context;
    bool redraw = false;
    with_view_model(
        app->view,
        void** model,
        {
            UNUSED(model);
            if(app->active) {
                redraw = true;
                if(ble_spam_app_remaining_s(app) == 0) {
                    ble_spam_app_stop(app);
                } else {
                    uint32_t interval_ticks =
                        furi_ms_to_ticks(ble_spam_interval_ms[app->settings.interval_idx]);
                    if(furi_get_tick() - app->changed_tick >= interval_ticks) {
                        app->changed_tick = furi_get_tick();
                        ble_spam_app_spin(app);
                    }
                }
            }
        },
        redraw);
}

int32_t ble_spam_app(void* p) {
    UNUSED(p);
    BleSpamApp* app = malloc(sizeof(BleSpamApp));
    memset(app, 0, sizeof(*app));

    app->gui = furi_record_open(RECORD_GUI);
    app->storage = furi_record_open(RECORD_STORAGE);

    ble_spam_settings_load(app);
    app->screen = app->settings.intro_seen ? BleSpamScreenMenu : BleSpamScreenIntro;

    /* Remember whatever another app left on the extra beacon, and take it over. */
    ble_spam_radio_snapshot(&app->snapshot);
    ble_spam_radio_stop();

    app->view_dispatcher = view_dispatcher_alloc();
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_custom_event_callback(app->view_dispatcher, ble_spam_custom_event);
    view_dispatcher_set_navigation_event_callback(
        app->view_dispatcher, ble_spam_navigation_event);
    view_dispatcher_set_tick_event_callback(
        app->view_dispatcher, ble_spam_tick_event, BLE_SPAM_TICK_MS);

    app->view = ble_spam_view_alloc(app);
    view_dispatcher_add_view(app->view_dispatcher, BleSpamViewMain, app->view);

    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);
    app->current_view = BleSpamViewMain;
    view_dispatcher_switch_to_view(app->view_dispatcher, BleSpamViewMain);

    view_dispatcher_run(app->view_dispatcher);

    /* Leaving always ends this app's advertising and gives the radio back. */
    ble_spam_radio_restore(&app->snapshot);

    view_dispatcher_remove_view(app->view_dispatcher, BleSpamViewMain);
    ble_spam_view_free(app->view);
    view_dispatcher_free(app->view_dispatcher);

    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_GUI);
    free(app);
    return 0;
}
