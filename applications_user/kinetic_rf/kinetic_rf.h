// SPDX-License-Identifier: GPL-3.0-only
// KineticOS Signal Lock: portrait signal hunter for Sub-GHz, infrared and
// NFC/RFID fields, with decode, RAW capture, save, replay and sonic audio.
// Clean-room implementation.
#pragma once

#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>

#include <infrared.h>
#include <infrared_transmit.h>
#include <infrared_worker.h>
#include <lib/flipper_format/flipper_format.h>
#include <lib/subghz/devices/cc1101_int/cc1101_int_interconnect.h>
#include <lib/subghz/devices/devices.h>
#include <lib/subghz/environment.h>
#include <lib/subghz/receiver.h>
#include <lib/subghz/subghz_protocol_registry.h>
#include <lib/subghz/subghz_setting.h>
#include <lib/subghz/subghz_worker.h>
#include <lib/subghz/transmitter.h>

#define KRF_TICK_MS         40
#define KRF_SPARK_BARS      24
#define KRF_RSSI_FLOOR      (-127.0f)
#define KRF_DEFAULT_FREQ    433920000UL
#define KRF_FINE_STEP       50000UL
#define KRF_DETAIL_LINES    2
#define KRF_DETAIL_LEN      40
#define KRF_NOTICE_LEN      16
#define KRF_NOTICE_MS       1500
#define KRF_SIGNAL_HOLD_MS  1200
#define KRF_CAPTURE_SHOW_MS 700
#define KRF_TX_TIMEOUT_MS   6000
#define KRF_TX_REPEAT       10

/* Adaptive squelch. Each scanned frequency keeps its own noise floor, and a
 * signal must rise `margin` dB above that floor to count. */
#define KRF_MAX_FREQS      64
#define KRF_LEARN_SWEEPS   6
#define KRF_MARGIN_DEF     12
#define KRF_MARGIN_MIN     6
#define KRF_MARGIN_MAX     30
#define KRF_MARGIN_STEP    2
#define KRF_ABS_MIN_DBM    (-100.0f)
#define KRF_LOCK_FLOOR_DEF (-95.0f)

/* RAW capture: a ring of recent pulses (microseconds, positive = high). */
#define KRF_RING_SIZE      4096
#define KRF_RAW_MIN_PULSES 24
#define KRF_BURST_GAP_MS   280

/* Infrared capture. */
#define KRF_IR_RAW_MAX 512
#define KRF_IR_RAW_MIN 8

typedef enum {
    KrfFormatSubGhz,
    KrfFormatInfrared,
    KrfFormatNfc,
    KrfFormatCount,
} KrfFormat;

typedef enum {
    KrfModeScan,
    KrfModeLocked,
    KrfModeCaptured,
} KrfMode;

typedef enum {
    KrfBandAll,
    KrfBand315,
    KrfBand433,
    KrfBand868,
    KrfBand915,
    KrfBandCount,
} KrfBand;

typedef enum {
    KrfPresetAm650,
    KrfPresetAm270,
    KrfPresetFm238,
    KrfPresetFm476,
    KrfPresetCount,
} KrfPreset;

/* Auto decodes with every protocol and falls back to RAW for unknown bursts.
 * Raw skips the decoders and always keeps the RAW pulses. */
typedef enum {
    KrfCaptureAuto,
    KrfCaptureRaw,
} KrfCaptureMode;

typedef enum {
    KrfActionEmulate,
    KrfActionSave,
    KrfActionScanAgain,
    KrfActionCount,
} KrfAction;

/* What the sonic thread should play. Written by the main thread only. */
typedef struct {
    FuriThread* thread;
    volatile bool quit;
    volatile bool enabled;
    /* Warble strength 0..1000, or -1 for silence. */
    volatile int32_t level;
    /* Incremented to request a three-step lock chime. */
    volatile uint32_t chime_request;
    /* Tick until which a full-strength warble burst plays. */
    volatile uint32_t burst_until;
} KrfSonic;

