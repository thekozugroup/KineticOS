// SPDX-License-Identifier: GPL-3.0-only
// KineticOS Signal Lock: portrait Sub-GHz scanner, decoder, saver and emulator.
// Clean-room implementation.
//
// Stages:
//   Scan      sweep the configured frequencies, chart RSSI, latch the peak.
//   Locked    hold one frequency and decode with every registered protocol.
//   Captured  inspect the decoded key, then emulate it, save it, or listen again.
#include "kinetic_rf.h"

#include <string.h>

#define TAG "KineticRf"

#define KRF_TICK_MS     40
#define KRF_QUEUE_LEN   8
#define KRF_RSSI_LOUD   (-40.0f)
#define KRF_TX_PULSE_MS 150U

typedef struct {
    InputEvent input;
} KrfEvent;

/* ---- helpers ---- */

static int32_t krf_level_from_rssi(float rssi, int32_t threshold) {
    const float floor = (float)threshold;
    if(rssi < floor) return -1;
    float span = KRF_RSSI_LOUD - floor;
    if(span < 1.0f) span = 1.0f;
    float norm = (rssi - floor) / span;
    if(norm > 1.0f) norm = 1.0f;
    return (int32_t)(norm * 1000.0f);
}

/* Call with app->mutex held. */
static void krf_set_notice(KineticRf* app, const char* text, bool sticky) {
    strncpy(app->notice, text, sizeof(app->notice) - 1);
    app->notice[sizeof(app->notice) - 1] = '\0';
    app->notice_at = furi_get_tick();
    app->notice_sticky = sticky;
}

/* Splits the decoder's report into display lines, dropping the first line,
 * which repeats the protocol name. Call with app->mutex held. */
static void krf_parse_capture(KineticRf* app) {
    for(size_t i = 0; i < KRF_DETAIL_LINES; i++) {
        app->detail[i][0] = '\0';
    }

    const char* text = furi_string_get_cstr(app->capture_text);
    size_t line = 0;
    size_t filled = 0;
    while(*text && filled < KRF_DETAIL_LINES) {
        const char* end = text;
        while(*end && *end != '\n')
            end++;

        const char* start = text;
        while(start < end && *start == ' ')
            start++;
        const char* stop = end;
        while(stop > start && (stop[-1] == ' ' || stop[-1] == '\r'))
            stop--;

        if(line > 0 && stop > start) {
            size_t len = (size_t)(stop - start);
            if(len >= KRF_DETAIL_LEN) len = KRF_DETAIL_LEN - 1;
            memcpy(app->detail[filled], start, len);
            app->detail[filled][len] = '\0';
            filled++;
        }
        line++;
        text = *end ? end + 1 : end;
    }

    const char* name = app->capture_protocol ? app->capture_protocol->name : "Signal";
    strncpy(app->protocol_name, name, sizeof(app->protocol_name) - 1);
    app->protocol_name[sizeof(app->protocol_name) - 1] = '\0';

    uint32_t bits = 0;
    flipper_format_rewind(app->capture_fff);
    if(!flipper_format_read_uint32(app->capture_fff, "Bit", &bits, 1)) bits = 0;
    app->capture_bits = bits;
}

/* ---- stage changes (main thread, mutex not held) ---- */

static void krf_enter_scan(KineticRf* app) {
    if(app->tx_running) notification_message(app->notifications, &sequence_blink_stop);
    kinetic_rf_tx_stop(app);
    kinetic_rf_rx_stop(app);

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->mode = KrfModeScan;
    app->captured = false;
    app->notice[0] = '\0';
    furi_mutex_release(app->mutex);

    kinetic_rf_scan_start(app);
}

