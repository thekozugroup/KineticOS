#include "../findmyflipper.h"

static void findmyflipper_scene_beacon_refresh(FindMyFlipper* app, FmfHalStatus status) {
    fmf_beacon_view_set_state(
        app->beacon_view,
        app->requested_mode,
        fmf_hal_beacon_get_mode(),
        fmf_hal_identity_present(),
        status);
}

void findmyflipper_scene_beacon_on_enter(void* context) {
    FindMyFlipper* app = context;

    fmf_beacon_view_set_callback(app->beacon_view, findmyflipper_view_event, app);
    findmyflipper_scene_beacon_refresh(app, FmfHalStatusOk);

    view_dispatcher_switch_to_view(app->view_dispatcher, FindMyFlipperViewBeacon);
}

bool findmyflipper_scene_beacon_on_event(void* context, SceneManagerEvent event) {
    FindMyFlipper* app = context;
    if(event.type != SceneManagerEventTypeCustom) return false;
    if(event.event != FindMyFlipperEventBeaconApply) return false;

    app->requested_mode = fmf_beacon_view_get_cursor(app->beacon_view);
    FmfHalStatus status = fmf_hal_beacon_set_mode(app->requested_mode);
    findmyflipper_scene_beacon_refresh(app, status);
    return true;
}

void findmyflipper_scene_beacon_on_exit(void* context) {
    UNUSED(context);
    /* TODO: battery saver needs a timer that outlives this scene. With the
     * stock extra beacon that timer only runs while the app is open. */
}
