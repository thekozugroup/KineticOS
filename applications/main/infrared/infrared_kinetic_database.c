#include "infrared_app_i.h"
#include "infrared_remote_draw.h"

#include <furi.h>
#include <gui/elements.h>
#include <storage/storage.h>
#include <string.h>
#include <strings.h>

// KineticOS portrait browser for the SD card IR library shipped at
// /ext/infrared/database/<category>/*.ir (1,800+ stock remotes).
// Two modes on one list view, run inline on the hub's dispatcher:
//   menu   - "Universal Remote" and/or "From SD Card" rows for a category
//   browse - 5 rows of names: category folders, then remotes inside a folder
// OK on a remote loads it into infrared->remote and shows the shared button
// grid (infrared_quick_remote_grid_run), which sends on OK. Back returns to
// the list so the next remote is one tap away; Back again leaves.

#define INFRARED_DB_ROOT       INFRARED_APP_FOLDER "/database"
#define INFRARED_DB_MAX_ITEMS  (640U)
#define INFRARED_DB_NAME_BYTES (28U)
#define INFRARED_DB_ROWS       5U
#define INFRARED_DB_TOP        22
#define INFRARED_DB_PITCH      16
#define INFRARED_DB_ROW_H      15
#define INFRARED_DB_LABEL_X    6
#define INFRARED_DB_LABEL_W    51U

typedef struct {
    char* names; // capacity x INFRARED_DB_NAME_BYTES, sorted
    size_t capacity;
    size_t count;
} InfraredDbItems;

typedef struct {
    InfraredApp* infrared;
    ViewDispatcher* dispatcher;
    const char* title; // header, owned by the caller
    InfraredDbItems items;
    size_t selected;
    size_t first;
    bool chosen; // a row was taken (file opened or submenu row)
    size_t choice; // index of the taken row
    bool files_only; // true: .ir files in a folder; false: folders listing
} InfraredDbBrowser;

static int infrared_db_compare(const char* a, const char* b) {
    const int order = strcasecmp(a, b);
    return order ? order : strcmp(a, b);
}

static void infrared_db_item_insert(InfraredDbItems* items, const char* name) {
    if(items->count >= items->capacity) return;
    size_t pos = items->count;
    while(pos > 0 &&
          infrared_db_compare(items->names + (pos - 1) * INFRARED_DB_NAME_BYTES, name) > 0) {
        memcpy(
            items->names + pos * INFRARED_DB_NAME_BYTES,
            items->names + (pos - 1) * INFRARED_DB_NAME_BYTES,
            INFRARED_DB_NAME_BYTES);
        --pos;
    }
    strlcpy(items->names + pos * INFRARED_DB_NAME_BYTES, name, INFRARED_DB_NAME_BYTES);
    ++items->count;
}

// Display form: underscores become spaces, so "AKAI_ATE_22Y604W" reads cleanly.
static void infrared_db_pretty(FuriString* label) {
    furi_string_replace_all_str(label, "_", " ");
}

static bool infrared_db_sd_ready(InfraredApp* infrared) {
    if(storage_sd_status(infrared->storage) == FSE_OK) return true;
    infrared_show_error_message(infrared, "SD card\nunavailable");
    return false;
}

static void infrared_db_scan(InfraredApp* infrared, InfraredDbBrowser* b, const char* path) {
    b->items.count = 0;
    furi_check(b->items.names);
    File* dir = storage_file_alloc(infrared->storage);
    if(storage_dir_open(dir, path)) {
        FileInfo info;
        char name[256];
        const size_t ext_len = strlen(INFRARED_APP_EXTENSION);
        while(storage_dir_read(dir, &info, name, sizeof(name))) {
            if(name[0] == '.') continue; // dotfiles and macOS "._" files
            if(b->items.count >= INFRARED_DB_MAX_ITEMS) break;
            if(b->files_only) { // file listing mode: keep .ir only
                if(file_info_is_dir(&info)) continue;
                const size_t len = strlen(name);
                if(len <= ext_len ||
                   strcasecmp(name + len - ext_len, INFRARED_APP_EXTENSION) != 0) {
                    continue;
                }
                name[len - ext_len] = '\0';
            } else { // folder listing mode
                if(!file_info_is_dir(&info)) continue;
            }
            infrared_db_item_insert(&b->items, name);
        }
    }
    storage_dir_close(dir);
    storage_file_free(dir);
}

