#include "../lfrfid_i.h"

static void lfrfid_scene_emulate_kinetic_hint(LfRfid* app) {
    // "< Card >": Left and Right pick the tag's icon
    snprintf(
        app->text_store,
        LFRFID_TEXT_STORE_SIZE,
        "< %s >",
        lfrfid_kinetic_icon_get_name(app->kinetic_icon));
    lfrfid_kinetic_status_set_hint(app->kinetic_status, app->text_store);
}

static void lfrfid_scene_emulate_kinetic_setup(LfRfid* app) {
    LfRfidKineticStatus* status = app->kinetic_status;
    const bool unsaved = furi_string_empty(app->file_name);

    lfrfid_kinetic_status_reset(status);
    lfrfid_kinetic_status_set_header(status, "Emulate");
    lfrfid_kinetic_status_set_chip(status, "Active", true);
    lfrfid_kinetic_status_set_glyph(status, LfRfidKineticGlyphTag);
    lfrfid_kinetic_status_set_tag_icon(status, app->kinetic_icon);
    lfrfid_kinetic_status_set_ripples(status, true);
    lfrfid_kinetic_status_set_title(status, lfrfid_kinetic_tag_title(app));
    lfrfid_kinetic_status_set_body(
        status, unsaved ? "Unsaved" : protocol_dict_get_name(app->dict, app->protocol_id));
    lfrfid_scene_emulate_kinetic_hint(app);
    lfrfid_kinetic_status_set_footer(status, NULL, NULL, &I_KineticActionBack_12x12);
    lfrfid_kinetic_status_set_callback(status, lfrfid_kinetic_status_callback, app);

    view_dispatcher_switch_to_view(app->view_dispatcher, LfRfidViewKineticStatus);
}

void lfrfid_scene_emulate_on_enter(void* context) {
    LfRfid* app = context;

    if(app->kinetic_ui) {
        lfrfid_scene_emulate_kinetic_setup(app);
    } else {
        Widget* widget = app->widget;
        FuriString* display_text = furi_string_alloc_set("\e#Emulating\e#\n");

        if(furi_string_empty(app->file_name)) {
            furi_string_cat(display_text, "Unsaved\n");
            furi_string_cat(display_text, protocol_dict_get_name(app->dict, app->protocol_id));
        } else {
            furi_string_cat(display_text, app->file_name);
        }

        widget_add_icon_element(widget, 0, 0, &I_NFC_dolphin_emulation_51x64);
        widget_add_text_box_element(
            widget, 55, 16, 67, 48, AlignCenter, AlignTop, furi_string_get_cstr(display_text), true);

        furi_string_free(display_text);
        view_dispatcher_switch_to_view(app->view_dispatcher, LfRfidViewWidget);
    }

    lfrfid_worker_start_thread(app->lfworker);
    lfrfid_worker_emulate_start(app->lfworker, (LFRFIDProtocol)app->protocol_id);
    notification_message(app->notifications, &sequence_blink_start_magenta);
}

bool lfrfid_scene_emulate_on_event(void* context, SceneManagerEvent event) {
    LfRfid* app = context;
    bool consumed = false;

    if(app->kinetic_ui && event.type == SceneManagerEventTypeCustom) {
        if(event.event == LfRfidEventKineticPrev || event.event == LfRfidEventKineticNext) {
            // Live icon picker: change the icon and remember it for a saved tag right away
            app->kinetic_icon = lfrfid_kinetic_icon_cycle(
                app->kinetic_icon, event.event == LfRfidEventKineticNext ? 1 : -1);
            lfrfid_kinetic_status_set_tag_icon(app->kinetic_status, app->kinetic_icon);
            lfrfid_scene_emulate_kinetic_hint(app);
            if(!furi_string_empty(app->file_name)) {
                lfrfid_kinetic_icon_store(
                    app->storage, furi_string_get_cstr(app->file_name), app->kinetic_icon);
            }
            consumed = true;
        } else if(event.event == LfRfidEventKineticOk) {
            consumed = true; // OK does nothing while emulating
        }
    }

    return consumed;
}

void lfrfid_scene_emulate_on_exit(void* context) {
    LfRfid* app = context;
    notification_message(app->notifications, &sequence_blink_stop);
    widget_reset(app->widget);
    lfrfid_kinetic_status_reset(app->kinetic_status);
    lfrfid_worker_stop(app->lfworker);
    lfrfid_worker_stop_thread(app->lfworker);
}
