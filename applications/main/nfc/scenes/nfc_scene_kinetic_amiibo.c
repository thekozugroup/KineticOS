#include "../nfc_app_i.h"
#include "../helpers/protocol_support/nfc_protocol_support.h"
#include <dolphin/dolphin.h>

// KineticOS Amiibo card grid. Shows /ext/nfc/amiibo/*.nfc (the shipped dump set)
// as a 2 x 3 grid of cards. The focused name shows under the grid; OK emulates
// that dump, and Left/Right on the emulate screen keep stepping through the set.

#define NFC_AMIIBO_FOLDER      NFC_APP_FOLDER "/amiibo"
// The NFC app keeps its other views alive, so the fap heap has little free.
// 256 cards is what fits; the rest stay reachable through the Saved browser.
#define NFC_AMIIBO_SCAN_LIMIT  (256)
#define NFC_AMIIBO_NAME_LEN    (64)

static void nfc_scene_kinetic_amiibo_callback(void* context, uint32_t index) {
    NfcApp* nfc = context;
    view_dispatcher_send_custom_event(nfc->view_dispatcher, index);
}

static bool nfc_scene_kinetic_amiibo_is_dump(const FileInfo* info, const char* name) {
    if(file_info_is_dir(info)) return false;
    if(name[0] == '.') return false; // dotfiles and macOS "._" files

    const size_t len = strlen(name);
    const size_t ext_len = strlen(NFC_APP_EXTENSION);
    if(len <= ext_len) return false;
    return strcasecmp(name + len - ext_len, NFC_APP_EXTENSION) == 0;
}

// How many dumps the card holds, so the store can be sized exactly
static size_t nfc_scene_kinetic_amiibo_count(NfcApp* nfc) {
    size_t count = 0;
    char name[NFC_AMIIBO_NAME_LEN];
    FileInfo info;
    File* dir = storage_file_alloc(nfc->storage);
    if(storage_dir_open(dir, NFC_AMIIBO_FOLDER)) {
        while(storage_dir_read(dir, &info, name, sizeof(name))) {
            if(nfc_scene_kinetic_amiibo_is_dump(&info, name)) count++;
        }
    }
    storage_dir_close(dir);
    storage_file_free(dir);
    return count;
}

// Lists the shipped dumps by bare name, sorted case-insensitively.
// Names go straight into the store's own buffer: one FuriString per file would
// cost more heap than a fap has free (the shipped set is ~800 dumps).
static void nfc_scene_kinetic_amiibo_fill(NfcApp* nfc, KineticGridStore* store) {
    char name[NFC_AMIIBO_NAME_LEN];
    FileInfo info;
    File* dir = storage_file_alloc(nfc->storage);

    if(storage_dir_open(dir, NFC_AMIIBO_FOLDER)) {
        while(storage_dir_read(dir, &info, name, sizeof(name))) {
            if(!nfc_scene_kinetic_amiibo_is_dump(&info, name)) continue;

            const size_t ext_len = strlen(NFC_APP_EXTENSION);
            const size_t len = strlen(name);
            name[len - ext_len] = '\0';

            // Insertion sort into the store, which holds the names itself
            const size_t count = kinetic_grid_store_count(store);
            size_t pos = count;
            while(pos > 0 && strcasecmp(kinetic_grid_store_get(store, pos - 1), name) > 0) {
                pos--;
            }
            if(!kinetic_grid_store_insert(store, pos, name)) break;
        }
    }
    storage_dir_close(dir);
    storage_file_free(dir);
}

void nfc_scene_kinetic_amiibo_on_enter(void* context) {
    NfcApp* nfc = context;

    if(!nfc->kinetic_grid_store) {
        // Count first so the store holds exactly the dumps on the card; the old
        // fixed 1024-slot buffer did not fit the fap heap.
        size_t count = nfc_scene_kinetic_amiibo_count(nfc);
        if(count > NFC_AMIIBO_SCAN_LIMIT) count = NFC_AMIIBO_SCAN_LIMIT;
        nfc->kinetic_grid_store = kinetic_grid_store_alloc(NFC_AMIIBO_FOLDER, count);
        nfc_scene_kinetic_amiibo_fill(nfc, nfc->kinetic_grid_store);
    }

    KineticGrid* grid = nfc->kinetic_grid;
    kinetic_grid_reset(grid);
    kinetic_grid_set_store(grid, nfc->kinetic_grid_store);
    kinetic_grid_set_title(grid, "Amiibo");
    kinetic_grid_set_empty_text(grid, "No amiibos", "Copy .nfc dumps to\nSD\n/nfc/amiibo");
    kinetic_grid_set_selected(
        grid, scene_manager_get_scene_state(nfc->scene_manager, NfcSceneKineticAmiibo));
    kinetic_grid_set_callback(grid, nfc_scene_kinetic_amiibo_callback, nfc);

    view_dispatcher_switch_to_view(nfc->view_dispatcher, NfcViewKineticGrid);
}

static bool nfc_scene_kinetic_amiibo_open(NfcApp* nfc, uint32_t index) {
    const char* name = kinetic_grid_store_get(nfc->kinetic_grid_store, index);
    if(!name) return false;

    scene_manager_set_scene_state(nfc->scene_manager, NfcSceneKineticAmiibo, index);

    furi_string_printf(
        nfc->file_path,
        "%s/%s%s",
        NFC_AMIIBO_FOLDER,
        name,
        NFC_APP_EXTENSION);

    nfc_show_loading_popup(nfc, true);
    const bool loaded = nfc_load_file(nfc, nfc->file_path, true);
    nfc_show_loading_popup(nfc, false);

    if(!loaded) {
        // The loading popup replaced the grid; show it again.
        view_dispatcher_switch_to_view(nfc->view_dispatcher, NfcViewKineticGrid);
        return false;
    }

    const NfcProtocol protocol = nfc_device_get_protocol(nfc->nfc_device);
    if(!nfc_protocol_support_has_feature(
           protocol, NfcProtocolFeatureEmulateFull | NfcProtocolFeatureEmulateUid)) {
        view_dispatcher_switch_to_view(nfc->view_dispatcher, NfcViewKineticGrid);
        return false;
    }

    dolphin_deed(DolphinDeedNfcEmulate);
    scene_manager_next_scene(nfc->scene_manager, NfcSceneEmulate);
    return true;
}

bool nfc_scene_kinetic_amiibo_on_event(void* context, SceneManagerEvent event) {
    NfcApp* nfc = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom &&
       event.event < kinetic_grid_store_count(nfc->kinetic_grid_store)) {
        nfc_scene_kinetic_amiibo_open(nfc, event.event);
        consumed = true;
    } else if(event.type == SceneManagerEventTypeBack) {
        // Drop the view's pointer before freeing, so a redraw in between cannot
        // read the store after it is gone.
        kinetic_grid_set_store(nfc->kinetic_grid, NULL);
        kinetic_grid_store_free(nfc->kinetic_grid_store);
        nfc->kinetic_grid_store = NULL;
    }

    return consumed;
}

void nfc_scene_kinetic_amiibo_on_exit(void* context) {
    NfcApp* nfc = context;
    kinetic_grid_set_callback(nfc->kinetic_grid, NULL, NULL);
    kinetic_grid_reset(nfc->kinetic_grid);
}
