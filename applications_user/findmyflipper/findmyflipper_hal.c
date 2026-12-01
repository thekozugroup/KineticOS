#include "findmyflipper_hal.h"

#include <string.h>

/*
 * STUB. Nothing in this file touches the radio.
 *
 * TODO(beacon): the SDK does export an advertising primitive,
 *   furi_hal_bt_extra_beacon_{set_config,set_data,start,stop}, which sends one
 *   31-byte legacy advertisement from a configurable address. A real
 *   implementation would derive the current rotating identifier from the
 *   stored owner keys, write it with set_data, and rotate on a timer.
 *   That needs: key storage, P-224 or SECP160R1 scalar multiplication bundled
 *   in the app (mbedtls ECP is not exported by SDK 88.2), and a clock that
 *   survives power loss.
 * TODO(saver): the extra beacon has no duty-cycle setting. Battery saver must
 *   start and stop it from a timer, which only runs while this app runs.
 * TODO(scan): stock firmware ships the BLE "light" coprocessor stack
 *   (COPRO_STACK_TYPE = "ble_light" in fbt_options.py), which is
 *   peripheral-only, and the SDK has no observer or scan API. Scanning is
 *   unsupported until KineticOS changes the radio stack.
 * TODO(identity): no pairing transport or key store exists yet.
 */

/* Sample rows so the 64 x 128 scanner layout can be reviewed. The UI labels
 * them DEMO. Set to 0 to see the empty state. */
#ifndef FMF_HAL_DEMO_SCAN
#define FMF_HAL_DEMO_SCAN 1
#endif

bool fmf_hal_identity_present(void) {
    return false;
}

FmfHalStatus fmf_hal_beacon_set_mode(FmfBeaconMode mode) {
    if(mode == FmfBeaconModeOff) return FmfHalStatusOk;
    if(!fmf_hal_identity_present()) return FmfHalStatusNoIdentity;
    return FmfHalStatusNotImplemented;
}

FmfBeaconMode fmf_hal_beacon_get_mode(void) {
    return FmfBeaconModeOff;
}

FmfHalStatus fmf_hal_scan_status(void) {
    return FmfHalStatusUnsupported;
}

bool fmf_hal_scan_is_demo(void) {
    return FMF_HAL_DEMO_SCAN != 0;
}

size_t fmf_hal_scan_get_results(FmfScanResult* out, size_t max) {
#if FMF_HAL_DEMO_SCAN
    static const FmfScanResult demo[] = {
        {.name = "Keys", .kind = FmfTagKindKinetic, .rssi_dbm = -52},
        {.name = "Backpack", .kind = FmfTagKindKinetic, .rssi_dbm = -67},
        {.name = "Bike", .kind = FmfTagKindApple, .rssi_dbm = -78},
        {.name = "Suitcase", .kind = FmfTagKindGoogle, .rssi_dbm = -86},
        {.name = "Camera", .kind = FmfTagKindKinetic, .rssi_dbm = -94},
    };
    size_t count = sizeof(demo) / sizeof(demo[0]);
    if(count > max) count = max;
    memcpy(out, demo, count * sizeof(demo[0]));
    return count;
#else
    (void)out;
    (void)max;
    return 0;
#endif
}
