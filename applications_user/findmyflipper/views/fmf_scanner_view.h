#pragma once

#include "fmf_ui.h"
#include "../findmyflipper_hal.h"

typedef struct FmfScannerView FmfScannerView;

FmfScannerView* fmf_scanner_view_alloc(void);
void fmf_scanner_view_free(FmfScannerView* instance);
View* fmf_scanner_view_get_view(FmfScannerView* instance);

/** Results are copied. count is clamped to FMF_HAL_SCAN_MAX_RESULTS. */
void fmf_scanner_view_set_results(
    FmfScannerView* instance,
    const FmfScanResult* results,
    size_t count,
    FmfHalStatus scan_status,
    bool is_demo);

/** OK sends FindMyFlipperEventScanRefresh. */
void fmf_scanner_view_set_callback(
    FmfScannerView* instance,
    FmfViewCallback callback,
    void* context);
