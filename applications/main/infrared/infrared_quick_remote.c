#include "infrared_app_i.h"

#include <furi.h>
#include <gui/elements.h>
#include <math.h>

#define INFRARED_QUICK_ROWS  8U
#define INFRARED_QUICK_ROW_H 12U
#define INFRARED_QUICK_TOP   17U

#define INFRARED_QUICK_SCROLL_MS    250U
#define INFRARED_QUICK_SCROLL_DELAY 3U

typedef struct {
    const InfraredRemote* remote;
    size_t selected;
    size_t title_scroll;
    size_t command_scroll;
    bool send_failed;
} InfraredQuickRemoteModel;

typedef struct {
    InfraredApp* infrared;
    View* view;
} InfraredQuickRemote;

static size_t infrared_quick_remote_scroll_offset(size_t steps) {
    return MAX(steps, INFRARED_QUICK_SCROLL_DELAY) - INFRARED_QUICK_SCROLL_DELAY;
}

static void infrared_quick_remote_draw(Canvas* canvas, void* context) {
    const InfraredQuickRemoteModel* model = context;
    const size_t count = infrared_remote_get_signal_count(model->remote);
    const size_t first = model->selected / INFRARED_QUICK_ROWS * INFRARED_QUICK_ROWS;
    const uint8_t width = canvas_width(canvas);
    const bool show_scrollbar = count > INFRARED_QUICK_ROWS;
    const uint8_t row_width = width - (show_scrollbar ? 4 : 0);
    const size_t title_scroll = infrared_quick_remote_scroll_offset(model->title_scroll);
    const size_t command_scroll = infrared_quick_remote_scroll_offset(model->command_scroll);

    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    FuriString* label = furi_string_alloc_set(infrared_remote_get_name(model->remote));
    elements_scrollable_text_line(canvas, 3, 12, width - 6, label, title_scroll, false);
    canvas_draw_line(canvas, 0, 15, width - 1, 15);

    canvas_set_font(canvas, FontSecondary);
    for(size_t i = first; i < MIN(count, first + INFRARED_QUICK_ROWS); ++i) {
        const uint8_t y = INFRARED_QUICK_TOP + (i - first) * INFRARED_QUICK_ROW_H;
        const bool selected = i == model->selected;
        if(selected) {
            elements_slightly_rounded_box(canvas, 0, y, row_width, INFRARED_QUICK_ROW_H);
            canvas_set_color(canvas, ColorWhite);
        }
        furi_string_set(label, infrared_remote_get_signal_name(model->remote, i));
        elements_scrollable_text_line(
            canvas, 3, y + 9, row_width - 6, label, selected ? command_scroll : 0, !selected);
        canvas_set_color(canvas, ColorBlack);
    }
    furi_string_free(label);

    if(show_scrollbar) {
        elements_scrollbar_pos(
            canvas,
            width,
            INFRARED_QUICK_TOP,
            INFRARED_QUICK_ROWS * INFRARED_QUICK_ROW_H,
            model->selected,
            count);
    }

    canvas_draw_line(canvas, 0, 115, width - 1, 115);
    canvas_draw_str(canvas, 3, 125, model->send_failed ? "Failed" : "OK Send");
    canvas_draw_str_aligned(canvas, width - 3, 125, AlignRight, AlignBottom, "Back");
}

static void infrared_quick_remote_scroll(void* context) {
    View* view = context;
    with_view_model(
        view,
        InfraredQuickRemoteModel * model,
        {
            ++model->title_scroll;
            ++model->command_scroll;
        },
        true);
}

static bool infrared_quick_remote_send(InfraredApp* infrared, size_t index) {
    InfraredSignal* signal = infrared->current_signal;
    InfraredErrorCode error = infrared_remote_load_signal(infrared->remote, signal, index);
    if(INFRARED_ERROR_PRESENT(error) || !infrared_signal_is_valid(signal) ||
       furi_hal_infrared_is_busy()) {
        return false;
    }
    if(infrared_signal_is_raw(signal) &&
       !isfinite(infrared_signal_get_raw_signal(signal)->duty_cycle)) {
        return false;
    }
    infrared_tx_send_once(infrared);
    return true;
}

static bool infrared_quick_remote_input(InputEvent* event, void* context) {
    InfraredQuickRemote* quick_remote = context;
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;

    if(event->key == InputKeyUp || event->key == InputKeyDown) {
        with_view_model(
            quick_remote->view,
            InfraredQuickRemoteModel * model,
            {
                const size_t previous_selection = model->selected;
                if(event->key == InputKeyUp && model->selected > 0) {
                    --model->selected;
                } else if(
                    event->key == InputKeyDown &&
                    model->selected + 1 < infrared_remote_get_signal_count(model->remote)) {
                    ++model->selected;
                }
                if(model->selected != previous_selection) model->command_scroll = 0;
                model->send_failed = false;
            },
            true);
        return true;
    }
    if(event->key != InputKeyOk || event->type != InputTypeShort) return false;

    size_t index;
    with_view_model(
        quick_remote->view, InfraredQuickRemoteModel * model, { index = model->selected; }, false);
    bool sent = infrared_quick_remote_send(quick_remote->infrared, index);
    with_view_model(
        quick_remote->view,
        InfraredQuickRemoteModel * model,
        { model->send_failed = !sent; },
        true);
    return true;
}

