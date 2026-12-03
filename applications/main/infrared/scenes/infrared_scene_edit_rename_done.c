#include "../infrared_app_i.h"
#include "common/infrared_scene_kinetic_done.h"

void infrared_scene_edit_rename_done_on_enter(void* context) {
    InfraredApp* infrared = context;
    const InfraredAppState* app_state = &infrared->app_state;

    const char* name = NULL;
    if(app_state->edit_target == InfraredEditTargetButton) {
        name = infrared_remote_get_signal_name(infrared->remote, app_state->current_button_index);
    } else {
        name = infrared_remote_get_name(infrared->remote);
    }

    infrared_scene_kinetic_show_done(infrared, "Renamed", name);
}

bool infrared_scene_edit_rename_done_on_event(void* context, SceneManagerEvent event) {
    InfraredApp* infrared = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == InfraredCustomEventTypePopupClosed) {
            if(!scene_manager_search_and_switch_to_previous_scene(
                   infrared->scene_manager, InfraredSceneRemote)) {
                scene_manager_next_scene(infrared->scene_manager, InfraredSceneRemote);
            }
            consumed = true;
        }
    }

    return consumed;
}

void infrared_scene_edit_rename_done_on_exit(void* context) {
    InfraredApp* infrared = context;
    popup_reset(infrared->popup);
}
