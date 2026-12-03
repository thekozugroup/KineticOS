// SPDX-License-Identifier: GPL-3.0-only
// KineticOS Signal Lock: portrait signal hunter. Clean-room implementation.
//
// Scan picks the signal format with Left and Right:
//   Sub-GHz   sweep the configured frequencies against a learned noise floor
//             per frequency, latch the peak, then OK locks on to it.
//   Infrared  listen on the IR receiver; any remote pointed at it is captured.
//   NFC/RFID  probe for 13.56 MHz and 125 kHz reader fields, one at a time.
// Locked (Sub-GHz) holds one frequency, decodes with every registered protocol
// and falls back to a RAW capture for anything it cannot decode.
// Captured inspects the signal, then sends it, saves it, or scans again.
#include "kinetic_rf.h"

#include <string.h>

#define TAG "KineticRf"

#define KRF_QUEUE_LEN    8
#define KRF_RISE_LOUD    30.0f
#define KRF_TX_PULSE_MS  150U
#define KRF_BURST_ON_MS  350U
#define KRF_BURST_TX_MS  250U
#define KRF_LOCK_FALL    0.2f
#define KRF_LOCK_RISE    0.02f
#define KRF_LOCK_HOT     0.004f
#define KRF_LOCK_SETTLE  0.3f
#define KRF_SETTLE_TICKS 6U
#define KRF_BURST_MAX_MS 4000U

typedef struct {
    InputEvent input;
} KrfEvent;

/* ---- helpers ---- */

/* Warble strength from how far a reading rises above the squelch line. */
static int32_t krf_level_from_rise(float rise, float margin) {
    if(rise < margin) return -1;
    float span = KRF_RISE_LOUD - margin;
    if(span < 1.0f) span = 1.0f;
    float norm = (rise - margin) / span;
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

static void krf_notice(KineticRf* app, const char* text) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    krf_set_notice(app, text, false);
    furi_mutex_release(app->mutex);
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
    app->capture_raw = false;

    uint32_t bits = 0;
    flipper_format_rewind(app->capture_fff);
    if(!flipper_format_read_uint32(app->capture_fff, "Bit", &bits, 1)) bits = 0;
    app->capture_bits = bits;
}

/* Writes "<label> <hex>" with just enough hex digits for a field of `bits`
 * bits (two to eight). A long field takes a one-letter label so the line
 * stays inside the 56 px column. */
static void krf_format_field(
    char* out,
    const char* label,
    const char* short_label,
    uint32_t value,
    uint8_t bits) {
    static const char hex[] = "0123456789ABCDEF";
    size_t digits = ((size_t)bits + 3U) / 4U;
    if(digits < 2) digits = 2;
    if(digits > 8) digits = 8;
    const char* name = digits > 4 ? short_label : label;
    size_t pos = 0;
    while(*name && pos < KRF_DETAIL_LEN - 10U)
        out[pos++] = *name++;
    out[pos++] = ' ';
    for(size_t i = 0; i < digits; i++) {
        out[pos++] = hex[(value >> (4U * (digits - 1U - i))) & 0xFU];
    }
    out[pos] = '\0';
}

/* Fills the capture fields from the IR worker's signal. Call with app->mutex held. */
static void krf_parse_ir(KineticRf* app) {
    app->capture_format = KrfFormatInfrared;
    app->capture_bits = 0;
    if(app->ir_is_raw) {
        strncpy(app->protocol_name, "RAW IR", sizeof(app->protocol_name) - 1);
        snprintf(app->detail[0], KRF_DETAIL_LEN, "%lu timings", (unsigned long)app->ir_count);
        snprintf(
            app->detail[1],
            KRF_DETAIL_LEN,
            "%lu kHz",
            (unsigned long)(INFRARED_COMMON_CARRIER_FREQUENCY / 1000UL));
    } else {
        const InfraredMessage* message = &app->ir_message;
        strncpy(
            app->protocol_name,
            infrared_get_protocol_name(message->protocol),
            sizeof(app->protocol_name) - 1);
        krf_format_field(
            app->detail[0],
            "Addr",
            "A",
            message->address,
            infrared_get_protocol_address_length(message->protocol));
        krf_format_field(
            app->detail[1],
            "Cmd",
            "C",
            message->command,
            infrared_get_protocol_command_length(message->protocol));
    }
    app->protocol_name[sizeof(app->protocol_name) - 1] = '\0';
}