static void infrared_db_draw(Canvas* canvas, void* _model) {
    const InfraredDbBrowser* b = *(const InfraredDbBrowser* const*)_model;
    canvas_clear(canvas);
    infrared_remote_draw_title(canvas, b->title);

    if(b->items.count == 0) {
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 32, 48, AlignCenter, AlignBottom, "Nothing here");
        canvas_set_font(canvas, FontSecondary);
        elements_multiline_text_aligned(
            canvas, 32, 58, AlignCenter, AlignTop, "Copy the IR library\nto SD\n" INFRARED_DB_ROOT);
        canvas_draw_icon(
            canvas, InfraredRemoteFooterRightX, InfraredRemoteFooterY, &I_KineticActionBack_12x12);
        return;
    }

    FuriString* label = furi_string_alloc();
    const size_t last = MIN(b->items.count, b->first + INFRARED_DB_ROWS);
    for(size_t i = b->first; i < last; ++i) {
        const int32_t y = INFRARED_DB_TOP + (int32_t)(i - b->first) * INFRARED_DB_PITCH;
        if(i == b->selected) {
            canvas_draw_rbox(canvas, 3, y, 58, INFRARED_DB_ROW_H, 4);
            canvas_set_color(canvas, ColorWhite);
        }
        furi_string_set(label, b->items.names + i * INFRARED_DB_NAME_BYTES);
        infrared_db_pretty(label);
        canvas_set_font(canvas, FontPrimary);
        if(canvas_string_width(canvas, furi_string_get_cstr(label)) > INFRARED_DB_LABEL_W) {
            canvas_set_font(canvas, FontSecondary);
            elements_string_fit_width(canvas, label, INFRARED_DB_LABEL_W);
        }
        canvas_draw_str_aligned(
            canvas,
            INFRARED_DB_LABEL_X,
            y + INFRARED_DB_ROW_H / 2,
            AlignLeft,
            AlignCenter,
            furi_string_get_cstr(label));
        canvas_set_color(canvas, ColorBlack);
    }
    furi_string_free(label);

    if(b->items.count > INFRARED_DB_ROWS) {
        const size_t track = INFRARED_DB_ROWS * INFRARED_DB_PITCH - 1;
        const size_t thumb = MAX(track * INFRARED_DB_ROWS / b->items.count, (size_t)6);
        const size_t offset = (track - thumb) * b->first / (b->items.count - INFRARED_DB_ROWS);
        canvas_draw_box(canvas, 62, INFRARED_DB_TOP + offset, 2, thumb);

        char position[24];
        snprintf(position, sizeof(position), "%zu/%zu", b->selected + 1, b->items.count);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, InfraredRemoteMargin, InfraredRemoteFooterY + 9, position);
    }
    canvas_draw_icon(
        canvas, InfraredRemoteFooterCenterX, InfraredRemoteFooterY, &I_KineticActionNext_12x12);
    canvas_draw_icon(
        canvas, InfraredRemoteFooterRightX, InfraredRemoteFooterY, &I_KineticActionBack_12x12);
}

static bool infrared_db_input(InputEvent* event, void* context) {
    View* view = context;
    if(event->key == InputKeyBack) return false; // the previous callback ends the run

    const bool repeat_ok = event->type == InputTypeShort || event->type == InputTypeRepeat;
    bool update = false;
    with_view_model(
        view,
        InfraredDbBrowser ** pp,
        {
            InfraredDbBrowser* b = *pp;
            const size_t count = b->items.count;
            if(repeat_ok && count > 0 && (event->key == InputKeyUp || event->key == InputKeyDown)) {
                if(event->key == InputKeyUp) {
                    b->selected = (b->selected + count - 1) % count;
                } else {
                    b->selected = (b->selected + 1) % count;
                }
                if(b->selected < b->first) {
                    b->first = b->selected;
                } else if(b->selected >= b->first + INFRARED_DB_ROWS) {
                    b->first = b->selected - INFRARED_DB_ROWS + 1;
                }
                update = true;
            } else if(event->key == InputKeyOk && event->type == InputTypeShort && count > 0) {
                b->chosen = true;
                b->choice = b->selected;
                view_dispatcher_switch_to_view(b->dispatcher, VIEW_NONE);
            }
        },
        update);
    return true;
}

static uint32_t infrared_db_back(void* context) {
    View* view = context;
    with_view_model(
        view,
        InfraredDbBrowser ** pp,
        {
            (*pp)->chosen = false;
        },
        false);
    return VIEW_NONE;
}

// Runs the list until a row is taken (true) or Back leaves it (false).
static bool infrared_db_run(InfraredDbBrowser* b) {
    b->chosen = false;
    View* view = view_alloc();
    view_set_context(view, view);
    view_set_orientation(view, ViewOrientationVertical);
    view_set_draw_callback(view, infrared_db_draw);
    view_set_input_callback(view, infrared_db_input);
    view_set_previous_callback(view, infrared_db_back);
    view_allocate_model(view, ViewModelTypeLocking, sizeof(InfraredDbBrowser*));
    with_view_model(view, InfraredDbBrowser ** pp, { *pp = b; }, false);

    view_dispatcher_add_view(b->dispatcher, InfraredViewKineticDb, view);
    view_dispatcher_switch_to_view(b->dispatcher, InfraredViewKineticDb);
    view_dispatcher_run(b->dispatcher);
    view_dispatcher_remove_view(b->dispatcher, InfraredViewKineticDb);

    view_free(view);
    return b->chosen;
}

