#include "../findmyflipper.h"

static void findmyflipper_scene_scanner_refresh(FindMyFlipper* app) {
    FmfScanResult results[FMF_HAL_SCAN_MAX_RESULTS];
    size_t count = fmf_hal_scan_get_results(results, COUNT_OF(results));

    fmf_scanner_view_set_results(
        app->scanner_view, results, count, fmf_hal_scan_status(), fmf_hal_scan_is_demo());
}

void findmyflipper_scene_scanner_on_enter(void* context) {
    FindMyFlipper* app = context;

    fmf_scanner_view_set_callback(app->scanner_view, findmyflipper_view_event, app);
    findmyflipper_scene_scanner_refresh(app);

    view_dispatcher_switch_to_view(app->view_dispatcher, FindMyFlipperViewScanner);
}

bool findmyflipper_scene_scanner_on_event(void* context, SceneManagerEvent event) {
    FindMyFlipper* app = context;
    if(event.type != SceneManagerEventTypeCustom) return false;
    if(event.event != FindMyFlipperEventScanRefresh) return false;

    findmyflipper_scene_scanner_refresh(app);
    return true;
}

void findmyflipper_scene_scanner_on_exit(void* context) {
    UNUSED(context);
}
