// SPDX-License-Identifier: GPL-3.0-only
// KineticOS Signal Lock: radio control. Clean-room implementation.
//
// One thread owns the CC1101 at a time:
//   Scan     the scan thread sweeps the configured frequency list for RSSI and
//            learns a noise floor per frequency, so only real transmitters trip it.
//   Locked   SubGhzWorker feeds the full protocol registry from async RX and
//            keeps every pulse in a ring for a RAW fallback capture.
//   Emulate  async TX plays the captured key through its protocol encoder, or
//            replays the RAW pulses straight from RAM.
// The main thread switches between them and never holds app->mutex while it
// stops a worker, because the decode callback takes that mutex.
#include "kinetic_rf.h"

#include <lib/flipper_format/flipper_format_i.h>
#include <lib/subghz/protocols/base.h>
#include <lib/subghz/types.h>
#include <stdio.h>
#include <string.h>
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
#define KRF_RAW_PRE_US     30000UL
#define KRF_RAW_POST_US    30000UL
#define KRF_RAW_MAX_US     32767UL
#define KRF_RAW_LINE       512U
#define KRF_RAW_TX_REPEAT  2U
#define KRF_RAW_TX_GAP_US  10000UL
#define KRF_FLOOR_FALL     0.3f
#define KRF_FLOOR_RISE     0.05f
#define KRF_FLOOR_RISE_HIT 0.004f
#define KRF_STRONG_DB      10.0f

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

/* Preset names as .sub files spell them. */
static const char* const krf_preset_file_names[KrfPresetCount] = {
    "FuriHalSubGhzPresetOok650Async",
    "FuriHalSubGhzPresetOok270Async",
    "FuriHalSubGhzPreset2FSKDev238Async",
    "FuriHalSubGhzPreset2FSKDev476Async",
};

static const uint32_t krf_band_defaults[KrfBandCount] = {
    KRF_DEFAULT_FREQ,
    315000000,
    KRF_DEFAULT_FREQ,
    868350000,
    915000000,
};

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

bool kinetic_rf_tx_allowed(KineticRf* app, uint32_t frequency) {
    /* Official TX policy: the radio must support the frequency and the
     * provisioned region must allow transmitting on it. */
    return kinetic_rf_frequency_valid(app, frequency) &&
           furi_hal_region_is_frequency_allowed(frequency);
}

uint32_t kinetic_rf_band_default(KrfBand band) {
    return krf_band_defaults[band % KrfBandCount];
}

