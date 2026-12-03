#include "../nfc_app_i.h"

// Portrait NFC hub for the KineticOS Home Screen "NFC" shortcut. NfcSceneStart sits
// below it and forwards here, so every stock "return to Start" lands on this hub.

enum {
    NfcKineticHubIndexRead,
    NfcKineticHubIndexSaved,
    NfcKineticHubIndexEmulate,
    NfcKineticHubIndexAmiibo,
    NfcKineticHubIndexAdd,
    NfcKineticHubIndexUnlock,
    NfcKineticHubIndexTools,
};

static void nfc_scene_kinetic_hub_callback(void* context, uint32_t index) {
    NfcApp* nfc = context;
    view_dispatcher_send_custom_event(nfc->view_dispatcher, index);
}

void nfc_scene_kinetic_hub_on_enter(void* context) {
    NfcApp* nfc = context;
    KineticList* list = nfc->kinetic_list;

    kinetic_list_reset(list);
    kinetic_list_set_title(list, "NFC");
    kinetic_list_add_item(list, "Read");
    kinetic_list_add_item(list, "Saved");
    kinetic_list_add_item(list, "Emulate");
    kinetic_list_add_item(list, "Amiibo");
    kinetic_list_add_item(list, "Add");
    kinetic_list_add_item(list, "Unlock");
    kinetic_list_add_item(list, "Tools");
    kinetic_list_set_selected(
        list, scene_manager_get_scene_state(nfc->scene_manager, NfcSceneKineticHub));
    kinetic_list_set_callback(list, nfc_scene_kinetic_hub_callback, nfc);

    view_dispatcher_switch_to_view(nfc->view_dispatcher, NfcViewKineticList);
}

bool nfc_scene_kinetic_hub_on_event(void* context, SceneManagerEvent event) {
    NfcApp* nfc = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event <= NfcKineticHubIndexTools) {
            scene_manager_set_scene_state(nfc->scene_manager, NfcSceneKineticHub, event.event);
            nfc->kinetic_emulate = (event.event == NfcKineticHubIndexEmulate);
        }
        if(event.event == NfcKineticHubIndexRead) {
            nfc->kinetic_unlock_after_read = false;
            scene_manager_next_scene(nfc->scene_manager, NfcSceneKineticRead);
            consumed = true;
        } else if(event.event == NfcKineticHubIndexSaved || event.event == NfcKineticHubIndexEmulate) {
            // Fresh list: focus the first card.
            scene_manager_set_scene_state(nfc->scene_manager, NfcSceneFileSelect, 0);
            scene_manager_next_scene(nfc->scene_manager, NfcSceneFileSelect);
            consumed = true;
        } else if(event.event == NfcKineticHubIndexAmiibo) {
            // Fresh grid: focus the first card; the scene rescans the SD folder.
            scene_manager_set_scene_state(nfc->scene_manager, NfcSceneKineticAmiibo, 0);
            scene_manager_next_scene(nfc->scene_manager, NfcSceneKineticAmiibo);
            consumed = true;
        } else if(event.event == NfcKineticHubIndexAdd) {
            scene_manager_next_scene(nfc->scene_manager, NfcSceneSetType);
            consumed = true;
        } else if(event.event == NfcKineticHubIndexUnlock) {
            // Always scan a fresh card: a card opened from Saved earlier must not
            // be unlocked by mistake. The Card Found Unlock row targets a held card.
            nfc->kinetic_unlock_after_read = true;
            scene_manager_next_scene(nfc->scene_manager, NfcSceneKineticRead);
            consumed = true;
        } else if(event.event == NfcKineticHubIndexTools) {
            scene_manager_next_scene(nfc->scene_manager, NfcSceneExtraActions);
            consumed = true;
        }
    } else if(event.type == SceneManagerEventTypeBack) {
        // NfcSceneStart sits below this scene and would forward back here, so exit directly.
        scene_manager_stop(nfc->scene_manager);
        view_dispatcher_stop(nfc->view_dispatcher);
        consumed = true;
    }

    return consumed;
}

void nfc_scene_kinetic_hub_on_exit(void* context) {
    NfcApp* nfc = context;
    kinetic_list_set_callback(nfc->kinetic_list, NULL, NULL);
    kinetic_list_reset(nfc->kinetic_list);
}
