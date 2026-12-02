#include "../lfrfid_i.h"

static void lfrfid_write_callback(LFRFIDWorkerWriteResult result, void* context) {
    LfRfid* app = context;
    uint32_t event = 0;

    if(result == LFRFIDWorkerWriteOK) {
        event = LfRfidEventWriteOK;
    } else if(result == LFRFIDWorkerWriteProtocolCannotBeWritten) {
        event = LfRfidEventWriteProtocolCannotBeWritten;
    } else if(result == LFRFIDWorkerWriteFobCannotBeWritten) {
        event = LfRfidEventWriteFobCannotBeWritten;
    } else if(result == LFRFIDWorkerWriteTooLongToWrite) {
        event = LfRfidEventWriteTooLongToWrite;
    }

    view_dispatcher_send_custom_event(app->view_dispatcher, event);
}

static void lfrfid_scene_write_stock_setup(LfRfid* app, Popup* popup) {
    popup_set_icon(popup, 0, 8, &I_NFC_manual_60x50);
    popup_set_header(popup, "Writing", 94, 16, AlignCenter, AlignTop);

    if(!furi_string_empty(app->file_name)) {
        popup_set_text(popup, furi_string_get_cstr(app->file_name), 94, 29, AlignCenter, AlignTop);
    } else {
        snprintf(
            app->text_store,
            LFRFID_TEXT_STORE_SIZE,
            "Unsaved\n%s",
            protocol_dict_get_name(app->dict, app->protocol_id));
        popup_set_text(popup, app->text_store, 94, 29, AlignCenter, AlignTop);
    }

    view_dispatcher_switch_to_view(app->view_dispatcher, LfRfidViewPopup);
}

static void lfrfid_scene_write_kinetic_setup(LfRfid* app) {
    LfRfidKineticStatus* status = app->kinetic_status;

    lfrfid_kinetic_status_reset(status);
    lfrfid_kinetic_status_set_header(status, "Write");
    lfrfid_kinetic_status_set_chip(status, "Writing", true);
    lfrfid_kinetic_status_set_glyph(status, LfRfidKineticGlyphTag);
    lfrfid_kinetic_status_set_tag_icon(status, app->kinetic_icon);
    lfrfid_kinetic_status_set_ripples(status, true);
    lfrfid_kinetic_status_set_title(status, lfrfid_kinetic_tag_title(app));
    lfrfid_kinetic_status_set_body(status, "Hold blank\ntag to back");
    lfrfid_kinetic_status_set_footer(status, NULL, NULL, &I_KineticActionCancel_12x12);
    lfrfid_kinetic_status_set_callback(status, lfrfid_kinetic_status_callback, app);

    view_dispatcher_switch_to_view(app->view_dispatcher, LfRfidViewKineticStatus);
}

static void lfrfid_scene_write_kinetic_error(LfRfid* app, bool blocked) {
    LfRfidKineticStatus* status = app->kinetic_status;

    lfrfid_kinetic_status_set_chip(status, blocked ? "Blocked" : "Retry", false);
    lfrfid_kinetic_status_set_ripples(status, false);
    lfrfid_kinetic_status_set_glyph(status, LfRfidKineticGlyphWarning);
    lfrfid_kinetic_status_set_body(
        status, blocked ? "Can't write\nthis type" : "Use a blank\nT5577 tag");
}

void lfrfid_scene_write_on_enter(void* context) {
    LfRfid* app = context;
    Popup* popup = app->popup;

    if(app->kinetic_ui) {
        lfrfid_scene_write_kinetic_setup(app);
    } else {
        lfrfid_scene_write_stock_setup(app, popup);
    }

    size_t size = protocol_dict_get_data_size(app->dict, app->protocol_id);
    protocol_dict_get_data(app->dict, app->protocol_id, app->old_key_data, size);

    lfrfid_worker_start_thread(app->lfworker);
    lfrfid_worker_write_start(
        app->lfworker, (LFRFIDProtocol)app->protocol_id, lfrfid_write_callback, app);
    notification_message(app->notifications, &sequence_blink_start_magenta);
}

bool lfrfid_scene_write_on_event(void* context, SceneManagerEvent event) {
    LfRfid* app = context;
    Popup* popup = app->popup;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == LfRfidEventWriteOK) {
            notification_message(app->notifications, &sequence_success);
            scene_manager_next_scene(app->scene_manager, LfRfidSceneWriteSuccess);
            consumed = true;
        } else if(event.event == LfRfidEventWriteProtocolCannotBeWritten && app->kinetic_ui) {
            lfrfid_scene_write_kinetic_error(app, true);
            notification_message(app->notifications, &sequence_blink_start_red);
            consumed = true;
        } else if(
            ((event.event == LfRfidEventWriteFobCannotBeWritten) ||
             (event.event == LfRfidEventWriteTooLongToWrite)) &&
            app->kinetic_ui) {
            lfrfid_scene_write_kinetic_error(app, false);
            notification_message(app->notifications, &sequence_blink_start_yellow);
            consumed = true;
        } else if(event.event == LfRfidEventWriteProtocolCannotBeWritten) {
            popup_set_icon(popup, 83, 22, &I_WarningDolphinFlip_45x42);
            popup_set_header(popup, "Error", 64, 3, AlignCenter, AlignTop);
            popup_set_text(popup, "This protocol\ncannot be written", 3, 17, AlignLeft, AlignTop);
            notification_message(app->notifications, &sequence_blink_start_red);
            consumed = true;
        } else if(
            (event.event == LfRfidEventWriteFobCannotBeWritten) ||
            (event.event == LfRfidEventWriteTooLongToWrite)) {
            popup_set_icon(popup, 83, 22, &I_WarningDolphinFlip_45x42);
            popup_set_header(popup, "Still Trying to Write...", 64, 0, AlignCenter, AlignTop);
            popup_set_text(
                popup,
                "Make sure this\n"
                "card is writable\n"
                "and not protected",
                0,
                13,
                AlignLeft,
                AlignTop);
            notification_message(app->notifications, &sequence_blink_start_yellow);
            consumed = true;
        }
    }

    return consumed;
}

void lfrfid_scene_write_on_exit(void* context) {
    LfRfid* app = context;
    notification_message(app->notifications, &sequence_blink_stop);
    popup_reset(app->popup);
    lfrfid_kinetic_status_reset(app->kinetic_status);
    lfrfid_worker_stop(app->lfworker);
    lfrfid_worker_stop_thread(app->lfworker);

    size_t size = protocol_dict_get_data_size(app->dict, app->protocol_id);
    protocol_dict_set_data(app->dict, app->protocol_id, app->old_key_data, size);
}