float kinetic_rf_floor_for(KineticRf* app, uint32_t frequency) {
    if(app->sweeps < KRF_LEARN_SWEEPS) return KRF_LOCK_FLOOR_DEF;
    size_t count = subghz_setting_get_frequency_count(app->setting);
    if(count > KRF_MAX_FREQS) count = KRF_MAX_FREQS;
    size_t best = count;
    uint32_t best_gap = UINT32_MAX;
    for(size_t i = 0; i < count; i++) {
        const uint32_t f = subghz_setting_get_frequency(app->setting, i);
        const uint32_t gap = f > frequency ? f - frequency : frequency - f;
        if(gap < best_gap) {
            best_gap = gap;
            best = i;
        }
    }
    /* Only trust a floor measured within 1 MHz of the lock. */
    if(best == count || best_gap > 1000000UL) return KRF_LOCK_FLOOR_DEF;
    return app->floor[best];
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
        const float margin = (float)app->margin_db;
        const uint32_t sweeps = app->sweeps;
        furi_mutex_release(app->mutex);

        const bool first = sweeps == 0;
        const bool learning = sweeps < KRF_LEARN_SWEEPS;
        float rise_max = 0.0f;
        float hit_rssi = KRF_RSSI_FLOOR;
        float hit_rise = 0.0f;
        uint32_t hit_freq = 0;
        size_t sampled = 0;
        size_t count = subghz_setting_get_frequency_count(app->setting);
        if(count > KRF_MAX_FREQS) count = KRF_MAX_FREQS;

        for(size_t i = 0; i < count && app->scan_running; i++) {
            const uint32_t frequency = subghz_setting_get_frequency(app->setting, i);
            /* Learn every frequency on the first sweep, whatever the band. */
            if(!first && !krf_band_contains(band, frequency)) continue;
            if(!subghz_devices_is_frequency_valid(device, frequency)) continue;

            subghz_devices_idle(device);
            subghz_devices_set_frequency(device, frequency);
            subghz_devices_set_rx(device);
            furi_delay_ms(KRF_SCAN_SETTLE_MS);
            const float rssi = kinetic_rf_sanitize_rssi(subghz_devices_get_rssi(device));
            sampled++;

            float* floor = &app->floor[i];
            if(first) *floor = rssi;
            const float rise = rssi - *floor;
            const bool over = !learning && rise >= margin && rssi >= KRF_ABS_MIN_DBM;

            if(krf_band_contains(band, frequency) && rise > rise_max) rise_max = rise;
            if(over && krf_band_contains(band, frequency) && rssi > hit_rssi) {
                hit_rssi = rssi;
                hit_rise = rise;
                hit_freq = frequency;
            }

            /* Fall fast to quiet readings, rise slowly, and barely move during
             * a hit so a keyfob never teaches the floor, while a carrier that
             * never stops eventually does. */
            float rate = KRF_FLOOR_FALL;
            if(rise > 0.0f) {
                rate = learning ? KRF_FLOOR_FALL : (over ? KRF_FLOOR_RISE_HIT : KRF_FLOOR_RISE);
            }
            *floor += rise * rate;
        }
        subghz_devices_idle(device);

        const uint32_t now = furi_get_tick();
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        if(sampled) {
            app->spark[app->spark_head] = rise_max;
            app->spark_head = (uint8_t)((app->spark_head + 1) % KRF_SPARK_BARS);
            if(app->sweeps < UINT32_MAX) app->sweeps++;
        }
        if(hit_freq) {
            if(app->hit_streak < UINT8_MAX) app->hit_streak++;
        } else {
            app->hit_streak = 0;
        }
        /* A transmitter holds for two sweeps; a strong one counts at once. */
        const bool confirmed = hit_freq &&
                               (app->hit_streak >= 2 || hit_rise >= margin + KRF_STRONG_DB);
        if(confirmed) {
            /* A new burst replaces the latch; within a burst keep the strongest. */
            const bool new_burst = (now - app->last_hit) > KRF_SIGNAL_HOLD_MS;
            if(!app->has_peak || new_burst || hit_rssi >= app->peak_rssi) {
                app->peak_freq = hit_freq;
                app->peak_rssi = hit_rssi;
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
    KineticRf* app = context;
    subghz_receiver_reset(app->receiver);
}

/* Runs on the SubGhzWorker thread for every pulse: decode it, and keep it in
 * the RAW ring, merging same-level runs so the ring always alternates. */
static void krf_worker_pair(void* context, bool level, uint32_t duration) {
    KineticRf* app = context;
    subghz_receiver_decode(app->receiver, level, duration);

    if(!app->ring) return;
    const uint32_t count = app->ring_count;
    if(count && app->ring_level == level) {
        int16_t* last = &app->ring[(count - 1) % KRF_RING_SIZE];
        uint32_t merged = (uint32_t)(*last < 0 ? -*last : *last) + duration;
        if(merged > KRF_RAW_MAX_US) merged = KRF_RAW_MAX_US;
        *last = level ? (int16_t)merged : (int16_t)(-(int32_t)merged);
        return;
    }
    if(duration > KRF_RAW_MAX_US) duration = KRF_RAW_MAX_US;
    app->ring[count % KRF_RING_SIZE] = level ? (int16_t)duration : (int16_t)(-(int32_t)duration);
    app->ring_level = level;
    app->ring_count = count + 1;
}

/* Runs on the SubGhzWorker thread for every decoded frame. */
static void krf_rx_callback(
    SubGhzReceiver* receiver,
    SubGhzProtocolDecoderBase* decoder_base,
    void* context) {
    KineticRf* app = context;

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    if(!app->captured && app->mode == KrfModeLocked && app->capture_mode == KrfCaptureAuto) {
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
    app->ring_count = 0;
    app->ring_level = false;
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

/* ---- RAW capture ---- */

static void krf_raw_clear(KineticRf* app) {
    if(app->raw_data) {
        free(app->raw_data);
        app->raw_data = NULL;
    }
    app->raw_count = 0;
}

void kinetic_rf_raw_release(KineticRf* app) {
    if(app->tx_running) return;
    krf_raw_clear(app);
}

bool kinetic_rf_raw_extract(KineticRf* app, uint32_t start, uint32_t last, uint32_t now) {
    /* Joins the worker thread, so the ring is stable from here on. */
    kinetic_rf_rx_stop(app);

    const uint32_t total = app->ring_count;
    const uint32_t stored = total < KRF_RING_SIZE ? total : KRF_RING_SIZE;
    if(stored < KRF_RAW_MIN_PULSES) return false;

    /* RSSI is sampled once per tick, so pad the burst on both sides. */
    const uint32_t tail_ms = now - last;
    const uint32_t skip_us =
        tail_ms * 1000UL > KRF_RAW_POST_US ? tail_ms * 1000UL - KRF_RAW_POST_US : 0;
    const uint32_t span_us =
        (last - start + KRF_TICK_MS) * 1000UL + KRF_RAW_PRE_US + KRF_RAW_POST_US;

    /* Walk back from the newest pulse: skip the quiet tail, then take the burst. */
    uint32_t newest = 0; /* Pulses skipped from the end. */
    uint32_t skipped = 0;
    while(newest < stored && skipped < skip_us) {
        const int16_t v = app->ring[(total - 1 - newest) % KRF_RING_SIZE];
        skipped += (uint32_t)(v < 0 ? -v : v);
        newest++;
    }
    uint32_t taken = 0;
    uint32_t taken_us = 0;
    while(newest + taken < stored && taken_us < span_us) {
        const int16_t v = app->ring[(total - 1 - newest - taken) % KRF_RING_SIZE];
        taken_us += (uint32_t)(v < 0 ? -v : v);
        taken++;
    }
    if(taken < KRF_RAW_MIN_PULSES) return false;

    int32_t* data = malloc(taken * sizeof(int32_t));
    size_t count = 0;
    uint32_t length_us = 0;
    const uint32_t first = total - newest - taken; /* Oldest pulse kept. */
    for(uint32_t i = 0; i < taken; i++) {
        const int16_t v = app->ring[(first + i) % KRF_RING_SIZE];
        /* Start on a high level so every replay begins with the carrier. */
        if(count == 0 && v <= 0) continue;
        data[count++] = v;
        length_us += (uint32_t)(v < 0 ? -v : v);
    }
    if(count < KRF_RAW_MIN_PULSES) {
        free(data);
        return false;
    }

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    krf_raw_clear(app);
    app->raw_data = data;
    app->raw_count = count;
    app->capture_raw = true;
    app->capture_protocol = NULL;
    app->capture_bits = 0;
    strncpy(app->protocol_name, "RAW", sizeof(app->protocol_name) - 1);
    app->protocol_name[sizeof(app->protocol_name) - 1] = '\0';
    snprintf(app->detail[0], KRF_DETAIL_LEN, "%lu pulses", (unsigned long)count);
    snprintf(app->detail[1], KRF_DETAIL_LEN, "%lu ms", (unsigned long)(length_us / 1000UL));
    app->captured = true;
    app->captured_at = furi_get_tick();
    furi_mutex_release(app->mutex);
    return true;
}

/* Feeds the RAW pulses to async TX. Runs in interrupt context: no locks. */
static LevelDuration krf_raw_yield(void* context) {
    KineticRf* app = context;
    if(app->raw_tx_index >= app->raw_count) {
        app->raw_tx_index = 0;
        app->raw_tx_repeat++;
        if(app->raw_tx_repeat >= KRF_RAW_TX_REPEAT) return level_duration_reset();
        return level_duration_make(false, KRF_RAW_TX_GAP_US);
    }
    const int32_t v = app->raw_data[app->raw_tx_index++];
    return level_duration_make(v > 0, (uint32_t)(v < 0 ? -v : v));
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
    const bool raw = app->capture_raw;
    const uint32_t frequency = app->lock_freq;
    const KrfPreset preset = app->preset;
    furi_mutex_release(app->mutex);

    if(raw) {
        if(!app->raw_data || !app->raw_count) return "Can't send";
    } else if(!protocol || !(protocol->flag & SubGhzProtocolFlag_Send)) {
        return "Can't send";
    }
    if(!kinetic_rf_tx_allowed(app, frequency)) return "TX blocked";

    if(raw) {
        app->raw_tx_index = 0;
        app->raw_tx_repeat = 0;
    } else {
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
    const bool started =
        raw ? subghz_devices_start_async_tx(device, krf_raw_yield, app) :
              subghz_devices_start_async_tx(device, subghz_transmitter_yield, app->transmitter);
    if(!started) {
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
    if(app->transmitter) subghz_transmitter_stop(app->transmitter);
    krf_tx_release(app);
    app->tx_running = false;
}

/* ---- save ---- */

bool kinetic_rf_next_path(
    Storage* storage,
    const char* dir,
    const char* ext,
    char* out,
    size_t size) {
    if(!storage_simply_mkdir(storage, dir)) return false;
    for(uint32_t index = 1; index <= KRF_SAVE_MAX_INDEX; index++) {
        snprintf(out, size, "%s/kinetic_%04lu%s", dir, (unsigned long)index, ext);
        if(!storage_common_exists(storage, out)) return true;
    }
    return false;
}

/* Writes a standard Flipper RAW .sub: header, frequency, preset, protocol,
 * then RAW_Data lines of at most 512 signed microsecond values. */
static bool krf_save_raw(KineticRf* app, Storage* storage, const char* path) {
    FlipperFormat* file = flipper_format_file_alloc(storage);
    bool ok = false;
    do {
        if(!flipper_format_file_open_new(file, path)) break;
        if(!flipper_format_write_header_cstr(file, SUBGHZ_RAW_FILE_TYPE, SUBGHZ_RAW_FILE_VERSION))
            break;
        const uint32_t frequency = app->lock_freq;
        if(!flipper_format_write_uint32(file, "Frequency", &frequency, 1)) break;
        if(!flipper_format_write_string_cstr(
               file, "Preset", krf_preset_file_names[app->preset % KrfPresetCount]))
            break;
        if(!flipper_format_write_string_cstr(file, "Protocol", "RAW")) break;
        size_t done = 0;
        while(done < app->raw_count) {
            size_t chunk = app->raw_count - done;
            if(chunk > KRF_RAW_LINE) chunk = KRF_RAW_LINE;
            if(!flipper_format_write_int32(file, "RAW_Data", &app->raw_data[done], (uint16_t)chunk))
                break;
            done += chunk;
        }
        ok = done == app->raw_count;
    } while(false);
    flipper_format_file_close(file);
    flipper_format_free(file);
    return ok;
}

bool kinetic_rf_save(KineticRf* app) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    bool saved = false;
    char path[48];

    do {
        if(!kinetic_rf_next_path(storage, KRF_SAVE_DIR, ".sub", path, sizeof(path))) break;

        if(app->capture_raw) {
            /* The main thread owns raw_data; nothing else writes it. */
            if(!krf_save_raw(app, storage, path)) break;
        } else {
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
            if(!written) break;
        }

        if(storage_common_stat(storage, path, NULL) != FSE_OK) break;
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
    subghz_worker_set_context(app->worker, app);
    app->ring = malloc(KRF_RING_SIZE * sizeof(int16_t));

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
    free(app->ring);
    app->ring = NULL;
    krf_raw_clear(app);
}
