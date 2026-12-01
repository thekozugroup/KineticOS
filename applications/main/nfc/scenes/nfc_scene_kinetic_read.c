#include "../nfc_app_i.h"

static void nfc_scene_kinetic_read_scan_callback(NfcScannerEvent event, void* context) {
    NfcApp* nfc = context;
    if(event.type == NfcScannerEventTypeDetected &&
       nfc_detected_protocols_get_num(nfc->detected_protocols) == 0) {
        nfc_detected_protocols_set(
            nfc->detected_protocols, event.data.protocols, event.data.protocol_num);
        view_dispatcher_send_custom_event(nfc->view_dispatcher, NfcCustomEventWorkerExit);
    }
}

static void nfc_scene_kinetic_read_dialog_callback(DialogExResult result, void* context) {
    NfcApp* nfc = context;
    view_dispatcher_send_custom_event(nfc->view_dispatcher, result);
}

static void nfc_scene_kinetic_read_start_scan(NfcApp* nfc) {
    DialogEx* dialog = nfc->dialog_ex;
    dialog_ex_set_header(dialog, "Read NFC", 32, 12, AlignCenter, AlignTop);
    dialog_ex_set_icon(dialog, 20, 33, &I_KineticTagCard_24x24);
    dialog_ex_set_text(dialog, "Hold a tag to\nFlipper's back", 32, 68, AlignCenter, AlignTop);
    dialog_ex_set_center_button_text(dialog, NULL);

    nfc_detected_protocols_reset(nfc->detected_protocols);
    nfc->scanner = nfc_scanner_alloc(nfc->nfc);
    nfc_blink_detect_start(nfc);
    nfc_scanner_start(nfc->scanner, nfc_scene_kinetic_read_scan_callback, nfc);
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
    DialogEx* dialog = nfc->dialog_ex;
    view_set_orientation(dialog_ex_get_view(dialog), ViewOrientationVertical);
    dialog_ex_set_context(dialog, nfc);
    dialog_ex_set_result_callback(dialog, nfc_scene_kinetic_read_dialog_callback);
    nfc_scene_kinetic_read_start_scan(nfc);
    view_dispatcher_switch_to_view(nfc->view_dispatcher, NfcViewDialogEx);
}

bool nfc_scene_kinetic_read_on_event(void* context, SceneManagerEvent event) {
    NfcApp* nfc = context;
    if(event.type != SceneManagerEventTypeCustom) return false;

    if(event.event == NfcCustomEventWorkerExit && nfc->scanner) {
        nfc_scene_kinetic_read_stop_scan(nfc);

        // Keep the shortcut at detection. Stock read scenes can start protocol-specific recovery.
        FuriString* text = furi_string_alloc_set("Multiple\ntag types");
        if(nfc_detected_protocols_get_num(nfc->detected_protocols) == 1) {
            NfcProtocol protocol = nfc_detected_protocols_get_selected(nfc->detected_protocols);
            furi_string_set(text, nfc_device_get_protocol_name(protocol));
            furi_string_replace_str(text, " ", "\n");
            furi_string_replace_str(text, "/", "/\n");
        }
        furi_string_cat_str(text, "\n\nFull NFC in\nAdvanced");

        DialogEx* dialog = nfc->dialog_ex;
        dialog_ex_set_header(dialog, "Tag found", 32, 12, AlignCenter, AlignTop);
        dialog_ex_set_icon(dialog, 20, 33, &I_KineticTagCheck_24x24);
        dialog_ex_set_text(dialog, furi_string_get_cstr(text), 32, 60, AlignCenter, AlignTop);
        dialog_ex_set_center_button_text(dialog, "Again");
        furi_string_free(text);
        return true;
    }

    if(event.event == DialogExResultCenter && !nfc->scanner) {
        nfc_scene_kinetic_read_start_scan(nfc);
        return true;
    }

    return false;
}

void nfc_scene_kinetic_read_on_exit(void* context) {
    NfcApp* nfc = context;
    nfc_scene_kinetic_read_stop_scan(nfc);
    dialog_ex_reset(nfc->dialog_ex);
    view_set_orientation(dialog_ex_get_view(nfc->dialog_ex), ViewOrientationHorizontal);
}
