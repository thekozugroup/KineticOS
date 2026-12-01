#include "../findmyflipper.h"

void findmyflipper_scene_pair_on_enter(void* context) {
    FindMyFlipper* app = context;

    fmf_pair_view_reset(app->pair_view, fmf_hal_identity_present());
    view_dispatcher_switch_to_view(app->view_dispatcher, FindMyFlipperViewPair);
}

bool findmyflipper_scene_pair_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}

void findmyflipper_scene_pair_on_exit(void* context) {
    UNUSED(context);
}