// Category submenu: "Universal Remote" (optional) + "From SD Card".
// Returns the chosen row, or -1 when Back left it.
int infrared_kinetic_db_menu_run(
    InfraredApp* infrared,
    ViewDispatcher* dispatcher,
    const char* category_label,
    bool has_universal) {
    InfraredDbBrowser b = {
        .infrared = infrared,
        .dispatcher = dispatcher,
        .title = category_label,
    };
    b.items.names = calloc(2, INFRARED_DB_NAME_BYTES);
    b.items.capacity = 2;
    b.items.count = 0;
    if(has_universal) infrared_db_item_insert(&b.items, "Universal Remote");
    infrared_db_item_insert(&b.items, "From SD Card");

    const bool chosen = infrared_db_run(&b);
    const int result = chosen ? (int)b.choice : -1;
    free(b.items.names);
    return result;
}

static bool infrared_db_load_and_play(
    InfraredApp* infrared,
    const char* folder,
    const char* name) {
    furi_string_printf(
        infrared->file_path,
        "%s/%s/%s%s",
        INFRARED_DB_ROOT,
        folder,
        name,
        INFRARED_APP_EXTENSION);
    const InfraredErrorCode error =
        infrared_remote_load(infrared->remote, furi_string_get_cstr(infrared->file_path));
    if(INFRARED_ERROR_PRESENT(error)) {
        infrared_show_error_message(infrared, "Cannot open\nremote file");
        return false;
    }
    if(infrared_remote_get_signal_count(infrared->remote) == 0) {
        infrared_show_error_message(infrared, "Remote has\nno commands");
        return false;
    }
    infrared_quick_remote_grid_run(infrared);
    return true;
}

// Browses the library. When folder is NULL, first lists the folders under
// /ext/infrared/database, then the remotes inside the chosen one (that is what
// the hub's "More Brands" row does). With folder set, that category's remotes
// open directly ("From SD Card"). Returns true when a remote was opened.
bool infrared_kinetic_db_browse_run(
    InfraredApp* infrared,
    ViewDispatcher* dispatcher,
    const char* title,
    const char* folder) {
    if(!infrared_db_sd_ready(infrared)) return false;

    char picked_folder[32] = {0};
    if(!folder) {
        InfraredDbBrowser folders_b = {
            .infrared = infrared,
            .dispatcher = dispatcher,
            .title = title,
            .files_only = false,
        };
        folders_b.items.names = calloc(INFRARED_DB_MAX_ITEMS, INFRARED_DB_NAME_BYTES);
        folders_b.items.capacity = INFRARED_DB_MAX_ITEMS;
        folders_b.items.count = 0;
        infrared_db_scan(infrared, &folders_b, INFRARED_DB_ROOT);
        const bool picked = infrared_db_run(&folders_b);
        if(!picked) {
            free(folders_b.items.names);
            return false;
        }
        strlcpy(
            picked_folder,
            folders_b.items.names + folders_b.choice * INFRARED_DB_NAME_BYTES,
            sizeof(picked_folder));
        free(folders_b.items.names);
        folder = picked_folder;
        title = folder; // folder listing screens show the folder name
    }

    char path[128];
    snprintf(path, sizeof(path), "%s/%s", INFRARED_DB_ROOT, folder);

    InfraredDbBrowser files_b = {
        .infrared = infrared,
        .dispatcher = dispatcher,
        .title = title,
        .files_only = true,
    };
    files_b.items.names = calloc(INFRARED_DB_MAX_ITEMS, INFRARED_DB_NAME_BYTES);
    files_b.items.capacity = INFRARED_DB_MAX_ITEMS;
    bool opened = false;
    for(;;) {
        files_b.selected = 0;
        files_b.first = 0;
        infrared_db_scan(infrared, &files_b, path);
        if(files_b.items.count == 0) break;
        const bool picked = infrared_db_run(&files_b);
        if(!picked) break;
        const char* name = files_b.items.names + files_b.choice * INFRARED_DB_NAME_BYTES;
        // Keep the list open after the grid closes so the next remote is one
        // tap away; Back on the file list leaves.
        opened = infrared_db_load_and_play(infrared, folder, name) || opened;
    }
    free(files_b.items.names);
    return opened;
}
