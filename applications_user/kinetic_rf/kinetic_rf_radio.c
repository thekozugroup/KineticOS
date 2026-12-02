// SPDX-License-Identifier: GPL-3.0-only
// KineticOS Signal Lock: radio control. Clean-room implementation.
//
// One thread owns the CC1101 at a time:
//   Scan     the scan thread sweeps the configured frequency list for RSSI.
//   Locked   SubGhzWorker feeds the full protocol registry from async RX.
//   Emulate  async TX plays the captured key through its protocol encoder.
// The main thread switches between them and never holds app->mutex while it
// stops a worker, because the decode callback takes that mutex.
#include "kinetic_rf.h"

#include <lib/flipper_format/flipper_format_i.h>
#include <lib/subghz/protocols/base.h>
#include <stdio.h>
#include <toolbox/stream/stream.h>

#define TAG "KineticRf"

#define KRF_SAVE_DIR       EXT_PATH("subghz")
#define KRF_SETTING_USER   EXT_PATH("subghz/assets/setting_user")
#define KRF_KEYSTORE       EXT_PATH("subghz/assets/keeloq_mfcodes")
#define KRF_KEYSTORE_USER  EXT_PATH("subghz/assets/keeloq_mfcodes_user")
#define KRF_CAME_ATOMO     EXT_PATH("subghz/assets/came_atomo")
#define KRF_NICE_FLOR_S    EXT_PATH("subghz/assets/nice_flor_s")
#define KRF_ALUTECH_AT_4N  EXT_PATH("subghz/assets/alutech_at_4n")
#define KRF_SCAN_SETTLE_MS 2
#define KRF_SCAN_STACK     1536
#define KRF_SAVE_MAX_INDEX 9999UL

typedef struct {
    uint32_t low;
    uint32_t high;
} KrfRange;

static const FuriHalSubGhzPreset krf_preset_ids[KrfPresetCount] = {
    FuriHalSubGhzPresetOok650Async,
    FuriHalSubGhzPresetOok270Async,
    FuriHalSubGhzPreset2FSKDev238Async,
    FuriHalSubGhzPreset2FSKDev476Async,
};

/* Names the stock Sub-GHz app and .sub files use for these presets. */
static const char* const krf_preset_names[KrfPresetCount] = {"AM650", "AM270", "FM238", "FM476"};

static const char* const krf_band_names[KrfBandCount] = {"All", "315", "433", "868", "915"};

static const KrfRange krf_band_ranges[KrfBandCount] = {
    {0, UINT32_MAX},
    {299000000, 349000000},
    {386000000, 465000000},
    {778000000, 890000000},
    {890000001, 929000000},
};

const char* kinetic_rf_preset_label(KrfPreset preset) {
    return krf_preset_names[preset % KrfPresetCount];
}

const char* kinetic_rf_band_label(KrfBand band) {
    return krf_band_names[band % KrfBandCount];
}

/* The emulator and an unpowered radio can return garbage; keep it in range. */
float kinetic_rf_sanitize_rssi(float rssi) {
    if(!(rssi == rssi)) return KRF_RSSI_FLOOR; /* NaN */
    if(rssi < KRF_RSSI_FLOOR) return KRF_RSSI_FLOOR;
    if(rssi > 0.0f) return 0.0f;
    return rssi;
}

bool kinetic_rf_frequency_valid(KineticRf* app, uint32_t frequency) {
    /* The device's set_frequency crashes on an invalid value, so every caller checks first. */
    return app->device && subghz_devices_is_frequency_valid(app->device, frequency);
}

static bool krf_band_contains(KrfBand band, uint32_t frequency) {
    const KrfRange* range = &krf_band_ranges[band % KrfBandCount];
    return frequency >= range->low && frequency <= range->high;
}

/* ---- scan ---- */

