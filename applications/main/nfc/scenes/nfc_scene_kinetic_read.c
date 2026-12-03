#include "../nfc_app_i.h"
#include <dolphin/dolphin.h>

// Portrait reader opened from the KineticOS NFC hub's Read row.
// It scans on entry and hands the card to the stock Read flow (NfcSceneRead), which keeps
// the same poller but draws a portrait "Reading" screen in KineticOS mode and ends at the
// portrait Card Found menu. It draws on NfcViewKineticStatus, so the shared nfc->widget
// keeps its own context and input callback for the stock scenes.
//
// Every scan starts from a clean device: a card opened from Saved earlier in the session
// must not leave its name, path or data behind. A stale name made the next Save rename
// (delete) that saved card, and Emulate showed the old name for the new card.

static void nfc_scene_kinetic_read_scan_callback(NfcScannerEvent event, void* context) {
    NfcApp* nfc = context;
    if(event.type == NfcScannerEventTypeDetected &&
       nfc_detected_protocols_get_num(nfc->detected_protocols) == 0) {
        nfc_detected_protocols_set(
            nfc->detected_protocols, event.data.protocols, event.data.protocol_num);
        view_dispatcher_send_custom_event(nfc->view_dispatcher, NfcCustomEventWorkerExit);
    }
}

static void nfc_scene_kinetic_read_stop_scan(NfcApp* nfc) {
    if(nfc->scanner) {
        nfc_scanner_stop(nfc->scanner);
        nfc_scanner_free(nfc->scanner);
        nfc->scanner = NULL;
        nfc_blink_stop(nfc);
    }
}

void nfc_scene_kinetic_read_on_enter(void* context) {
    NfcApp* nfc = context;

    nfc_show_loading_popup(nfc, true);
    nfc_supported_cards_load_cache(nfc->nfc_supported_cards);
    nfc_show_loading_popup(nfc, false);

    // Forget any card loaded earlier (saved, emulated or read) before scanning again.
    furi_string_reset(nfc->file_name);
    furi_string_set(nfc->file_path, NFC_APP_FOLDER);
    nfc_device_clear(nfc->nfc_device);
    nfc_detected_protocols_reset(nfc->detected_protocols);

    KineticStatus* status = nfc->kinetic_status;
    kinetic_status_reset(status);
    kinetic_status_set_title(status, "Read");
    kinetic_status_set_icon(status, &I_KineticTagCard_24x24);
    kinetic_status_set_detail(status, "Hold a card to\nKinetic's back");
    kinetic_status_set_animation(status, KineticStatusAnimationPulse);
    kinetic_status_set_footer(status, NULL, &I_KineticActionCancel_12x12);
    view_dispatcher_switch_to_view(nfc->view_dispatcher, NfcViewKineticStatus);

    nfc->scanner = nfc_scanner_alloc(nfc->nfc);
    nfc_scanner_start(nfc->scanner, nfc_scene_kinetic_read_scan_callback, nfc);
    nfc_blink_detect_start(nfc);
}

bool nfc_scene_kinetic_read_on_event(void* context, SceneManagerEvent event) {
    NfcApp* nfc = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == NfcCustomEventWorkerExit) {
            nfc_scene_kinetic_read_stop_scan(nfc);
            dolphin_deed(DolphinDeedNfcRead);
            // Hub Unlock path: after the card menu opens, hop straight into Unlock.
            nfc->kinetic_unlock_pending = nfc->kinetic_unlock_after_read;
            nfc->kinetic_unlock_after_read = false;
            // Same hand-off as stock Detect: the full read ends at ReadSuccess.
            if(nfc_detected_protocols_get_num(nfc->detected_protocols) > 1) {
                notification_message(nfc->notifications, &sequence_single_vibro);
                scene_manager_next_scene(nfc->scene_manager, NfcSceneSelectProtocol);
            } else {
                scene_manager_next_scene(nfc->scene_manager, NfcSceneRead);
            }
            consumed = true;
        }
    }

    return consumed;
}

void nfc_scene_kinetic_read_on_exit(void* context) {
    NfcApp* nfc = context;
    nfc_scene_kinetic_read_stop_scan(nfc);
    // Stops the pulse; nfc->widget was never touched.
    kinetic_status_reset(nfc->kinetic_status);
}
