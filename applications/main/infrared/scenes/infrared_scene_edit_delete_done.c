#include "../infrared_app_i.h"
#include "common/infrared_scene_kinetic_done.h"

void infrared_scene_edit_delete_done_on_enter(void* context) {
    InfraredApp* infrared = context;
    infrared_scene_kinetic_show_done(infrared, "Deleted", NULL);
}

bool infrared_scene_edit_delete_done_on_event(void* context, SceneManagerEvent event) {
    InfraredApp* infrared = context;
    SceneManager* scene_manager = infrared->scene_manager;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == InfraredCustomEventTypePopupClosed) {
            const InfraredEditTarget edit_target = infrared->app_state.edit_target;
            if(edit_target == InfraredEditTargetButton) {
                scene_manager_search_and_switch_to_previous_scene(
                    scene_manager, InfraredSceneRemote);
            } else if(edit_target == InfraredEditTargetRemote) {
                const uint32_t possible_scenes[] = {InfraredSceneStart, InfraredSceneRemoteList};
                if(!scene_manager_search_and_switch_to_previous_scene_one_of(
                       scene_manager, possible_scenes, COUNT_OF(possible_scenes))) {
                    view_dispatcher_stop(infrared->view_dispatcher);
                }
            } else {
                furi_crash();
            }
            consumed = true;
        }
    }

    return consumed;
}

void infrared_scene_edit_delete_done_on_exit(void* context) {
    InfraredApp* infrared = context;
    popup_reset(infrared->popup);
}
