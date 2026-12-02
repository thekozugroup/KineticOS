#include "../lfrfid_i.h"
#include <dolphin/dolphin.h>

static const NotificationSequence sequence_blink_set_yellow = {
    &message_blink_set_color_yellow,
    NULL,
};

static const NotificationSequence sequence_blink_set_green = {
    &message_blink_set_color_green,
    NULL,
};

static const NotificationSequence sequence_blink_set_cyan = {
    &message_blink_set_color_cyan,
    NULL,
};

static void
    lfrfid_read_callback(LFRFIDWorkerReadResult result, ProtocolId protocol, void* context) {
    LfRfid* app = context;
    uint32_t event = 0;

    if(result == LFRFIDWorkerReadSenseStart) {
        event = LfRfidEventReadSenseStart;
    } else if(result == LFRFIDWorkerReadSenseEnd) {
        event = LfRfidEventReadSenseEnd;
    } else if(result == LFRFIDWorkerReadSenseCardStart) {
        event = LfRfidEventReadSenseCardStart;
    } else if(result == LFRFIDWorkerReadSenseCardEnd) {
        event = LfRfidEventReadSenseCardEnd;
    } else if(result == LFRFIDWorkerReadDone) {
        event = LfRfidEventReadDone;
        app->protocol_id_next = protocol;
    } else if(result == LFRFIDWorkerReadStartASK) {
        event = LfRfidEventReadStartASK;
    } else if(result == LFRFIDWorkerReadStartPSK) {
        event = LfRfidEventReadStartPSK;
    } else {
        return;
    }

    view_dispatcher_send_custom_event(app->view_dispatcher, event);
}

void lfrfid_scene_read_on_enter(void* context) {
    LfRfid* app = context;

    // Start every read from a clean screen: the worker always begins with ASK in Auto mode
    if(app->read_type == LFRFIDWorkerReadTypePSKOnly) {
        lfrfid_view_read_set_read_mode(app->read_view, LfRfidReadPskOnly);
    } else if(app->read_type == LFRFIDWorkerReadTypeASKOnly) {
        lfrfid_view_read_set_read_mode(app->read_view, LfRfidReadAskOnly);
    } else {
        lfrfid_view_read_set_read_mode(app->read_view, LfRfidReadAsk);
    }
    lfrfid_view_read_set_sense(app->read_view, LfRfidReadSenseIdle, false);

    lfrfid_worker_start_thread(app->lfworker);
    lfrfid_worker_read_start(app->lfworker, app->read_type, lfrfid_read_callback, app);

    notification_message(app->notifications, &sequence_blink_start_cyan);

    view_dispatcher_switch_to_view(app->view_dispatcher, LfRfidViewRead);
}

bool lfrfid_scene_read_on_event(void* context, SceneManagerEvent event) {
    LfRfid* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        // Sense events only update the screen and LED; the worker keeps reading untouched
        if(event.event == LfRfidEventReadSenseStart) {
            lfrfid_view_read_set_sense(app->read_view, LfRfidReadSenseNear, true);
            notification_message(app->notifications, &sequence_blink_set_yellow);
            consumed = true;
        } else if(event.event == LfRfidEventReadSenseCardStart) {
            lfrfid_view_read_set_sense(app->read_view, LfRfidReadSenseCard, true);
            notification_message(app->notifications, &sequence_blink_set_green);
            consumed = true;
        } else if(
            (event.event == LfRfidEventReadSenseEnd) ||
            (event.event == LfRfidEventReadSenseCardEnd)) {
            lfrfid_view_read_set_sense(
                app->read_view,
                event.event == LfRfidEventReadSenseEnd ? LfRfidReadSenseNear : LfRfidReadSenseCard,
                false);
            notification_message(
                app->notifications,
                lfrfid_view_read_get_sense(app->read_view) == LfRfidReadSenseIdle ?
                    &sequence_blink_set_cyan :
                    &sequence_blink_set_yellow);
            consumed = true;
        } else if(event.event == LfRfidEventReadDone) {
            app->protocol_id = app->protocol_id_next;
            notification_message(app->notifications, &sequence_success);
            furi_string_reset(app->file_name);
            app->kinetic_icon = LfRfidKineticIconCard;
            scene_manager_set_scene_state(app->scene_manager, LfRfidSceneReadSuccess, 0);
            scene_manager_next_scene(app->scene_manager, LfRfidSceneReadSuccess);
            dolphin_deed(DolphinDeedRfidReadSuccess);
            consumed = true;
        } else if(event.event == LfRfidEventReadOpenSaved) {
            // KineticOS: OK opens the portrait Saved list (never the file browser)
            app->kinetic_saved_mode = LfRfidKineticSavedModeBrowse;
            scene_manager_set_scene_state(app->scene_manager, LfRfidSceneKineticSaved, 0);
            scene_manager_next_scene(app->scene_manager, LfRfidSceneKineticSaved);
            consumed = true;
        } else if(event.event == LfRfidEventReadStartPSK) {
            if(app->read_type == LFRFIDWorkerReadTypeAuto) {
                lfrfid_view_read_set_read_mode(app->read_view, LfRfidReadPsk);
            }
            consumed = true;
        } else if(event.event == LfRfidEventReadStartASK) {
            if(app->read_type == LFRFIDWorkerReadTypeAuto) {
                lfrfid_view_read_set_read_mode(app->read_view, LfRfidReadAsk);
            }
            consumed = true;
        }
    }

    return consumed;
}

void lfrfid_scene_read_on_exit(void* context) {
    LfRfid* app = context;
    lfrfid_view_read_set_sense(app->read_view, LfRfidReadSenseIdle, false);
    notification_message(app->notifications, &sequence_blink_stop);
    popup_reset(app->popup);
    lfrfid_worker_stop(app->lfworker);
    lfrfid_worker_stop_thread(app->lfworker);
}
