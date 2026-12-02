#include "../lfrfid_i.h"
#include <dolphin/dolphin.h>

// KineticOS portrait Tag Actions for a tag chosen in the Saved list.

typedef enum {
    LfRfidKineticTagMenuIndexEmulate,
    LfRfidKineticTagMenuIndexWrite,
    LfRfidKineticTagMenuIndexIcon,
    LfRfidKineticTagMenuIndexInfo,
    LfRfidKineticTagMenuIndexRename,
    LfRfidKineticTagMenuIndexDelete,
} LfRfidKineticTagMenuIndex;

static void lfrfid_scene_kinetic_tag_menu_callback(void* context, uint32_t index) {
    LfRfid* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, index);
}

void lfrfid_scene_kinetic_tag_menu_on_enter(void* context) {
    LfRfid* app = context;
    LfRfidKineticList* list = app->kinetic_list;

    lfrfid_kinetic_list_reset(list);
    lfrfid_kinetic_list_set_header(list, furi_string_get_cstr(app->file_name));
    lfrfid_kinetic_list_add_item(list, "Emulate");
    lfrfid_kinetic_list_add_item(list, "Write");
    lfrfid_kinetic_list_add_item(list, "Icon");
    lfrfid_kinetic_list_add_item(list, "Info");
    lfrfid_kinetic_list_add_item(list, "Rename");
    lfrfid_kinetic_list_add_item(list, "Delete");
    lfrfid_kinetic_list_set_selected(
        list, scene_manager_get_scene_state(app->scene_manager, LfRfidSceneKineticTagMenu));
    lfrfid_kinetic_list_set_callback(list, lfrfid_scene_kinetic_tag_menu_callback, app);

    view_dispatcher_switch_to_view(app->view_dispatcher, LfRfidViewKineticList);
}

bool lfrfid_scene_kinetic_tag_menu_on_event(void* context, SceneManagerEvent event) {
    LfRfid* app = context;
    SceneManager* scene_manager = app->scene_manager;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom &&
       event.event <= LfRfidKineticTagMenuIndexDelete) {
        consumed = true;
        scene_manager_set_scene_state(scene_manager, LfRfidSceneKineticTagMenu, event.event);

        if(event.event == LfRfidKineticTagMenuIndexEmulate) {
            scene_manager_next_scene(scene_manager, LfRfidSceneEmulate);
            dolphin_deed(DolphinDeedRfidEmulate);
        } else if(event.event == LfRfidKineticTagMenuIndexWrite) {
            scene_manager_next_scene(scene_manager, LfRfidSceneWrite);
        } else if(event.event == LfRfidKineticTagMenuIndexIcon) {
            scene_manager_next_scene(scene_manager, LfRfidSceneKineticIcon);
        } else if(event.event == LfRfidKineticTagMenuIndexInfo) {
            scene_manager_next_scene(scene_manager, LfRfidSceneSavedInfo);
        } else if(event.event == LfRfidKineticTagMenuIndexRename) {
            scene_manager_next_scene(scene_manager, LfRfidSceneSaveName);
        } else {
            scene_manager_next_scene(scene_manager, LfRfidSceneDeleteConfirm);
        }
    }

    return consumed;
}

void lfrfid_scene_kinetic_tag_menu_on_exit(void* context) {
    LfRfid* app = context;
    lfrfid_kinetic_list_set_callback(app->kinetic_list, NULL, NULL);
}
