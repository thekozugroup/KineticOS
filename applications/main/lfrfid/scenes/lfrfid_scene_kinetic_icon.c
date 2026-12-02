#include "../lfrfid_i.h"

// KineticOS portrait Icon picker for a saved tag: Left/Right browse, OK saves, Back cancels.

static void lfrfid_scene_kinetic_icon_update(LfRfid* app) {
    LfRfidKineticStatus* status = app->kinetic_status;

    snprintf(
        app->text_store,
        LFRFID_TEXT_STORE_SIZE,
        "%u/%u",
        (unsigned)app->kinetic_icon + 1,
        (unsigned)LfRfidKineticIconCount);
    lfrfid_kinetic_status_set_tag_icon(status, app->kinetic_icon);
    lfrfid_kinetic_status_set_title(status, lfrfid_kinetic_icon_get_name(app->kinetic_icon));
    lfrfid_kinetic_status_set_footer(
        status, app->text_store, &I_KineticActionConfirm_12x12, &I_KineticActionBack_12x12);
}

void lfrfid_scene_kinetic_icon_on_enter(void* context) {
    LfRfid* app = context;
    LfRfidKineticStatus* status = app->kinetic_status;

    // Remember the current icon so Back can undo the browsing
    scene_manager_set_scene_state(app->scene_manager, LfRfidSceneKineticIcon, app->kinetic_icon);

    lfrfid_kinetic_status_reset(status);
    lfrfid_kinetic_status_set_header(status, "Icon");
    lfrfid_kinetic_status_set_glyph(status, LfRfidKineticGlyphTag);
    lfrfid_kinetic_status_set_title_arrows(status, true);
    lfrfid_kinetic_status_set_body(status, furi_string_get_cstr(app->file_name));
    lfrfid_kinetic_status_set_hint(status, "< > Icon");
    lfrfid_scene_kinetic_icon_update(app);
    lfrfid_kinetic_status_set_callback(status, lfrfid_kinetic_status_callback, app);

    view_dispatcher_switch_to_view(app->view_dispatcher, LfRfidViewKineticStatus);
}

bool lfrfid_scene_kinetic_icon_on_event(void* context, SceneManagerEvent event) {
    LfRfid* app = context;
    SceneManager* scene_manager = app->scene_manager;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == LfRfidEventKineticPrev || event.event == LfRfidEventKineticNext) {
            app->kinetic_icon = lfrfid_kinetic_icon_cycle(
                app->kinetic_icon, event.event == LfRfidEventKineticNext ? 1 : -1);
            lfrfid_scene_kinetic_icon_update(app);
            consumed = true;
        } else if(event.event == LfRfidEventKineticOk) {
            if(!furi_string_empty(app->file_name)) {
                lfrfid_kinetic_icon_store(
                    app->storage, furi_string_get_cstr(app->file_name), app->kinetic_icon);
            }
            scene_manager_previous_scene(scene_manager);
            consumed = true;
        }
    } else if(event.type == SceneManagerEventTypeBack) {
        // Cancel: restore the icon the tag had before browsing
        app->kinetic_icon = (LfRfidKineticIcon)scene_manager_get_scene_state(
            scene_manager, LfRfidSceneKineticIcon);
    }

    return consumed;
}

void lfrfid_scene_kinetic_icon_on_exit(void* context) {
    LfRfid* app = context;
    lfrfid_kinetic_status_reset(app->kinetic_status);
}
