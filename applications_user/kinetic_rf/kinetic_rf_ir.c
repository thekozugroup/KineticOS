// SPDX-License-Identifier: GPL-3.0-only
// KineticOS Signal Lock: infrared capture, replay and save. Clean-room implementation.
//
// The stock InfraredWorker listens on the IR receiver and runs every built-in
// decoder (NEC, Samsung, RC5, RC6, SIRC, Kaseikyo, Pioneer, RCA). Anything it
// cannot decode arrives as RAW mark/space timings, which replay just as well.
#include "kinetic_rf.h"

#include <stdio.h>
#include <string.h>

#define TAG "KineticRf"

#define KRF_IR_DIR         EXT_PATH("infrared")
#define KRF_IR_FILE_HEADER "IR signals file"
#define KRF_IR_FILE_VER    1U
#define KRF_IR_NAME        "Kinetic"

/* Runs on the InfraredWorker thread. Keeps the first signal and ignores the
 * rest until the main thread opens it. */
static void krf_ir_received(void* context, InfraredWorkerSignal* signal) {
    KineticRf* app = context;

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    const bool wanted = !app->ir_pending && app->mode == KrfModeScan &&
                        app->format == KrfFormatInfrared;
    if(wanted) {
        if(infrared_worker_signal_is_decoded(signal)) {
            const InfraredMessage* message = infrared_worker_get_decoded_signal(signal);
            /* A bare repeat frame carries no command of its own. */
            if(message && !message->repeat) {
                app->ir_message = *message;
                app->ir_is_raw = false;
                app->ir_count = 0;
                app->ir_pending = true;
            }
        } else {
            const uint32_t* timings = NULL;
            size_t count = 0;
            infrared_worker_get_raw_signal(signal, &timings, &count);
            /* A handful of edges is ambient light, not a remote. */
            if(timings && count >= KRF_IR_RAW_MIN) {
                if(count > KRF_IR_RAW_MAX) count = KRF_IR_RAW_MAX;
                memcpy(app->ir_timings, timings, count * sizeof(uint32_t));
                app->ir_count = count;
                app->ir_is_raw = true;
                app->ir_pending = true;
            }
        }
    }
    furi_mutex_release(app->mutex);
}

void kinetic_rf_ir_start(KineticRf* app) {
    if(app->ir_running) return;
    const bool busy = furi_hal_infrared_is_busy();
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->ir_busy = busy;
    app->ir_pending = false;
    furi_mutex_release(app->mutex);
    if(busy) return;

    if(!app->ir_worker) {
        app->ir_worker = infrared_worker_alloc();
        infrared_worker_rx_set_received_signal_callback(app->ir_worker, krf_ir_received, app);
        infrared_worker_rx_enable_signal_decoding(app->ir_worker, true);
        infrared_worker_rx_enable_blink_on_receiving(app->ir_worker, true);
    }
    infrared_worker_rx_start(app->ir_worker);
    app->ir_running = true;
}

void kinetic_rf_ir_stop(KineticRf* app) {
    if(!app->ir_running) return;
    infrared_worker_rx_stop(app->ir_worker);
    app->ir_running = false;
}

void kinetic_rf_ir_free(KineticRf* app) {
    kinetic_rf_ir_stop(app);
    if(app->ir_worker) {
        infrared_worker_free(app->ir_worker);
        app->ir_worker = NULL;
    }
}

const char* kinetic_rf_ir_send(KineticRf* app) {
    kinetic_rf_ir_stop(app);
    if(furi_hal_infrared_is_busy()) return "IR busy";

    /* The capture is stable: the worker is stopped and only it writes. */
    if(app->ir_is_raw) {
        if(!app->ir_count) return "Can't send";
        infrared_send_raw_ext(
            app->ir_timings,
            (uint32_t)app->ir_count,
            true,
            INFRARED_COMMON_CARRIER_FREQUENCY,
            INFRARED_COMMON_DUTY_CYCLE);
    } else {
        if(!infrared_is_protocol_valid(app->ir_message.protocol)) return "Can't send";
        infrared_send(&app->ir_message, 1);
    }
    return NULL;
}

/* Same layout the stock Infrared app writes, so the file opens there and in
 * Quick Remotes: header, a blank comment, then name, type and the payload. */
bool kinetic_rf_ir_save(KineticRf* app) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    FlipperFormat* file = flipper_format_file_alloc(storage);
    char path[48];
    bool saved = false;

    do {
        if(!kinetic_rf_next_path(storage, KRF_IR_DIR, ".ir", path, sizeof(path))) break;
        if(!flipper_format_file_open_new(file, path)) break;
        if(!flipper_format_write_header_cstr(file, KRF_IR_FILE_HEADER, KRF_IR_FILE_VER)) break;
        if(!flipper_format_write_comment_cstr(file, "")) break;
        if(!flipper_format_write_string_cstr(file, "name", KRF_IR_NAME)) break;

        if(app->ir_is_raw) {
            const uint32_t frequency = INFRARED_COMMON_CARRIER_FREQUENCY;
            const float duty = INFRARED_COMMON_DUTY_CYCLE;
            if(!flipper_format_write_string_cstr(file, "type", "raw")) break;
            if(!flipper_format_write_uint32(file, "frequency", &frequency, 1)) break;
            if(!flipper_format_write_float(file, "duty_cycle", &duty, 1)) break;
            if(!flipper_format_write_uint32(file, "data", app->ir_timings, (uint16_t)app->ir_count))
                break;
        } else {
            const InfraredMessage* message = &app->ir_message;
            if(!flipper_format_write_string_cstr(file, "type", "parsed")) break;
            if(!flipper_format_write_string_cstr(
                   file, "protocol", infrared_get_protocol_name(message->protocol)))
                break;
            if(!flipper_format_write_hex(file, "address", (const uint8_t*)&message->address, 4))
                break;
            if(!flipper_format_write_hex(file, "command", (const uint8_t*)&message->command, 4))
                break;
        }
        saved = true;
    } while(false);

    flipper_format_file_close(file);
    flipper_format_free(file);
    if(saved) FURI_LOG_I(TAG, "Saved %s", path);
    furi_record_close(RECORD_STORAGE);
    return saved;
}
