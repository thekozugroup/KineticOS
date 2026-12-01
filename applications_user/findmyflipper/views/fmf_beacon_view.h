#pragma once

#include "fmf_ui.h"
#include "../findmyflipper_hal.h"

typedef struct FmfBeaconView FmfBeaconView;

FmfBeaconView* fmf_beacon_view_alloc(void);
void fmf_beacon_view_free(FmfBeaconView* instance);
View* fmf_beacon_view_get_view(FmfBeaconView* instance);

/**
 * @param cursor      row to highlight
 * @param active      mode the radio is really in, from the HAL
 * @param has_identity whether owner keys are stored
 * @param last_status result of the last mode request
 */
void fmf_beacon_view_set_state(
    FmfBeaconView* instance,
    FmfBeaconMode cursor,
    FmfBeaconMode active,
    bool has_identity,
    FmfHalStatus last_status);
FmfBeaconMode fmf_beacon_view_get_cursor(FmfBeaconView* instance);

/** OK sends FindMyFlipperEventBeaconApply. */
void fmf_beacon_view_set_callback(
    FmfBeaconView* instance,
    FmfViewCallback callback,
    void* context);