static int32_t krf_scan_thread(void* context) {
    KineticRf* app = context;
    const SubGhzDevice* device = app->device;

    subghz_devices_reset(device);
    subghz_devices_idle(device);
    subghz_devices_load_preset(device, FuriHalSubGhzPresetOok650Async, NULL);

    while(app->scan_running) {
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        const KrfBand band = app->band;
        const float threshold = (float)app->threshold_dbm;
        furi_mutex_release(app->mutex);

        float best_rssi = KRF_RSSI_FLOOR;
        uint32_t best_freq = 0;
        size_t sampled = 0;
        const size_t count = subghz_setting_get_frequency_count(app->setting);

        for(size_t i = 0; i < count && app->scan_running; i++) {
            const uint32_t frequency = subghz_setting_get_frequency(app->setting, i);
            if(!krf_band_contains(band, frequency)) continue;
            if(!subghz_devices_is_frequency_valid(device, frequency)) continue;

            subghz_devices_idle(device);
            subghz_devices_set_frequency(device, frequency);
            subghz_devices_set_rx(device);
            furi_delay_ms(KRF_SCAN_SETTLE_MS);
            const float rssi = kinetic_rf_sanitize_rssi(subghz_devices_get_rssi(device));
            sampled++;
            if(rssi > best_rssi) {
                best_rssi = rssi;
                best_freq = frequency;
            }
        }
        subghz_devices_idle(device);

        const uint32_t now = furi_get_tick();
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        app->spark[app->spark_head] = best_rssi;
        app->spark_head = (uint8_t)((app->spark_head + 1) % KRF_SPARK_BARS);
        app->sweep_rssi = best_rssi;
        app->sweep_freq = best_freq;
        if(sampled && best_freq && best_rssi >= threshold) {
            /* A new burst replaces the latch; within a burst keep the strongest. */
            const bool new_burst = (now - app->last_hit) > KRF_SIGNAL_HOLD_MS;
            if(!app->has_peak || new_burst || best_rssi >= app->peak_rssi) {
                app->peak_freq = best_freq;
                app->peak_rssi = best_rssi;
            }
            app->has_peak = true;
            app->last_hit = now;
        }
        furi_mutex_release(app->mutex);

        /* Yield to the GUI; back off when the band has nothing to sample. */
        furi_delay_ms(sampled ? 4 : 100);
    }

    subghz_devices_idle(device);
    return 0;
}

void kinetic_rf_scan_start(KineticRf* app) {
    if(app->scan_running || !app->device) return;
    app->scan_running = true;
    furi_thread_start(app->scan_thread);
}

void kinetic_rf_scan_stop(KineticRf* app) {
    if(!app->scan_running) return;
    app->scan_running = false;
    furi_thread_join(app->scan_thread);
}

/* ---- receive and decode ---- */

static void krf_worker_overrun(void* context) {
    subghz_receiver_reset(context);
}

static void krf_worker_pair(void* context, bool level, uint32_t duration) {
    subghz_receiver_decode(context, level, duration);
}

/* Runs on the SubGhzWorker thread for every decoded frame. */
static void krf_rx_callback(
    SubGhzReceiver* receiver,
    SubGhzProtocolDecoderBase* decoder_base,
    void* context) {
    KineticRf* app = context;

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    if(!app->captured && app->mode == KrfModeLocked) {
        app->radio_preset.frequency = app->lock_freq;
        furi_string_set(app->radio_preset.name, krf_preset_names[app->preset % KrfPresetCount]);
        app->radio_preset.data = NULL;
        app->radio_preset.data_size = 0;
        if(subghz_protocol_decoder_base_serialize(
               decoder_base, app->capture_fff, &app->radio_preset) == SubGhzProtocolStatusOk) {
            furi_string_reset(app->capture_text);
            subghz_protocol_decoder_base_get_string(decoder_base, app->capture_text);
            app->capture_protocol = decoder_base->protocol;
            app->captured = true;
            app->captured_at = furi_get_tick();
        }
    }
    furi_mutex_release(app->mutex);

    subghz_receiver_reset(receiver);
}

void kinetic_rf_rx_start(KineticRf* app) {
    if(app->rx_running || !app->device) return;
    const SubGhzDevice* device = app->device;

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    const KrfPreset preset = app->preset;
    uint32_t frequency = app->lock_freq;
    furi_mutex_release(app->mutex);
    if(!kinetic_rf_frequency_valid(app, frequency)) return;

    subghz_devices_reset(device);
    subghz_devices_idle(device);
    subghz_devices_load_preset(device, krf_preset_ids[preset % KrfPresetCount], NULL);
    subghz_devices_set_frequency(device, frequency);
    subghz_devices_flush_rx(device);
    subghz_receiver_reset(app->receiver);
    subghz_devices_start_async_rx(device, subghz_worker_rx_callback, app->worker);
    subghz_worker_start(app->worker);
    app->rx_running = true;
}