static void krf_enter_locked(KineticRf* app, uint32_t frequency) {
    kinetic_rf_scan_stop(app);
    kinetic_rf_tx_stop(app);
    kinetic_rf_rx_stop(app);

    if(!kinetic_rf_frequency_valid(app, frequency)) frequency = KRF_DEFAULT_FREQ;

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->lock_freq = frequency;
    app->mode = KrfModeLocked;
    app->captured = false;
    app->capture_protocol = NULL;
    app->rx_rssi = KRF_RSSI_FLOOR;
    app->notice[0] = '\0';
    furi_mutex_release(app->mutex);

    kinetic_rf_rx_start(app);
    kinetic_rf_sonic_chime(&app->sonic);
}

/* Restarts reception after a preset or frequency change, keeping the lock. */
static void krf_retune(KineticRf* app) {
    kinetic_rf_rx_stop(app);
    kinetic_rf_rx_start(app);
}

/* Stops reception and unpacks a fresh capture. Does nothing once done. */
static void krf_finish_capture(KineticRf* app) {
    if(!app->rx_running) return;
    /* Stop the radio first: the decode callback must not run while we parse. */
    kinetic_rf_rx_stop(app);
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    krf_parse_capture(app);
    furi_mutex_release(app->mutex);
    kinetic_rf_sonic_chime(&app->sonic);
    notification_message(app->notifications, &sequence_blink_green_100);
}

static void krf_enter_captured(KineticRf* app) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->mode = KrfModeCaptured;
    app->action = KrfActionEmulate;
    app->notice[0] = '\0';
    furi_mutex_release(app->mutex);
}

static void krf_toggle_sonic(KineticRf* app) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->sonic_on = !app->sonic_on;
    app->sonic.enabled = app->sonic_on;
    furi_mutex_release(app->mutex);
}

/* ---- actions ---- */

static void krf_run_action(KineticRf* app) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    const KrfAction action = app->action;
    const uint32_t frequency = app->lock_freq;
    furi_mutex_release(app->mutex);

    if(app->tx_running) return;

    switch(action) {
    case KrfActionEmulate: {
        const char* error = kinetic_rf_tx_start(app);
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        krf_set_notice(app, error ? error : "Sending...", error == NULL);
        furi_mutex_release(app->mutex);
        if(error) {
            notification_message(app->notifications, &sequence_blink_red_100);
        } else {
            notification_message(app->notifications, &sequence_blink_start_magenta);
        }
        break;
    }
    case KrfActionSave: {
        const bool saved = kinetic_rf_save(app);
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        krf_set_notice(app, saved ? "Saved!" : "Save failed", false);
        furi_mutex_release(app->mutex);
        if(saved) {
            notification_message(app->notifications, &sequence_blink_green_100);
            kinetic_rf_sonic_chime(&app->sonic);
        } else {
            notification_message(app->notifications, &sequence_blink_red_100);
        }
        break;
    }
    case KrfActionScanAgain:
    default:
        krf_enter_locked(app, frequency);
        break;
    }
}

/* ---- input ---- */

static bool krf_handle_scan(KineticRf* app, const InputEvent* event) {
    const bool press = event->type == InputTypeShort;
    const bool step = press || event->type == InputTypeRepeat;

    if(event->key == InputKeyBack && press) return false;

    if(event->key == InputKeyOk && press) {
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        const uint32_t frequency = app->has_peak ? app->peak_freq : KRF_DEFAULT_FREQ;
        furi_mutex_release(app->mutex);
        krf_enter_locked(app, frequency);
        return true;
    }

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    if(event->key == InputKeyUp && step) {
        if(app->threshold_dbm < KRF_THRESHOLD_MAX) app->threshold_dbm += KRF_THRESHOLD_STEP;
    } else if(event->key == InputKeyDown && step) {
        if(app->threshold_dbm > KRF_THRESHOLD_MIN) app->threshold_dbm -= KRF_THRESHOLD_STEP;
    } else if(event->key == InputKeyLeft && press) {
        app->sonic_on = !app->sonic_on;
        app->sonic.enabled = app->sonic_on;
    } else if(event->key == InputKeyRight && press) {
        app->band = (KrfBand)((app->band + 1) % KrfBandCount);
        /* The old peak may be outside the new band. */
        app->has_peak = false;
        app->last_hit = 0;
    }
    furi_mutex_release(app->mutex);
    return true;
}