typedef struct {
    /* Services */
    Gui* gui;
    ViewPort* view_port;
    FuriMessageQueue* queue;
    NotificationApp* notifications;
    FuriMutex* mutex; /* Guards every field below that the draw or worker threads touch. */

    /* Sub-GHz radio */
    const SubGhzDevice* device;
    SubGhzSetting* setting;
    SubGhzEnvironment* environment;
    SubGhzReceiver* receiver;
    SubGhzWorker* worker;
    SubGhzTransmitter* transmitter;
    SubGhzRadioPreset radio_preset;
    FuriThread* scan_thread;
    volatile bool scan_running;
    bool rx_running;
    bool tx_running;
    uint32_t tx_started;

    /* Shared state */
    KrfFormat format;
    KrfMode mode;
    KrfBand band;
    int32_t margin_db;
    bool sonic_on;

    /* Sub-GHz scan. floor[] belongs to the scan thread while it runs. */
    float floor[KRF_MAX_FREQS];
    uint32_t sweeps;
    float spark[KRF_SPARK_BARS]; /* Strongest rise above the floor per sweep, dB. */
    uint8_t spark_head;
    uint8_t hit_streak;
    bool has_peak;
    uint32_t peak_freq;
    float peak_rssi;
    uint32_t last_hit;

    /* Sub-GHz locked */
    uint32_t lock_freq;
    KrfPreset preset;
    KrfCaptureMode capture_mode;
    float rx_rssi;
    float lock_floor;
    uint8_t settle; /* Ticks left in which the floor learns and nothing triggers. */
    bool burst;
    uint32_t burst_start;
    uint32_t burst_last;
    bool captured;
    uint32_t captured_at;

    /* RAW pulse ring, written by the SubGhzWorker thread while RX runs and
     * read by the main thread only after RX stops. */
    int16_t* ring;
    volatile uint32_t ring_count;
    bool ring_level;

    /* Captured, either format */
    KrfFormat capture_format;
    FlipperFormat* capture_fff;
    FuriString* capture_text;
    const SubGhzProtocol* capture_protocol;
    bool capture_raw;
    int32_t* raw_data;
    size_t raw_count;
    volatile size_t raw_tx_index;
    volatile uint8_t raw_tx_repeat;
    bool tx_allowed;
    char protocol_name[24];
    char detail[KRF_DETAIL_LINES][KRF_DETAIL_LEN];
    uint32_t capture_bits;
    KrfAction action;
    char notice[KRF_NOTICE_LEN];
    uint32_t notice_at;
    bool notice_sticky;

    /* Infrared */
    InfraredWorker* ir_worker;
    bool ir_running;
    bool ir_busy;
    bool ir_pending; /* The worker caught a signal the main thread has not opened. */
    bool ir_is_raw;
    InfraredMessage ir_message;
    uint32_t ir_timings[KRF_IR_RAW_MAX];
    size_t ir_count;

    /* NFC / RFID field probe */
    FuriThread* field_thread;
    volatile bool field_running;
    bool nfc_ready;
    bool nfc_field;
    bool rfid_field;
    bool field_any;
    uint32_t field_hits;
    uint32_t field_seen;

    uint32_t frame;
    KrfSonic sonic;
} KineticRf;

/* Sub-GHz radio (kinetic_rf_radio.c). Call these from the main thread only and
 * never while holding app->mutex: stopping a worker joins its thread. */
bool kinetic_rf_radio_alloc(KineticRf* app);
void kinetic_rf_radio_free(KineticRf* app);
void kinetic_rf_scan_start(KineticRf* app);
void kinetic_rf_scan_stop(KineticRf* app);
void kinetic_rf_rx_start(KineticRf* app);
void kinetic_rf_rx_stop(KineticRf* app);
float kinetic_rf_rx_rssi(KineticRf* app);
bool kinetic_rf_frequency_valid(KineticRf* app, uint32_t frequency);
/* True when the radio supports `frequency` and the region allows TX on it. */
bool kinetic_rf_tx_allowed(KineticRf* app, uint32_t frequency);
/* Noise floor learned by the scan for `frequency`, or KRF_LOCK_FLOOR_DEF. */
float kinetic_rf_floor_for(KineticRf* app, uint32_t frequency);
/* Default frequency to lock on in a band when no peak is latched. */
uint32_t kinetic_rf_band_default(KrfBand band);
/* Stops RX and keeps the pulses heard between `start` and `last` (ticks) as a
 * RAW capture. Returns false, with RX stopped, when too few pulses remain. */
bool kinetic_rf_raw_extract(KineticRf* app, uint32_t start, uint32_t last, uint32_t now);
/* Frees the RAW pulses kept by the last capture. TX must be stopped. */
void kinetic_rf_raw_release(KineticRf* app);
/* Returns NULL on success or a short notice explaining why nothing was sent. */
const char* kinetic_rf_tx_start(KineticRf* app);
bool kinetic_rf_tx_done(KineticRf* app);
void kinetic_rf_tx_stop(KineticRf* app);
/* Writes the capture to /ext/subghz/kinetic_NNNN.sub. Returns true when saved. */
bool kinetic_rf_save(KineticRf* app);
const char* kinetic_rf_preset_label(KrfPreset preset);
const char* kinetic_rf_band_label(KrfBand band);
float kinetic_rf_sanitize_rssi(float rssi);

/* Infrared (kinetic_rf_ir.c). Main thread only, never holding app->mutex. */
void kinetic_rf_ir_start(KineticRf* app);
void kinetic_rf_ir_stop(KineticRf* app);
void kinetic_rf_ir_free(KineticRf* app);
/* Returns NULL on success or a short notice. Blocks while the signal plays. */
const char* kinetic_rf_ir_send(KineticRf* app);
/* Writes the capture to /ext/infrared/kinetic_NNNN.ir. Returns true when saved. */
bool kinetic_rf_ir_save(KineticRf* app);

/* NFC / RFID field probe (kinetic_rf_field.c). Main thread only. */
void kinetic_rf_field_start(KineticRf* app);
void kinetic_rf_field_stop(KineticRf* app);
void kinetic_rf_field_free(KineticRf* app);

/* Sonic screwdriver audio (kinetic_rf_sonic.c). */
void kinetic_rf_sonic_start(KrfSonic* sonic);
void kinetic_rf_sonic_stop(KrfSonic* sonic);
void kinetic_rf_sonic_chime(KrfSonic* sonic);
void kinetic_rf_sonic_burst(KrfSonic* sonic, uint32_t ms);

/* Shared storage helper: finds the next free <dir>/kinetic_NNNN<ext>.
 * Returns false when the folder cannot be made or every slot is taken. */
bool kinetic_rf_next_path(
    Storage* storage,
    const char* dir,
    const char* ext,
    char* out,
    size_t size);

/* Drawing (kinetic_rf_draw.c). Called with app->mutex held. */
void kinetic_rf_draw(Canvas* canvas, KineticRf* app);
