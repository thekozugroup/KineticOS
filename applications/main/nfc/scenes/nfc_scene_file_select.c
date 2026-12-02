#include "../nfc_app_i.h"
#include "../helpers/protocol_support/nfc_protocol_support.h"
#include <dolphin/dolphin.h>

// KineticOS mode replaces the file browser with a portrait Saved Cards list. Stock scenes
// that return to FileSelect (Saved Menu, Delete, Save, Restore, Emulate) land on this list.

#define NFC_KINETIC_SAVED_NAME_LEN (256)

static void nfc_scene_file_select_kinetic_callback(void* context, uint32_t index) {
    NfcApp* nfc = context;
    view_dispatcher_send_custom_event(nfc->view_dispatcher, index);
}

static bool nfc_scene_file_select_is_card(const FileInfo* info, const char* name) {
    if(file_info_is_dir(info)) return false;
    if(name[0] == '.') return false; // dotfiles and macOS "._" files

    const size_t len = strlen(name);
    const size_t ext_len = strlen(NFC_APP_EXTENSION);
    if(len <= ext_len) return false;
    return strcasecmp(name + len - ext_len, NFC_APP_EXTENSION) == 0;
}

// Lists /ext/nfc/*.nfc as bare card names, sorted case-insensitively.
static void nfc_scene_file_select_kinetic_fill(NfcApp* nfc) {
    FuriString* names[KINETIC_LIST_MAX_ITEMS];
    size_t count = 0;

    char* name = malloc(NFC_KINETIC_SAVED_NAME_LEN);
    FileInfo info;
    File* dir = storage_file_alloc(nfc->storage);

    if(storage_dir_open(dir, NFC_APP_FOLDER)) {
        while(count < KINETIC_LIST_MAX_ITEMS &&
              storage_dir_read(dir, &info, name, NFC_KINETIC_SAVED_NAME_LEN)) {
            if(!nfc_scene_file_select_is_card(&info, name)) continue;

            FuriString* card = furi_string_alloc_set(name);
            furi_string_left(card, furi_string_size(card) - strlen(NFC_APP_EXTENSION));

            // Insertion sort
            size_t pos = count;
            while(pos > 0 &&
                  strcasecmp(furi_string_get_cstr(names[pos - 1]), furi_string_get_cstr(card)) >
                      0) {
                names[pos] = names[pos - 1];
                pos--;
            }
            names[pos] = card;
            count++;
        }
    }
    storage_dir_close(dir);
    storage_file_free(dir);
    free(name);

    for(size_t i = 0; i < count; i++) {
        kinetic_list_add_item(nfc->kinetic_list, furi_string_get_cstr(names[i]));
        furi_string_free(names[i]);
    }
}

static void nfc_scene_file_select_kinetic_show(NfcApp* nfc) {
    KineticList* list = nfc->kinetic_list;

    kinetic_list_reset(list);
    kinetic_list_set_title(list, nfc->kinetic_emulate ? "Emulate" : "Saved");
    kinetic_list_set_empty_text(list, "No saved cards", "Read a card to\nsave it here");
    nfc_scene_file_select_kinetic_fill(nfc);
    kinetic_list_set_selected(
        list, scene_manager_get_scene_state(nfc->scene_manager, NfcSceneFileSelect));
    kinetic_list_set_callback(list, nfc_scene_file_select_kinetic_callback, nfc);

    view_dispatcher_switch_to_view(nfc->view_dispatcher, NfcViewKineticList);
}

static bool nfc_scene_file_select_kinetic_open(NfcApp* nfc, uint32_t index) {
    FuriString* card = furi_string_alloc();
    bool loaded = false;

    if(kinetic_list_get_item(nfc->kinetic_list, index, card)) {
        scene_manager_set_scene_state(nfc->scene_manager, NfcSceneFileSelect, index);

        furi_string_printf(
            nfc->file_path,
            "%s/%s%s",
            NFC_APP_FOLDER,
            furi_string_get_cstr(card),
            NFC_APP_EXTENSION);

        nfc_show_loading_popup(nfc, true);
        nfc_supported_cards_load_cache(nfc->nfc_supported_cards);
        loaded = nfc_load_file(nfc, nfc->file_path, true);
        nfc_show_loading_popup(nfc, false);
    }
    furi_string_free(card);

    if(!loaded) {
        // The loading popup replaced the list; show it again.
        view_dispatcher_switch_to_view(nfc->view_dispatcher, NfcViewKineticList);
        return false;
    }

    const NfcProtocol protocol = nfc_device_get_protocol(nfc->nfc_device);
    if(nfc->kinetic_emulate &&
       nfc_protocol_support_has_feature(
           protocol, NfcProtocolFeatureEmulateFull | NfcProtocolFeatureEmulateUid)) {
        dolphin_deed(DolphinDeedNfcEmulate);
        scene_manager_next_scene(nfc->scene_manager, NfcSceneEmulate);
    } else {
        // Saved Menu carries every protocol action: Emulate, Write, Info, Rename, Delete.
        scene_manager_next_scene(nfc->scene_manager, NfcSceneSavedMenu);
    }
    return true;
}

void nfc_scene_file_select_on_enter(void* context) {
    NfcApp* instance = context;

    if(instance->kinetic_read) {
        nfc_scene_file_select_kinetic_show(instance);
        return;
    }

    if(nfc_load_from_file_select(instance)) {
        scene_manager_next_scene(instance->scene_manager, NfcSceneSavedMenu);
    } else {
        scene_manager_previous_scene(instance->scene_manager);
    }
}

bool nfc_scene_file_select_on_event(void* context, SceneManagerEvent event) {
    NfcApp* instance = context;
    bool consumed = false;

    if(instance->kinetic_read && event.type == SceneManagerEventTypeCustom &&
       event.event < KINETIC_LIST_MAX_ITEMS) {
        nfc_scene_file_select_kinetic_open(instance, event.event);
        consumed = true;
    }

    return consumed;
}

void nfc_scene_file_select_on_exit(void* context) {
    NfcApp* instance = context;

    if(instance->kinetic_read) {
        kinetic_list_set_callback(instance->kinetic_list, NULL, NULL);
        kinetic_list_reset(instance->kinetic_list);
    }
}