void kinetic_rf_rx_stop(KineticRf* app) {
    if(!app->rx_running) return;
    if(subghz_worker_is_running(app->worker)) {
        subghz_worker_stop(app->worker);
    }
    subghz_devices_stop_async_rx(app->device);
    subghz_devices_idle(app->device);
    app->rx_running = false;
}

float kinetic_rf_rx_rssi(KineticRf* app) {
    if(!app->rx_running) return KRF_RSSI_FLOOR;
    return kinetic_rf_sanitize_rssi(subghz_devices_get_rssi(app->device));
}

/* ---- emulate ---- */

static void krf_tx_release(KineticRf* app) {
    if(app->transmitter) {
        subghz_transmitter_free(app->transmitter);
        app->transmitter = NULL;
    }
    subghz_devices_idle(app->device);
}

const char* kinetic_rf_tx_start(KineticRf* app) {
    if(app->tx_running) return NULL;
    if(!app->device) return "No radio";
    const SubGhzDevice* device = app->device;

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    const SubGhzProtocol* protocol = app->capture_protocol;
    const uint32_t frequency = app->lock_freq;
    const KrfPreset preset = app->preset;
    furi_mutex_release(app->mutex);

    if(!protocol || !(protocol->flag & SubGhzProtocolFlag_Send)) return "Can't send";
    /* Official TX policy: the radio must support the frequency and the
     * provisioned region must allow transmitting on it. */
    if(!kinetic_rf_frequency_valid(app, frequency) ||
       !furi_hal_region_is_frequency_allowed(frequency)) {
        return "TX blocked";
    }

    app->transmitter = subghz_transmitter_alloc_init(app->environment, protocol->name);
    if(!app->transmitter) return "Can't send";

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    const uint32_t repeat = KRF_TX_REPEAT;
    flipper_format_rewind(app->capture_fff);
    flipper_format_insert_or_update_uint32(app->capture_fff, "Repeat", &repeat, 1);
    flipper_format_rewind(app->capture_fff);
    const SubGhzProtocolStatus status =
        subghz_transmitter_deserialize(app->transmitter, app->capture_fff);
    furi_mutex_release(app->mutex);
    if(status != SubGhzProtocolStatusOk) {
        krf_tx_release(app);
        return "Can't send";
    }

    subghz_devices_reset(device);
    subghz_devices_idle(device);
    subghz_devices_load_preset(device, krf_preset_ids[preset % KrfPresetCount], NULL);
    subghz_devices_set_frequency(device, frequency);
    /* set_tx refuses when the region policy marks this frequency receive-only. */
    if(!subghz_devices_set_tx(device)) {
        krf_tx_release(app);
        return "TX blocked";
    }
    if(!subghz_devices_start_async_tx(device, subghz_transmitter_yield, app->transmitter)) {
        krf_tx_release(app);
        return "TX blocked";
    }
    app->tx_running = true;
    app->tx_started = furi_get_tick();
    return NULL;
}

bool kinetic_rf_tx_done(KineticRf* app) {
    if(!app->tx_running) return true;
    return subghz_devices_is_async_complete_tx(app->device) ||
           (furi_get_tick() - app->tx_started) > KRF_TX_TIMEOUT_MS;
}

void kinetic_rf_tx_stop(KineticRf* app) {
    if(!app->tx_running) return;
    subghz_devices_stop_async_tx(app->device);
    subghz_transmitter_stop(app->transmitter);
    krf_tx_release(app);
    app->tx_running = false;
}

/* ---- save ---- */

