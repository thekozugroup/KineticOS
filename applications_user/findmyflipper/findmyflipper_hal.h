#pragma once

/**
 * Radio boundary for Find My Flipper.
 *
 * The UI only talks to this interface. The implementation in
 * findmyflipper_hal.c is a stub: it starts no advertising and performs no
 * scanning. See documentation/FindMyFlipper.md for what the hardware and the
 * stock radio stack can support.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Planned advertising interval while the beacon is on. */
#define FMF_HAL_ADV_INTERVAL_MS (2000U)
/** Planned battery-saver duty cycle: one burst per period. */
#define FMF_HAL_SAVER_BURST_S   (10U)
#define FMF_HAL_SAVER_PERIOD_S  (600U)

#define FMF_HAL_SCAN_NAME_LEN    (10U)
#define FMF_HAL_SCAN_MAX_RESULTS (8U)

typedef enum {
    FmfBeaconModeOff = 0,
    FmfBeaconModeOn,
    FmfBeaconModeSaver,
    FmfBeaconModeCount,
} FmfBeaconMode;

typedef enum {
    FmfHalStatusOk = 0,
    /** No owner identity keys are stored. Pairing has not happened. */
    FmfHalStatusNoIdentity,
    /** The radio stack on this firmware cannot do this at all. */
    FmfHalStatusUnsupported,
    /** Supported by the hardware, not written yet. */
    FmfHalStatusNotImplemented,
} FmfHalStatus;

typedef enum {
    FmfTagKindUnknown = 0,
    FmfTagKindKinetic,
    FmfTagKindApple,
    FmfTagKindGoogle,
} FmfTagKind;

typedef struct {
    char name[FMF_HAL_SCAN_NAME_LEN + 1];
    FmfTagKind kind;
    int8_t rssi_dbm;
} FmfScanResult;

/** True once owner identity keys from pairing are stored on the device. */
bool fmf_hal_identity_present(void);

/** Request a beacon mode. Off always succeeds. */
FmfHalStatus fmf_hal_beacon_set_mode(FmfBeaconMode mode);

/** Mode the radio is really in. The stub always reports Off. */
FmfBeaconMode fmf_hal_beacon_get_mode(void);

/** Whether passive scanning is available. */
FmfHalStatus fmf_hal_scan_status(void);

/** True if fmf_hal_scan_get_results() returns built-in sample rows. */
bool fmf_hal_scan_is_demo(void);

/** Copy up to max results into out. Returns the number written. */
size_t fmf_hal_scan_get_results(FmfScanResult* out, size_t max);

#ifdef __cplusplus
}
#endif