/* ---- engines (main thread, mutex not held) ---- */

static void krf_engines_stop(KineticRf* app) {
    if(app->tx_running) notification_message(app->notifications, &sequence_blink_stop);
    kinetic_rf_tx_stop(app);
    kinetic_rf_rx_stop(app);
    kinetic_rf_scan_stop(app);
    kinetic_rf_ir_stop(app);
    kinetic_rf_field_stop(app);
}

static void krf_engine_start(KineticRf* app, KrfFormat format) {
    switch(format) {
    case KrfFormatInfrared:
        kinetic_rf_ir_start(app);
        break;
    case KrfFormatNfc:
        kinetic_rf_field_start(app);
        break;
    case KrfFormatSubGhz:
    default:
        kinetic_rf_scan_start(app);
        break;
    }
}

/* ---- stage changes (main thread, mutex not held) ---- */

static void krf_enter_scan(KineticRf* app) {
    krf_engines_stop(app);

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->mode = KrfModeScan;
    app->captured = false;
    app->ir_pending = false;
    app->notice[0] = '\0';
    const KrfFormat format = app->format;
    furi_mutex_release(app->mutex);

    krf_engine_start(app, format);
}

static void krf_switch_format(KineticRf* app, bool forward) {
    krf_engines_stop(app);

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    const int32_t step = forward ? 1 : KrfFormatCount - 1;
    app->format = (KrfFormat)((app->format + step) % KrfFormatCount);
    app->ir_pending = false;
    app->notice[0] = '\0';
    const KrfFormat format = app->format;
    furi_mutex_release(app->mutex);

    krf_engine_start(app, format);
}

static void krf_enter_locked(KineticRf* app, uint32_t frequency) {
    krf_engines_stop(app);
    /* A new lock drops the previous RAW capture instead of holding it. */
    kinetic_rf_raw_release(app);

    if(!kinetic_rf_frequency_valid(app, frequency)) frequency = KRF_DEFAULT_FREQ;
    /* The scan thread is stopped, so its floors are safe to read. */
    const float floor = kinetic_rf_floor_for(app, frequency);

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->lock_freq = frequency;
    app->lock_floor = floor;
    app->mode = KrfModeLocked;
    app->captured = false;
    app->burst = false;
    /* The scan learned its floor with AM650; any other preset re-learns. */
    app->settle =
        (app->preset == KrfPresetAm650 && floor != KRF_LOCK_FLOOR_DEF) ? 0 : KRF_SETTLE_TICKS;
    app->capture_protocol = NULL;
    app->capture_raw = false;
    app->capture_format = KrfFormatSubGhz;
    app->rx_rssi = KRF_RSSI_FLOOR;
    app->notice[0] = '\0';
    furi_mutex_release(app->mutex);

    kinetic_rf_rx_start(app);
    kinetic_rf_sonic_chime(&app->sonic);
}

/* Restarts reception after a preset or frequency change, keeping the lock. */
static void krf_retune(KineticRf* app) {
    kinetic_rf_rx_stop(app);
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->burst = false;
    app->settle = KRF_SETTLE_TICKS;
    furi_mutex_release(app->mutex);
    kinetic_rf_rx_start(app);
}

static void krf_capture_feedback(KineticRf* app) {
    kinetic_rf_sonic_chime(&app->sonic);
    notification_message(app->notifications, &sequence_blink_green_100);
}

/* Stops reception and unpacks a fresh decode. Does nothing once done. */
static void krf_finish_capture(KineticRf* app) {
    if(!app->rx_running) return;
    /* Stop the radio first: the decode callback must not run while we parse. */
    kinetic_rf_rx_stop(app);
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    if(!app->capture_raw) krf_parse_capture(app);
    furi_mutex_release(app->mutex);
    krf_capture_feedback(app);
}

