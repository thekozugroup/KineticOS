#include "../findmyflipper.h"

static const char* const findmyflipper_menu_labels[] = {"Beacon", "Scanner", "Pair", "About"};

static const FindMyFlipperScene findmyflipper_menu_targets[] = {
    FindMyFlipperSceneBeacon,
    FindMyFlipperSceneScanner,
    FindMyFlipperScenePair,
    FindMyFlipperSceneAbout,
};

void findmyflipper_scene_menu_on_enter(void* context) {
    FindMyFlipper* app = context;

    fmf_menu_view_set_items(
        app->menu_view,
        "Find My Device",
        findmyflipper_menu_labels,
        COUNT_OF(findmyflipper_menu_labels));
    fmf_menu_view_set_callback(app->menu_view, findmyflipper_view_event, app);
    fmf_menu_view_set_selected(
        app->menu_view, scene_manager_get_scene_state(app->scene_manager, FindMyFlipperSceneMenu));

    view_dispatcher_switch_to_view(app->view_dispatcher, FindMyFlipperViewMenu);
}

bool findmyflipper_scene_menu_on_event(void* context, SceneManagerEvent event) {
    FindMyFlipper* app = context;
    if(event.type != SceneManagerEventTypeCustom) return false;
    if(event.event >= COUNT_OF(findmyflipper_menu_targets)) return false;

    scene_manager_set_scene_state(app->scene_manager, FindMyFlipperSceneMenu, event.event);
    scene_manager_next_scene(app->scene_manager, findmyflipper_menu_targets[event.event]);
    return true;
}

void findmyflipper_scene_menu_on_exit(void* context) {
    UNUSED(context);
}
