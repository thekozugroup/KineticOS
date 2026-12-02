// SPDX-License-Identifier: GPL-3.0-only
// KineticOS Signal Lock: portrait Sub-GHz scanner, decoder, saver and emulator.
// Clean-room implementation.
#pragma once

#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>

#include <lib/flipper_format/flipper_format.h>
#include <lib/subghz/devices/cc1101_int/cc1101_int_interconnect.h>
#include <lib/subghz/devices/devices.h>
#include <lib/subghz/environment.h>
#include <lib/subghz/receiver.h>
#include <lib/subghz/subghz_protocol_registry.h>
#include <lib/subghz/subghz_setting.h>
#include <lib/subghz/subghz_worker.h>
#include <lib/subghz/transmitter.h>

#define KRF_SPARK_BARS      24
#define KRF_RSSI_FLOOR      (-127.0f)
#define KRF_THRESHOLD_MIN   (-100)
#define KRF_THRESHOLD_MAX   (-50)
#define KRF_THRESHOLD_STEP  5
#define KRF_THRESHOLD_DEF   (-85)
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
} KrfSonic;

typedef struct {
    /* Services */
    Gui* gui;
    ViewPort* view_port;
    FuriMessageQueue* queue;
    NotificationApp* notifications;
    FuriMutex* mutex; /* Guards every field below that the draw or worker threads touch. */

    /* Radio */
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
    KrfMode mode;
    int32_t threshold_dbm;
    KrfBand band;
    bool sonic_on;

    /* Scan */
    float spark[KRF_SPARK_BARS];
    uint8_t spark_head;
    float sweep_rssi;
    uint32_t sweep_freq;
    bool has_peak;
    uint32_t peak_freq;
    float peak_rssi;
    uint32_t last_hit;

    /* Locked */
    uint32_t lock_freq;
    KrfPreset preset;
    float rx_rssi;
    bool captured;
    uint32_t captured_at;

    /* Captured */
    FlipperFormat* capture_fff;
    FuriString* capture_text;
    const SubGhzProtocol* capture_protocol;
    char protocol_name[24];
    char detail[KRF_DETAIL_LINES][KRF_DETAIL_LEN];
    uint32_t capture_bits;
    KrfAction action;
    char notice[KRF_NOTICE_LEN];
    uint32_t notice_at;
    bool notice_sticky;

    uint32_t frame;
    KrfSonic sonic;
} KineticRf;

/* Radio (kinetic_rf_radio.c). Call these from the main thread only and never
 * while holding app->mutex: stopping a worker joins its thread. */
bool kinetic_rf_radio_alloc(KineticRf* app);
void kinetic_rf_radio_free(KineticRf* app);
void kinetic_rf_scan_start(KineticRf* app);
void kinetic_rf_scan_stop(KineticRf* app);
void kinetic_rf_rx_start(KineticRf* app);
void kinetic_rf_rx_stop(KineticRf* app);
float kinetic_rf_rx_rssi(KineticRf* app);
bool kinetic_rf_frequency_valid(KineticRf* app, uint32_t frequency);
/* Returns NULL on success or a short notice explaining why nothing was sent. */
const char* kinetic_rf_tx_start(KineticRf* app);
bool kinetic_rf_tx_done(KineticRf* app);
void kinetic_rf_tx_stop(KineticRf* app);
/* Writes the capture to /ext/subghz/kinetic_NNNN.sub. Returns true when saved. */
bool kinetic_rf_save(KineticRf* app);
const char* kinetic_rf_preset_label(KrfPreset preset);
const char* kinetic_rf_band_label(KrfBand band);
float kinetic_rf_sanitize_rssi(float rssi);

/* Sonic screwdriver audio (kinetic_rf_sonic.c). */
void kinetic_rf_sonic_start(KrfSonic* sonic);
void kinetic_rf_sonic_stop(KrfSonic* sonic);
void kinetic_rf_sonic_chime(KrfSonic* sonic);

/* Drawing (kinetic_rf_draw.c). Called with app->mutex held. */
void kinetic_rf_draw(Canvas* canvas, KineticRf* app);