bool kinetic_rf_save(KineticRf* app) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    bool saved = false;
    char path[48];

    do {
        if(!storage_simply_mkdir(storage, KRF_SAVE_DIR)) break;

        uint32_t index = 1;
        for(; index <= KRF_SAVE_MAX_INDEX; index++) {
            snprintf(path, sizeof(path), "%s/kinetic_%04lu.sub", KRF_SAVE_DIR, index);
            if(!storage_common_exists(storage, path)) break;
        }
        if(index > KRF_SAVE_MAX_INDEX) break;

        /* Save a copy so the capture used for Emulate stays untouched. */
        FlipperFormat* copy = flipper_format_string_alloc();
        Stream* stream = flipper_format_get_raw_stream(copy);
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        stream_copy_full(flipper_format_get_raw_stream(app->capture_fff), stream);
        furi_mutex_release(app->mutex);
        /* Same clean-up the stock app does before saving a key file. */
        flipper_format_delete_key(copy, "Repeat");
        flipper_format_delete_key(copy, "Manufacture");
        stream_seek(stream, 0, StreamOffsetFromStart);
        const size_t written = stream_save_to_file(stream, storage, path, FSOM_CREATE_ALWAYS);
        flipper_format_free(copy);

        if(!written || storage_common_stat(storage, path, NULL) != FSE_OK) break;
        FURI_LOG_I(TAG, "Saved %s", path);
        saved = true;
    } while(false);

    furi_record_close(RECORD_STORAGE);
    return saved;
}

/* ---- lifecycle ---- */

bool kinetic_rf_radio_alloc(KineticRf* app) {
    app->setting = subghz_setting_alloc();
    /* Region defaults plus any frequencies the user added for the stock app. */
    subghz_setting_load(app->setting, KRF_SETTING_USER);

    app->environment = subghz_environment_alloc();
    /* Keystores are optional: without them KeeLoq still shows as encrypted. */
    if(!subghz_environment_load_keystore(app->environment, KRF_KEYSTORE)) {
        FURI_LOG_I(TAG, "No keystore");
    }
    subghz_environment_load_keystore(app->environment, KRF_KEYSTORE_USER);
    subghz_environment_set_came_atomo_rainbow_table_file_name(app->environment, KRF_CAME_ATOMO);
    subghz_environment_set_alutech_at_4n_rainbow_table_file_name(
        app->environment, KRF_ALUTECH_AT_4N);
    subghz_environment_set_nice_flor_s_rainbow_table_file_name(app->environment, KRF_NICE_FLOR_S);
    subghz_environment_set_protocol_registry(app->environment, &subghz_protocol_registry);

    app->receiver = subghz_receiver_alloc_init(app->environment);
    subghz_receiver_set_filter(app->receiver, SubGhzProtocolFlag_Decodable);
    subghz_receiver_set_rx_callback(app->receiver, krf_rx_callback, app);

    app->worker = subghz_worker_alloc();
    subghz_worker_set_overrun_callback(app->worker, krf_worker_overrun);
    subghz_worker_set_pair_callback(app->worker, krf_worker_pair);
    subghz_worker_set_context(app->worker, app->receiver);

    app->capture_fff = flipper_format_string_alloc();
    app->capture_text = furi_string_alloc();
    app->radio_preset.name = furi_string_alloc();

    app->scan_thread = furi_thread_alloc_ex("KrfScan", KRF_SCAN_STACK, krf_scan_thread, app);

    subghz_devices_init();
    app->device = subghz_devices_get_by_name(SUBGHZ_DEVICE_CC1101_INT_NAME);
    if(!app->device) return false;
    /* The internal radio has no begin hook, so false here is not an error. */
    subghz_devices_begin(app->device);
    subghz_devices_reset(app->device);
    subghz_devices_idle(app->device);
    return true;
}

void kinetic_rf_radio_free(KineticRf* app) {
    kinetic_rf_tx_stop(app);
    kinetic_rf_rx_stop(app);
    kinetic_rf_scan_stop(app);

    if(app->device) {
        subghz_devices_idle(app->device);
        subghz_devices_sleep(app->device);
        subghz_devices_end(app->device);
        app->device = NULL;
    }
    subghz_devices_deinit();

    furi_thread_free(app->scan_thread);
    subghz_worker_free(app->worker);
    subghz_receiver_free(app->receiver);
    subghz_environment_free(app->environment);
    subghz_setting_free(app->setting);
    flipper_format_free(app->capture_fff);
    furi_string_free(app->capture_text);
    furi_string_free(app->radio_preset.name);
}