static void krf_enter_captured(KineticRf* app) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    const KrfFormat format = app->capture_format;
    const uint32_t frequency = app->lock_freq;
    furi_mutex_release(app->mutex);

    const bool tx_allowed = format == KrfFormatInfrared || kinetic_rf_tx_allowed(app, frequency);

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->mode = KrfModeCaptured;
    app->action = KrfActionEmulate;
    app->tx_allowed = tx_allowed;
    app->notice[0] = '\0';
    furi_mutex_release(app->mutex);
}

static void krf_toggle_sonic(KineticRf* app) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->sonic_on = !app->sonic_on;
    app->sonic.enabled = app->sonic_on;
    const bool on = app->sonic_on;
    krf_set_notice(app, on ? "Sound on" : "Sound off", false);
    furi_mutex_release(app->mutex);
    /* Play the signature warble at once so the switch is heard, not just seen. */
    if(on) kinetic_rf_sonic_burst(&app->sonic, KRF_BURST_ON_MS);
}

/* ---- actions ---- */

static void krf_send(KineticRf* app, KrfFormat format) {
    if(format == KrfFormatInfrared) {
        kinetic_rf_sonic_burst(&app->sonic, KRF_BURST_TX_MS);
        notification_message(app->notifications, &sequence_blink_start_magenta);
        const char* error = kinetic_rf_ir_send(app);
        notification_message(app->notifications, &sequence_blink_stop);
        krf_notice(app, error ? error : "Sent");
        if(error) notification_message(app->notifications, &sequence_blink_red_100);
        return;
    }

    const char* error = kinetic_rf_tx_start(app);
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    krf_set_notice(app, error ? error : "Sending...", error == NULL);
    furi_mutex_release(app->mutex);
    if(error) {
        notification_message(app->notifications, &sequence_blink_red_100);
    } else {
        notification_message(app->notifications, &sequence_blink_start_magenta);
    }
}

static void krf_run_action(KineticRf* app) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    const KrfAction action = app->action;
    const KrfFormat format = app->capture_format;
    const uint32_t frequency = app->lock_freq;
    furi_mutex_release(app->mutex);

    if(app->tx_running) return;

    switch(action) {
    case KrfActionEmulate:
        krf_send(app, format);
        break;
    case KrfActionSave: {
        const bool saved = format == KrfFormatInfrared ? kinetic_rf_ir_save(app) :
                                                         kinetic_rf_save(app);
        krf_notice(app, saved ? "Saved!" : "Save failed");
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
        if(format == KrfFormatInfrared) {
            krf_enter_scan(app);
        } else {
            krf_enter_locked(app, frequency);
        }
        break;
    }
}

/* ---- input ---- */