static bool infrared_quick_remote_find_only_saved(InfraredApp* infrared) {
    File* directory = storage_file_alloc(infrared->storage);
    bool found = false;
    if(storage_dir_open(directory, INFRARED_APP_FOLDER)) {
        FileInfo info;
        char name[256];
        while(storage_dir_read(directory, &info, name, sizeof(name))) {
            if(file_info_is_dir(&info)) {
                // Universal remote resources are separate from saved remotes.
                if(strcasecmp(name, "assets") == 0) continue;
                found = false;
                break;
            }
            const char* extension = strrchr(name, '.');
            if(!extension || strcasecmp(extension, INFRARED_APP_EXTENSION) != 0) continue;
            if(found) {
                found = false;
                break;
            }
            furi_string_printf(infrared->file_path, "%s/%s", INFRARED_APP_FOLDER, name);
            found = true;
        }
    }
    storage_dir_close(directory);
    storage_file_free(directory);
    return found;
}

static bool infrared_quick_remote_pick(InfraredApp* infrared) {
    DialogsFileBrowserOptions options;
    dialog_file_browser_set_basic_options(&options, INFRARED_APP_EXTENSION, &I_ir_10px);
    options.base_path = INFRARED_APP_FOLDER;

    bool selected = infrared_quick_remote_find_only_saved(infrared);
    if(!selected) furi_string_set(infrared->file_path, INFRARED_APP_FOLDER);
    while(storage_sd_status(infrared->storage) == FSE_OK) {
        FileInfo info;
        if(storage_common_stat(infrared->storage, INFRARED_APP_FOLDER, &info) != FSE_OK ||
           !file_info_is_dir(&info)) {
            infrared_show_error_message(infrared, "No saved\nremotes");
            return false;
        }
        if(!selected &&
           !dialog_file_browser_show(
               infrared->dialogs, infrared->file_path, infrared->file_path, &options)) {
            return false;
        }
        selected = false;
        InfraredErrorCode error =
            infrared_remote_load(infrared->remote, furi_string_get_cstr(infrared->file_path));
        if(INFRARED_ERROR_PRESENT(error)) {
            infrared_show_error_message(infrared, "Cannot open\nremote file");
        } else if(infrared_remote_get_signal_count(infrared->remote) == 0) {
            infrared_show_error_message(infrared, "Remote has\nno commands");
        } else {
            return true;
        }
    }
    infrared_show_error_message(infrared, "SD card\nunavailable");
    return false;
}

void infrared_quick_remote_run(InfraredApp* infrared) {
    if(!infrared_quick_remote_pick(infrared)) return;

    View* view = view_alloc();
    InfraredQuickRemote quick_remote = {.infrared = infrared, .view = view};
    view_set_context(view, &quick_remote);
    view_set_orientation(view, ViewOrientationVertical);
    view_set_draw_callback(view, infrared_quick_remote_draw);
    view_set_input_callback(view, infrared_quick_remote_input);
    view_allocate_model(view, ViewModelTypeLocking, sizeof(InfraredQuickRemoteModel));
    with_view_model(
        view,
        InfraredQuickRemoteModel * model,
        {
            model->remote = infrared->remote;
            model->selected = 0;
            model->title_scroll = 0;
            model->command_scroll = 0;
            model->send_failed = false;
        },
        false);

    ViewDispatcher* dispatcher = infrared->view_dispatcher;
    view_dispatcher_add_view(dispatcher, InfraredViewQuickRemote, view);
    view_dispatcher_attach_to_gui(dispatcher, infrared->gui, ViewDispatcherTypeFullscreen);
    view_dispatcher_switch_to_view(dispatcher, InfraredViewQuickRemote);
    FuriEventLoopTimer* scroll_timer = furi_event_loop_timer_alloc(
        view_dispatcher_get_event_loop(dispatcher),
        infrared_quick_remote_scroll,
        FuriEventLoopTimerTypePeriodic,
        view);
    furi_event_loop_timer_start(scroll_timer, furi_ms_to_ticks(INFRARED_QUICK_SCROLL_MS));
    view_dispatcher_run(dispatcher);
    furi_event_loop_timer_free(scroll_timer);
    view_dispatcher_remove_view(dispatcher, InfraredViewQuickRemote);
    view_free(view);
}
