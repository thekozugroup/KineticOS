#include "findmyflipper.h"

void findmyflipper_view_event(void* context, uint32_t event) {
    FindMyFlipper* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, event);
}

static bool findmyflipper_custom_event_callback(void* context, uint32_t event) {
    FindMyFlipper* app = context;
    return scene_manager_handle_custom_event(app->scene_manager, event);
}

static bool findmyflipper_back_event_callback(void* context) {
    FindMyFlipper* app = context;
    return scene_manager_handle_back_event(app->scene_manager);
}

static FindMyFlipper* findmyflipper_alloc(void) {
    FindMyFlipper* app = malloc(sizeof(FindMyFlipper));

    app->gui = furi_record_open(RECORD_GUI);
    app->scene_manager = scene_manager_alloc(&findmyflipper_scene_handlers, app);
    app->view_dispatcher = view_dispatcher_alloc();

    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_custom_event_callback(
        app->view_dispatcher, findmyflipper_custom_event_callback);
    view_dispatcher_set_navigation_event_callback(
        app->view_dispatcher, findmyflipper_back_event_callback);
    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);

    app->menu_view = fmf_menu_view_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, FindMyFlipperViewMenu, fmf_menu_view_get_view(app->menu_view));

    app->beacon_view = fmf_beacon_view_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, FindMyFlipperViewBeacon, fmf_beacon_view_get_view(app->beacon_view));

    app->scanner_view = fmf_scanner_view_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher,
        FindMyFlipperViewScanner,
        fmf_scanner_view_get_view(app->scanner_view));

    app->pair_view = fmf_pair_view_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, FindMyFlipperViewPair, fmf_pair_view_get_view(app->pair_view));

    app->widget = widget_alloc();
    view_set_orientation(widget_get_view(app->widget), ViewOrientationVertical);
    view_dispatcher_add_view(
        app->view_dispatcher, FindMyFlipperViewWidget, widget_get_view(app->widget));

    app->requested_mode = fmf_hal_beacon_get_mode();

    return app;
}

static void findmyflipper_free(FindMyFlipper* app) {
    view_dispatcher_remove_view(app->view_dispatcher, FindMyFlipperViewWidget);
    view_dispatcher_remove_view(app->view_dispatcher, FindMyFlipperViewPair);
    view_dispatcher_remove_view(app->view_dispatcher, FindMyFlipperViewScanner);
    view_dispatcher_remove_view(app->view_dispatcher, FindMyFlipperViewBeacon);
    view_dispatcher_remove_view(app->view_dispatcher, FindMyFlipperViewMenu);

    widget_free(app->widget);
    fmf_pair_view_free(app->pair_view);
    fmf_scanner_view_free(app->scanner_view);
    fmf_beacon_view_free(app->beacon_view);
    fmf_menu_view_free(app->menu_view);

    view_dispatcher_free(app->view_dispatcher);
    scene_manager_free(app->scene_manager);

    furi_record_close(RECORD_GUI);
    free(app);
}

int32_t findmyflipper_app(void* p) {
    UNUSED(p);

    FindMyFlipper* app = findmyflipper_alloc();
    scene_manager_next_scene(app->scene_manager, FindMyFlipperSceneMenu);
    view_dispatcher_run(app->view_dispatcher);
    findmyflipper_free(app);

    return 0;
}
