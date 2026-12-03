#include "../infrared_app_i.h"
#include "common/infrared_scene_kinetic_done.h"

void infrared_scene_learn_done_on_enter(void* context) {
    InfraredApp* infrared = context;

    infrared_scene_kinetic_show_done(
        infrared,
        infrared->app_state.is_learning_new_remote ? "Remote saved" : "Saved",
        infrared_remote_get_name(infrared->remote));
}

bool infrared_scene_learn_done_on_event(void* context, SceneManagerEvent event) {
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

void infrared_scene_learn_done_on_exit(void* context) {
    InfraredApp* infrared = context;
    infrared->app_state.is_learning_new_remote = false;
    popup_reset(infrared->popup);
}
