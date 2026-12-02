#include "../lfrfid_i.h"
#include <dolphin/dolphin.h>

// KineticOS portrait RFID hub. Back from here exits the app to the Home Screen.

typedef enum {
    LfRfidKineticHubIndexRead,
    LfRfidKineticHubIndexSaved,
    LfRfidKineticHubIndexEmulate,
    LfRfidKineticHubIndexWrite,
    LfRfidKineticHubIndexAdd,
} LfRfidKineticHubIndex;

static void lfrfid_scene_kinetic_hub_callback(void* context, uint32_t index) {
    LfRfid* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, index);
}

void lfrfid_scene_kinetic_hub_on_enter(void* context) {
    LfRfid* app = context;
    LfRfidKineticList* list = app->kinetic_list;

    lfrfid_kinetic_list_reset(list);
    lfrfid_kinetic_list_set_header(list, "RFID");
    lfrfid_kinetic_list_add_item(list, "Read");
    lfrfid_kinetic_list_add_item(list, "Saved");
    lfrfid_kinetic_list_add_item(list, "Emulate");
    lfrfid_kinetic_list_add_item(list, "Write");
    lfrfid_kinetic_list_add_item(list, "Add");
    lfrfid_kinetic_list_set_selected(
        list, scene_manager_get_scene_state(app->scene_manager, LfRfidSceneKineticHub));
    lfrfid_kinetic_list_set_callback(list, lfrfid_scene_kinetic_hub_callback, app);

    // Clear the key, as the stock Start menu does
    furi_string_reset(app->file_name);
    app->protocol_id = PROTOCOL_NO;
    app->kinetic_icon = LfRfidKineticIconCard;
    app->read_type = LFRFIDWorkerReadTypeAuto;

    view_dispatcher_switch_to_view(app->view_dispatcher, LfRfidViewKineticList);
}

bool lfrfid_scene_kinetic_hub_on_event(void* context, SceneManagerEvent event) {
    LfRfid* app = context;
    SceneManager* scene_manager = app->scene_manager;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom && event.event <= LfRfidKineticHubIndexAdd) {
        consumed = true;
        scene_manager_set_scene_state(scene_manager, LfRfidSceneKineticHub, event.event);

        if(event.event == LfRfidKineticHubIndexRead) {
            scene_manager_next_scene(scene_manager, LfRfidSceneRead);
            dolphin_deed(DolphinDeedRfidRead);
        } else if(
            event.event == LfRfidKineticHubIndexSaved ||
            event.event == LfRfidKineticHubIndexEmulate ||
            event.event == LfRfidKineticHubIndexWrite) {
            if(event.event == LfRfidKineticHubIndexEmulate) {
                app->kinetic_saved_mode = LfRfidKineticSavedModeEmulate;
            } else if(event.event == LfRfidKineticHubIndexWrite) {
                app->kinetic_saved_mode = LfRfidKineticSavedModeWrite;
            } else {
                app->kinetic_saved_mode = LfRfidKineticSavedModeBrowse;
            }
            scene_manager_set_scene_state(scene_manager, LfRfidSceneKineticSaved, 0);
            scene_manager_next_scene(scene_manager, LfRfidSceneKineticSaved);
        } else {
            scene_manager_next_scene(scene_manager, LfRfidSceneSaveType);
        }
    }

    return consumed;
}

void lfrfid_scene_kinetic_hub_on_exit(void* context) {
    LfRfid* app = context;
    lfrfid_kinetic_list_set_callback(app->kinetic_list, NULL, NULL);
}
