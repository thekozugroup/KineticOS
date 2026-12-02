// SPDX-License-Identifier: GPL-3.0-only
// KineticOS Signal Lock: NFC and RFID reader field probe. Clean-room implementation.
//
// The NFC (13.56 MHz) and RFID (125 kHz) field detectors share TIM1 and the
// IRQ/pull pin, so they never run together: each cycle probes NFC for about
// 5 ms, releases it, then probes RFID for about 105 ms and stops it.
#include "kinetic_rf.h"

#define KRF_FIELD_STACK   2048
#define KRF_FIELD_NFC_MS  5
#define KRF_FIELD_RFID_MS 105
#define KRF_FIELD_REST_MS 10

static bool krf_nfc_probe(bool* available) {
    if(furi_hal_nfc_is_hal_ready() != FuriHalNfcErrorNone ||
       furi_hal_nfc_acquire() != FuriHalNfcErrorNone) {
        *available = false;
        return false;
    }
    *available = true;
    bool present = false;
    if(furi_hal_nfc_low_power_mode_stop() == FuriHalNfcErrorNone) {
        furi_hal_nfc_field_detect_start();
        furi_delay_ms(KRF_FIELD_NFC_MS);
        present = furi_hal_nfc_field_is_present();
        furi_hal_nfc_field_detect_stop();
    }
    furi_hal_nfc_low_power_mode_start();
    furi_hal_nfc_release();
    return present;
}

static bool krf_rfid_probe(void) {
    furi_hal_rfid_field_detect_start();
    furi_delay_ms(KRF_FIELD_RFID_MS);
    uint32_t frequency = 0;
    const bool present = furi_hal_rfid_field_is_present(&frequency);
    furi_hal_rfid_field_detect_stop();
    return present;
}

static int32_t krf_field_thread(void* context) {
    KineticRf* app = context;
    while(app->field_running) {
        bool available = false;
        const bool nfc = krf_nfc_probe(&available);
        if(!app->field_running) break;
        const bool rfid = krf_rfid_probe();
        const bool any = nfc || rfid;

        furi_mutex_acquire(app->mutex, FuriWaitForever);
        app->nfc_ready = available;
        app->nfc_field = nfc;
        app->rfid_field = rfid;
        /* Count each new field once, on its rising edge. */
        if(any && !app->field_any && app->field_hits < UINT32_MAX) app->field_hits++;
        app->field_any = any;
        furi_mutex_release(app->mutex);

        furi_delay_ms(KRF_FIELD_REST_MS);
    }
    return 0;
}

void kinetic_rf_field_start(KineticRf* app) {
    if(app->field_running) return;
    if(!app->field_thread) {
        app->field_thread =
            furi_thread_alloc_ex("KrfField", KRF_FIELD_STACK, krf_field_thread, app);
    }
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->nfc_ready = true;
    app->nfc_field = false;
    app->rfid_field = false;
    app->field_any = false;
    furi_mutex_release(app->mutex);
    app->field_running = true;
    furi_thread_start(app->field_thread);
}

void kinetic_rf_field_stop(KineticRf* app) {
    if(!app->field_running) return;
    app->field_running = false;
    furi_thread_join(app->field_thread);
}

void kinetic_rf_field_free(KineticRf* app) {
    kinetic_rf_field_stop(app);
    if(app->field_thread) {
        furi_thread_free(app->field_thread);
        app->field_thread = NULL;
    }
}