static bool krf_handle_locked(KineticRf* app, const InputEvent* event) {
    const bool press = event->type == InputTypeShort;
    const bool step = press || event->type == InputTypeRepeat;

    if(event->key == InputKeyBack && press) {
        krf_enter_scan(app);
        return true;
    }

    if(event->key == InputKeyOk && press) {
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        const bool captured = app->captured;
        furi_mutex_release(app->mutex);
        if(captured) {
            krf_finish_capture(app);
            krf_enter_captured(app);
        } else {
            krf_toggle_sonic(app);
        }
        return true;
    }

    if((event->key == InputKeyLeft || event->key == InputKeyRight) && press) {
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        const bool captured = app->captured;
        if(!captured) {
            const int32_t delta = event->key == InputKeyRight ? 1 : KrfPresetCount - 1;
            app->preset = (KrfPreset)((app->preset + delta) % KrfPresetCount);
        }
        furi_mutex_release(app->mutex);
        if(!captured) krf_retune(app);
        return true;
    }

    if((event->key == InputKeyUp || event->key == InputKeyDown) && step) {
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        const bool captured = app->captured;
        const uint32_t next = event->key == InputKeyUp ? app->lock_freq + KRF_FINE_STEP :
                                                         app->lock_freq - KRF_FINE_STEP;
        furi_mutex_release(app->mutex);
        if(!captured && kinetic_rf_frequency_valid(app, next)) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            app->lock_freq = next;
            furi_mutex_release(app->mutex);
            krf_retune(app);
        }
        return true;
    }
    return true;
}

static bool krf_handle_captured(KineticRf* app, const InputEvent* event) {
    const bool press = event->type == InputTypeShort;
    const bool step = press || event->type == InputTypeRepeat;

    if(event->key == InputKeyBack && press) {
        krf_enter_scan(app);
        return true;
    }
    if(app->tx_running) return true;

    if(event->key == InputKeyOk && press) {
        krf_run_action(app);
        return true;
    }

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    if(event->key == InputKeyUp && step) {
        app->action = (KrfAction)((app->action + KrfActionCount - 1) % KrfActionCount);
    } else if(event->key == InputKeyDown && step) {
        app->action = (KrfAction)((app->action + 1) % KrfActionCount);
    }
    furi_mutex_release(app->mutex);
    return true;
}

/* Returns false when the app should exit. */
static bool krf_handle_input(KineticRf* app, const InputEvent* event) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    const KrfMode mode = app->mode;
    furi_mutex_release(app->mutex);

    switch(mode) {
    case KrfModeLocked:
        return krf_handle_locked(app, event);
    case KrfModeCaptured:
        return krf_handle_captured(app, event);
    case KrfModeScan:
    default:
        return krf_handle_scan(app, event);
    }
}

/* ---- tick ---- */

static void krf_tick(KineticRf* app) {
    const uint32_t now = furi_get_tick();
    int32_t level = -1;

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    const KrfMode mode = app->mode;
    app->frame++;
    if(app->notice[0] && !app->notice_sticky && (now - app->notice_at) > KRF_NOTICE_MS) {
        app->notice[0] = '\0';
    }
    furi_mutex_release(app->mutex);

    if(mode == KrfModeScan) {
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        const bool active = app->has_peak && (now - app->last_hit) <= KRF_SIGNAL_HOLD_MS;
        if(active) level = krf_level_from_rssi(app->sweep_rssi, app->threshold_dbm);
        /* Keep a faint warble through the hold even if this sweep dipped. */
        if(active && level < 0) level = 0;
        furi_mutex_release(app->mutex);
    } else if(mode == KrfModeLocked) {
        const float rssi = kinetic_rf_rx_rssi(app);

        furi_mutex_acquire(app->mutex, FuriWaitForever);
        if(app->rx_running) app->rx_rssi = rssi;
        const bool captured = app->captured;
        const uint32_t captured_at = app->captured_at;
        if(!captured) level = krf_level_from_rssi(rssi, app->threshold_dbm);
        furi_mutex_release(app->mutex);

        if(captured && app->rx_running) {
            krf_finish_capture(app);
        } else if(captured && (now - captured_at) >= KRF_CAPTURE_SHOW_MS) {
            krf_enter_captured(app);
        }
    } else if(mode == KrfModeCaptured) {
        if(app->tx_running) {
            /* Sonic pulse while sending. */
            level = ((now / KRF_TX_PULSE_MS) % 2U) ? 1000 : -1;
            if(kinetic_rf_tx_done(app)) {
                kinetic_rf_tx_stop(app);
                notification_message(app->notifications, &sequence_blink_stop);
                furi_mutex_acquire(app->mutex, FuriWaitForever);
                krf_set_notice(app, "Sent", false);
                furi_mutex_release(app->mutex);
                level = -1;
            }
        }
    }

    app->sonic.level = level;
}

