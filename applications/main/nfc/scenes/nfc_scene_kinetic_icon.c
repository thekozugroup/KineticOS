#include "../nfc_app_i.h"

// KineticOS card icon picker, opened from the Saved Menu "Icon" item.
// Left/Right cycle the eight icons, OK saves to /ext/nfc/.kinetic_icons, Back cancels.

void nfc_scene_kinetic_icon_on_enter(void* context) {
    NfcApp* nfc = context;
    KineticStatus* status = nfc->kinetic_status;
    const char* name = furi_string_get_cstr(nfc->file_name);

    kinetic_status_reset(status);
    kinetic_status_set_title(status, "Icon");
    kinetic_status_set_card_icon(status, nfc_kinetic_icon_load(nfc->storage, name));
    kinetic_status_set_text(status, name);
    kinetic_status_set_picker(status, true);
    kinetic_status_set_hint(status, "< > Icon");
    kinetic_status_set_footer(status, &I_KineticActionConfirm_12x12, &I_KineticActionBack_12x12);
    kinetic_status_set_input_callback(status, nfc_kinetic_status_input_callback, nfc);

    view_dispatcher_switch_to_view(nfc->view_dispatcher, NfcViewKineticStatus);
}

bool nfc_scene_kinetic_icon_on_event(void* context, SceneManagerEvent event) {
    NfcApp* nfc = context;
    KineticStatus* status = nfc->kinetic_status;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == NfcCustomEventKineticLeft || event.event == NfcCustomEventKineticRight) {
            KineticCardIcon icon = kinetic_status_get_card_icon(status);
            icon = (event.event == NfcCustomEventKineticRight) ?
                       (KineticCardIcon)((icon + 1) % KineticCardIconCount) :
                       (KineticCardIcon)((icon + KineticCardIconCount - 1) % KineticCardIconCount);
            kinetic_status_set_card_icon(status, icon);
            consumed = true;
        } else if(event.event == NfcCustomEventKineticOk) {
            nfc_kinetic_icon_save(
                nfc->storage,
                furi_string_get_cstr(nfc->file_name),
                kinetic_status_get_card_icon(status));
            notification_message(nfc->notifications, &sequence_single_vibro);
            consumed = scene_manager_previous_scene(nfc->scene_manager);
        }
    }

    return consumed;
}

void nfc_scene_kinetic_icon_on_exit(void* context) {
    NfcApp* nfc = context;
    kinetic_status_reset(nfc->kinetic_status);
}
