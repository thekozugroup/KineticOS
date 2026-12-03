#include "../lfrfid_i.h"
#include <dolphin/dolphin.h>

// KineticOS portrait Saved tags list. It reads /ext/lfrfid directly and shows tag
// names only, so the user never sees the file browser, extensions or folders.

#define LFRFID_KINETIC_SAVED_NAME_SIZE 256

static void lfrfid_scene_kinetic_saved_callback(void* context, uint32_t index) {
    LfRfid* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, index);
}

static bool lfrfid_scene_kinetic_saved_is_tag(const FileInfo* info, char* name) {
    const size_t ext_len = strlen(LFRFID_APP_FILENAME_EXTENSION);
    const size_t len = strlen(name);

    if(file_info_is_dir(info)) return false;
    if(name[0] == '.') return false; // dotfiles and macOS "._" resource forks
    if(len <= ext_len) return false;
    if(strcasecmp(name + len - ext_len, LFRFID_APP_FILENAME_EXTENSION) != 0) return false;

    name[len - ext_len] = '\0';
    return true;
}

static void lfrfid_scene_kinetic_saved_scan(LfRfid* app) {
    LfRfidKineticList* list = app->kinetic_list;
    File* dir = storage_file_alloc(app->storage);
    char* name = malloc(LFRFID_KINETIC_SAVED_NAME_SIZE);
    FileInfo info;

    if(storage_dir_open(dir, LFRFID_APP_FOLDER)) {
        while(storage_dir_read(dir, &info, name, LFRFID_KINETIC_SAVED_NAME_SIZE)) {
            if(!lfrfid_scene_kinetic_saved_is_tag(&info, name)) continue;
            if(!lfrfid_kinetic_list_add_item(list, name)) break;
        }
    }
    storage_dir_close(dir);

    free(name);
    storage_file_free(dir);

    lfrfid_kinetic_list_sort(list);
}

static size_t lfrfid_scene_kinetic_saved_find(LfRfid* app, const FuriString* name) {
    LfRfidKineticList* list = app->kinetic_list;
    const size_t count = lfrfid_kinetic_list_get_count(list);
    FuriString* item = furi_string_alloc();
    size_t found = 0;

    for(size_t i = 0; i < count; i++) {
        lfrfid_kinetic_list_get_item(list, i, item);
        if(furi_string_equal(item, name)) {
            found = i;
            break;
        }
    }

    furi_string_free(item);
    return found;
}

void lfrfid_scene_kinetic_saved_on_enter(void* context) {
    LfRfid* app = context;
    LfRfidKineticList* list = app->kinetic_list;

    lfrfid_kinetic_list_reset(list);

    if(app->kinetic_saved_mode == LfRfidKineticSavedModeEmulate) {
        lfrfid_kinetic_list_set_header(list, "Emulate");
    } else if(app->kinetic_saved_mode == LfRfidKineticSavedModeWrite) {
        lfrfid_kinetic_list_set_header(list, "Write");
    } else {
        lfrfid_kinetic_list_set_header(list, "Saved");
    }
    lfrfid_kinetic_list_set_empty_text(list, "No saved\ntags", "Read a tag to\nsave it here");

    lfrfid_scene_kinetic_saved_scan(app);

    uint32_t state = scene_manager_get_scene_state(app->scene_manager, LfRfidSceneKineticSaved);
    if(state == LFRFID_KINETIC_SAVED_FOCUS_NAME) {
        state = lfrfid_scene_kinetic_saved_find(app, app->file_name);
        scene_manager_set_scene_state(app->scene_manager, LfRfidSceneKineticSaved, state);
    }
    lfrfid_kinetic_list_set_selected(list, state);
    lfrfid_kinetic_list_set_callback(list, lfrfid_scene_kinetic_saved_callback, app);

    view_dispatcher_switch_to_view(app->view_dispatcher, LfRfidViewKineticList);
}

bool lfrfid_scene_kinetic_saved_on_event(void* context, SceneManagerEvent event) {
    LfRfid* app = context;
    SceneManager* scene_manager = app->scene_manager;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom && event.event < LFRFID_KINETIC_LIST_MAX_ITEMS) {
        consumed = true;
        FuriString* name = furi_string_alloc();

        if(lfrfid_kinetic_list_get_item(app->kinetic_list, event.event, name)) {
            scene_manager_set_scene_state(scene_manager, LfRfidSceneKineticSaved, event.event);
            furi_string_printf(
                app->file_path,
                "%s/%s%s",
                LFRFID_APP_FOLDER,
                furi_string_get_cstr(name),
                LFRFID_APP_FILENAME_EXTENSION);

            if(lfrfid_load_key_data(app, app->file_path, true)) {
                if(app->kinetic_saved_mode == LfRfidKineticSavedModeEmulate) {
                    scene_manager_next_scene(scene_manager, LfRfidSceneEmulate);
                    dolphin_deed(DolphinDeedRfidEmulate);
                } else if(app->kinetic_saved_mode == LfRfidKineticSavedModeWrite) {
                    scene_manager_next_scene(scene_manager, LfRfidSceneWrite);
                } else {
                    scene_manager_set_scene_state(scene_manager, LfRfidSceneKineticTagMenu, 0);
                    scene_manager_next_scene(scene_manager, LfRfidSceneKineticTagMenu);
                }
            }
        }

        furi_string_free(name);
    }

    return consumed;
}

void lfrfid_scene_kinetic_saved_on_exit(void* context) {
    LfRfid* app = context;
    // Free the tag names (up to LFRFID_KINETIC_LIST_MAX_ITEMS strings) while Emulate or
    // Write runs; on_enter always rescans the folder. Also clears the callback.
    lfrfid_kinetic_list_reset(app->kinetic_list);
}