static bool krf_handle_scan(KineticRf* app, const InputEvent* event) {
    const bool press = event->type == InputTypeShort;
    const bool hold = event->type == InputTypeLong || event->type == InputTypeRepeat;

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    const KrfFormat format = app->format;
    furi_mutex_release(app->mutex);

    if(event->key == InputKeyBack && press) return false;

    if(event->key == InputKeyOk && event->type == InputTypeLong) {
        krf_toggle_sonic(app);
        return true;
    }

    if((event->key == InputKeyLeft || event->key == InputKeyRight) && press) {
        krf_switch_format(app, event->key == InputKeyRight);
        return true;
    }

    if(event->key == InputKeyOk && press) {
        if(format == KrfFormatSubGhz) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            const uint32_t frequency = app->has_peak ? app->peak_freq :
                                                       kinetic_rf_band_default(app->band);
            furi_mutex_release(app->mutex);
            krf_enter_locked(app, frequency);
        } else if(format == KrfFormatInfrared) {
            /* Restart the receiver, dropping anything half-heard. */
            kinetic_rf_ir_stop(app);
            kinetic_rf_ir_start(app);
            krf_notice(app, "Listening");
        } else {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            app->field_hits = 0;
            app->field_seen = 0;
            krf_set_notice(app, "Hits reset", false);
            furi_mutex_release(app->mutex);
        }
        return true;
    }

    if(format != KrfFormatSubGhz) return true;

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    if((event->key == InputKeyUp || event->key == InputKeyDown) && press) {
        const int32_t step = event->key == InputKeyUp ? 1 : KrfBandCount - 1;
        app->band = (KrfBand)((app->band + step) % KrfBandCount);
        /* The old peak may be outside the new band. */
        app->has_peak = false;
        app->last_hit = 0;
        app->hit_streak = 0;
    } else if(event->key == InputKeyUp && hold) {
        if(app->margin_db < KRF_MARGIN_MAX) app->margin_db += KRF_MARGIN_STEP;
    } else if(event->key == InputKeyDown && hold) {
        if(app->margin_db > KRF_MARGIN_MIN) app->margin_db -= KRF_MARGIN_STEP;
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

    if(event->key == InputKeyOk && event->type == InputTypeLong) {
        krf_toggle_sonic(app);
        return true;
    }

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    const bool captured = app->captured;
    furi_mutex_release(app->mutex);

    if(event->key == InputKeyOk && press) {
        if(captured) {
            krf_finish_capture(app);
            krf_enter_captured(app);
        } else {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            app->capture_mode = app->capture_mode == KrfCaptureAuto ? KrfCaptureRaw :
                                                                      KrfCaptureAuto;
            app->burst = false;
            krf_set_notice(
                app, app->capture_mode == KrfCaptureAuto ? "Auto mode" : "RAW mode", false);
            furi_mutex_release(app->mutex);
        }
        return true;
    }
    if(captured) return true;

    if((event->key == InputKeyLeft || event->key == InputKeyRight) && press) {
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        const int32_t delta = event->key == InputKeyRight ? 1 : KrfPresetCount - 1;
        app->preset = (KrfPreset)((app->preset + delta) % KrfPresetCount);
        furi_mutex_release(app->mutex);
        krf_retune(app);
        return true;
    }

    if((event->key == InputKeyUp || event->key == InputKeyDown) && step) {
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        const uint32_t next = event->key == InputKeyUp ? app->lock_freq + KRF_FINE_STEP :
                                                         app->lock_freq - KRF_FINE_STEP;
        furi_mutex_release(app->mutex);
        if(kinetic_rf_frequency_valid(app, next)) {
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
    if(event->key == InputKeyOk && event->type == InputTypeLong) {
        krf_toggle_sonic(app);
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

static int32_t krf_tick_scan(KineticRf* app, uint32_t now) {
    int32_t level = -1;

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    const KrfFormat format = app->format;
    if(format == KrfFormatSubGhz) {
        /* Warble only while a confirmed transmitter stands above the line. */
        const bool active = app->has_peak && (now - app->last_hit) <= KRF_SIGNAL_HOLD_MS;
        if(active) {
            const uint8_t newest =
                (uint8_t)((app->spark_head + KRF_SPARK_BARS - 1) % KRF_SPARK_BARS);
            level = krf_level_from_rise(app->spark[newest], (float)app->margin_db);
            /* Keep a faint warble through the hold even if this sweep dipped. */
            if(level < 0) level = 0;
        }
    }
    const bool ir_pending = app->ir_pending;
    const bool field_new = app->field_hits != app->field_seen;
    app->field_seen = app->field_hits;
    furi_mutex_release(app->mutex);

    if(format == KrfFormatInfrared && ir_pending) {
        kinetic_rf_ir_stop(app);
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        krf_parse_ir(app);
        furi_mutex_release(app->mutex);
        krf_capture_feedback(app);
        krf_enter_captured(app);
    } else if(format == KrfFormatNfc && field_new) {
        kinetic_rf_sonic_chime(&app->sonic);
        notification_message(app->notifications, &sequence_blink_green_100);
    }
    return level;
}

static int32_t krf_tick_locked(KineticRf* app, uint32_t now) {
    int32_t level = -1;
    const float rssi = kinetic_rf_rx_rssi(app);
    bool burst_done = false;

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    if(app->rx_running) app->rx_rssi = rssi;
    const bool captured = app->captured;
    const uint32_t captured_at = app->captured_at;
    const float margin = (float)app->margin_db;
    float rise = rssi - app->lock_floor;
    if(!captured && app->rx_running && app->settle) {
        /* Just retuned: let the floor meet this preset's noise before listening. */
        app->settle--;
        app->lock_floor += rise * KRF_LOCK_SETTLE;
        rise = 0.0f;
    }
    const bool hot = app->rx_running && rise >= margin && rssi >= KRF_ABS_MIN_DBM;
    if(!captured && app->rx_running) {
        level = krf_level_from_rise(rise, margin);
        if(hot) {
            if(!app->burst) {
                app->burst = true;
                app->burst_start = now;
            }
            app->burst_last = now;
            /* Barely move during a burst, so only a carrier that never stops
             * is ever learned as noise. */
            app->lock_floor += rise * KRF_LOCK_HOT;
            /* A held button still captures: keep the latest pulses. */
            if((now - app->burst_start) > KRF_BURST_MAX_MS) {
                app->burst = false;
                burst_done = true;
            }
        } else {
            /* Track the room's floor on this frequency and preset. */
            app->lock_floor += rise * (rise < 0.0f ? KRF_LOCK_FALL : KRF_LOCK_RISE);
            if(app->burst && (now - app->burst_last) > KRF_BURST_GAP_MS) {
                app->burst = false;
                burst_done = true;
            }
        }
    }
    const uint32_t burst_start = app->burst_start;
    const uint32_t burst_last = app->burst_last;
    const bool raw_mode = app->capture_mode == KrfCaptureRaw;
    furi_mutex_release(app->mutex);

    /* In Auto, a single hot reading is a blip, not a remote: a press lasts
     * at least two ticks. RAW mode keeps everything. */
    if(burst_done && !raw_mode && (burst_last - burst_start) < KRF_TICK_MS) burst_done = false;

    if(burst_done) {
        /* Nothing decoded the burst (or RAW mode is on): keep its pulses. */
        if(kinetic_rf_raw_extract(app, burst_start, burst_last, now)) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            app->capture_format = KrfFormatSubGhz;
            furi_mutex_release(app->mutex);
            krf_capture_feedback(app);
        } else {
            kinetic_rf_rx_start(app);
        }
        return -1;
    }

    if(captured && app->rx_running) {
        krf_finish_capture(app);
    } else if(captured && (now - captured_at) >= KRF_CAPTURE_SHOW_MS) {
        krf_enter_captured(app);
    }
    return captured ? -1 : level;
}

static int32_t krf_tick_captured(KineticRf* app, uint32_t now) {
    if(!app->tx_running) return -1;
    /* Sonic pulse while sending. */
    int32_t level = ((now / KRF_TX_PULSE_MS) % 2U) ? 1000 : -1;
    if(kinetic_rf_tx_done(app)) {
        kinetic_rf_tx_stop(app);
        notification_message(app->notifications, &sequence_blink_stop);
        krf_notice(app, "Sent");
        level = -1;
    }
    return level;
}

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

    switch(mode) {
    case KrfModeLocked:
        level = krf_tick_locked(app, now);
        break;
    case KrfModeCaptured:
        level = krf_tick_captured(app, now);
        break;
    case KrfModeScan:
    default:
        level = krf_tick_scan(app, now);
        break;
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

    app->format = KrfFormatSubGhz;
    app->mode = KrfModeScan;
    app->margin_db = KRF_MARGIN_DEF;
    app->band = KrfBandAll;
    app->sonic_on = true;
    app->lock_freq = KRF_DEFAULT_FREQ;
    app->lock_floor = KRF_LOCK_FLOOR_DEF;
    app->preset = KrfPresetAm650;
    app->capture_mode = KrfCaptureAuto;
    app->peak_rssi = KRF_RSSI_FLOOR;
    app->rx_rssi = KRF_RSSI_FLOOR;
    app->nfc_ready = true;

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

    krf_engine_start(app, app->format);

    bool running = true;
    KrfEvent event;
    while(running) {
        if(furi_message_queue_get(app->queue, &event, KRF_TICK_MS) == FuriStatusOk) {
            running = krf_handle_input(app, &event.input);
        }
        if(running) krf_tick(app);
        view_port_update(app->view_port);
    }

    /* Silence first so the speaker is released before the radios wind down. */
    app->sonic.level = -1;
    kinetic_rf_sonic_stop(&app->sonic);
    krf_engines_stop(app);
    kinetic_rf_ir_free(app);
    kinetic_rf_field_free(app);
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
