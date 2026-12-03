#include "nfc_protocol_support_unlock_helper.h"

// KineticOS portrait read / unlock progress (Kinetic UI Kit status card)
static void nfc_scene_read_setup_kinetic_view(NfcApp* instance, bool searching) {
    KineticStatus* status = instance->kinetic_status;
    kinetic_status_reset(status);
    kinetic_status_set_title(status, searching ? "Unlocking" : "Reading");
    kinetic_status_set_chip(status, searching ? "Search" : "Found", !searching);
    kinetic_status_set_icon(status, &I_KineticTagCard_24x24);
    kinetic_status_set_text(status, searching ? "Hold card" : "Don't move");
    kinetic_status_set_detail(status, searching ? "on the back" : "Keep the card\non the back");
    kinetic_status_set_animation(status, KineticStatusAnimationPulse);
    kinetic_status_set_footer(status, NULL, &I_KineticActionCancel_12x12);
    view_dispatcher_switch_to_view(instance->view_dispatcher, NfcViewKineticStatus);
}

static void nfc_scene_read_setup_view(NfcApp* instance) {
    Popup* popup = instance->popup;
    popup_reset(popup);
    uint32_t state = scene_manager_get_scene_state(instance->scene_manager, NfcSceneRead);

    if(instance->kinetic_read) {
        nfc_scene_read_setup_kinetic_view(instance, state == NfcSceneReadMenuStateCardSearch);
        return;
    }

    if(state == NfcSceneReadMenuStateCardSearch) {
        // Portrait (64 x 128) layout
        popup_set_icon(instance->popup, 20, 30, &I_KineticTagCard_24x24);
        popup_set_header(instance->popup, "Unlocking", 4, 4, AlignLeft, AlignTop);
        popup_set_text(
            instance->popup, "Hold card\non the back", 32, 64, AlignCenter, AlignTop);
    } else {
        popup_set_header(instance->popup, "Don't move", 32, 70, AlignCenter, AlignTop);
        popup_set_icon(instance->popup, 20, 36, &A_Loading_24);
    }

    view_dispatcher_switch_to_view(instance->view_dispatcher, NfcViewPopup);
}

void nfc_unlock_helper_setup_from_state(NfcApp* instance) {
    bool unlocking =
        scene_manager_has_previous_scene(
            instance->scene_manager, NfcSceneMfUltralightUnlockWarn) ||
        scene_manager_has_previous_scene(instance->scene_manager, NfcSceneDesAuthUnlockWarn);

    uint32_t state = unlocking ? NfcSceneReadMenuStateCardSearch : NfcSceneReadMenuStateCardFound;

    scene_manager_set_scene_state(instance->scene_manager, NfcSceneRead, state);

    nfc_scene_read_setup_view(instance);
}

void nfc_unlock_helper_card_detected_handler(NfcApp* instance) {
    scene_manager_set_scene_state(
        instance->scene_manager, NfcSceneRead, NfcSceneReadMenuStateCardFound);
    nfc_scene_read_setup_view(instance);
}