/* ---- callbacks ---- */

static void krf_draw_callback(Canvas* canvas, void* context) {
    KineticRf* app = context;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    kinetic_rf_draw(canvas, app);
    furi_mutex_release(app->mutex);
}

static void krf_input_callback(InputEvent* input, void* context) {
    KineticRf* app = context;
    KrfEvent event = {.input = *input};
    furi_message_queue_put(app->queue, &event, 0);
}

/* ---- entry ---- */

int32_t kinetic_rf_app(void* p) {
    UNUSED(p);
    KineticRf* app = malloc(sizeof(KineticRf));
    memset(app, 0, sizeof(KineticRf));

    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->queue = furi_message_queue_alloc(KRF_QUEUE_LEN, sizeof(KrfEvent));
    app->notifications = furi_record_open(RECORD_NOTIFICATION);

    app->mode = KrfModeScan;
    app->threshold_dbm = KRF_THRESHOLD_DEF;
    app->band = KrfBandAll;
    app->sonic_on = true;
    app->lock_freq = KRF_DEFAULT_FREQ;
    app->preset = KrfPresetAm650;
    app->peak_rssi = KRF_RSSI_FLOOR;
    app->sweep_rssi = KRF_RSSI_FLOOR;
    app->rx_rssi = KRF_RSSI_FLOOR;
    for(size_t i = 0; i < KRF_SPARK_BARS; i++) {
        app->spark[i] = KRF_RSSI_FLOOR;
    }

    if(!kinetic_rf_radio_alloc(app)) {
        FURI_LOG_E(TAG, "Internal radio not found");
    }

    app->sonic.enabled = app->sonic_on;
    kinetic_rf_sonic_start(&app->sonic);

    app->view_port = view_port_alloc();
    view_port_set_orientation(app->view_port, ViewPortOrientationVertical);
    view_port_draw_callback_set(app->view_port, krf_draw_callback, app);
    view_port_input_callback_set(app->view_port, krf_input_callback, app);
    app->gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);
    notification_message(app->notifications, &sequence_display_backlight_enforce_on);

    kinetic_rf_scan_start(app);

    bool running = true;
    KrfEvent event;
    while(running) {
        if(furi_message_queue_get(app->queue, &event, KRF_TICK_MS) == FuriStatusOk) {
            running = krf_handle_input(app, &event.input);
        }
        if(running) krf_tick(app);
        view_port_update(app->view_port);
    }

    /* Silence first so the speaker is released before the radio winds down. */
    app->sonic.level = -1;
    kinetic_rf_sonic_stop(&app->sonic);
    kinetic_rf_radio_free(app);
    notification_message(app->notifications, &sequence_blink_stop);
    notification_message(app->notifications, &sequence_display_backlight_enforce_auto);

    view_port_enabled_set(app->view_port, false);
    gui_remove_view_port(app->gui, app->view_port);
    view_port_free(app->view_port);
    furi_record_close(RECORD_GUI);
    furi_record_close(RECORD_NOTIFICATION);
    furi_message_queue_free(app->queue);
    furi_mutex_free(app->mutex);
    free(app);
    return 0;
}
