#include "infrared_app_i.h"
#include "infrared_remote_draw.h"

#include <furi.h>
#include <gui/elements.h>
#include <math.h>
#include <string.h>
#include <strings.h>

#define INFRARED_QUICK_COLUMNS 2U
#define INFRARED_QUICK_ROWS    ((size_t)InfraredRemoteGridRows)
#define INFRARED_QUICK_ROW_H   ((size_t)InfraredRemoteRowPitch)
#define INFRARED_QUICK_TOP     ((size_t)InfraredRemoteGridTop)

#define INFRARED_QUICK_SCROLL_MS    250U
#define INFRARED_QUICK_SCROLL_DELAY 3U

typedef enum {
    InfraredQuickRemoteResultNone,
    InfraredQuickRemoteResultSent,
    InfraredQuickRemoteResultFailed,
} InfraredQuickRemoteResult;

typedef struct {
    const InfraredRemote* remote;
    size_t selected;
    size_t first_row;
    size_t title_scroll;
    size_t command_scroll;
    InfraredQuickRemoteResult result;
} InfraredQuickRemoteModel;

typedef struct {
    InfraredApp* infrared;
    View* view;
} InfraredQuickRemote;

// Kinetic portrait Saved list: 5 rows of 58 x 15 pills from y = 22 at a 16 px pitch.
#define INFRARED_SAVED_MAX     64U
#define INFRARED_SAVED_ROWS    5U
#define INFRARED_SAVED_TOP     22
#define INFRARED_SAVED_PITCH   16
#define INFRARED_SAVED_ROW_H   15
#define INFRARED_SAVED_LABEL_X 6
#define INFRARED_SAVED_LABEL_W 51U

typedef struct {
    FuriString* names[INFRARED_SAVED_MAX];
    size_t count;
} InfraredSavedRemotes;

typedef struct {
    const InfraredSavedRemotes* saved;
    size_t selected;
    size_t first;
} InfraredSavedRemotesModel;

typedef struct {
    InfraredApp* infrared;
    View* view;
    const InfraredSavedRemotes* saved;
    bool chosen;
} InfraredSavedRemotesList;

static const Icon* infrared_quick_remote_icon(const char* name) {
    static const struct {
        const Icon* icon;
        const char* names[8];
    } icons[] = {
        {&I_KineticRemote_power_24x24,
         {"power", "pwr", "on", "poweron", "pwron", "powertoggle", "on/off", "onoff"}},
        {&I_KineticRemote_power_off_24x24, {"off", "poweroff", "pwroff", "turnoff"}},
        {&I_KineticRemote_volume_3_24x24,
         {"volup", "volumeup", "vol+", "volume+", "volplus", "volumeplus"}},
        {&I_KineticRemote_volume_1_24x24,
         {"voldn",
          "voldown",
          "volumedn",
          "volumedown",
          "vol-",
          "volume-",
          "volminus",
          "volumeminus"}},
        {&I_KineticRemote_volume_x_24x24, {"mute", "volmute", "volumemute", "mutetoggle"}},
        {&I_KineticRemote_chevron_up_2_24x24,
         {"chnext", "chup", "ch+", "channelnext", "channelup", "channel+"}},
        {&I_KineticRemote_chevron_down_2_24x24,
         {"chprev", "chdn", "chdown", "ch-", "channelprev", "channeldn", "channeldown", "channel-"}},
        {&I_KineticRemote_arrow_up_24x24, {"up", "arrowup", "uparrow", "cursorup", "dpadup"}},
        {&I_KineticRemote_arrow_down_24x24,
         {"down", "arrowdown", "downarrow", "cursordown", "dpaddown"}},
        {&I_KineticRemote_arrow_left_24x24,
         {"left", "arrowleft", "leftarrow", "cursorleft", "dpadleft"}},
        {&I_KineticRemote_arrow_right_24x24,
         {"right", "arrowright", "rightarrow", "cursorright", "dpadright"}},
        {&I_KineticRemote_check_24x24, {"ok", "enter", "select", "confirm"}},
        {&I_KineticRemote_corner_up_left_24x24, {"back", "return", "exit"}},
        {&I_KineticRemote_menu_24x24, {"menu", "settings", "options"}},
        {&I_KineticRemote_home_24x24, {"home"}},
        {&I_KineticRemote_login_24x24,
         {"input", "source", "inputselect", "tvinput", "av", "hdmi"}},
        {&I_KineticRemote_circle_info_24x24, {"info", "display"}},
        {&I_KineticRemote_bulletlist_24x24, {"guide", "epg"}},
        {&I_KineticRemote_play_24x24, {"play", "playpause", "play/pause"}},
        {&I_KineticRemote_pause_solid_24x24, {"pause"}},
        {&I_KineticRemote_stop_solid_24x24, {"stop"}},
        {&I_KineticRemote_circle_24x24, {"record", "rec"}},
        {&I_KineticRemote_arrow_bar_right_24x24,
         {"next", "nexttrack", "tracknext", "skipnext", "skipforward"}},
        {&I_KineticRemote_arrow_bar_left_24x24,
         {"prev", "previous", "prevtrack", "previoustrack", "trackprev", "skipprev", "skipback"}},
        {&I_KineticRemote_chevron_right_2_24x24, {"fastforward", "forward", "ff", "fwd", "ffwd"}},
        {&I_KineticRemote_chevron_left_2_24x24, {"rewind", "rew", "rw", "rwd"}},
        {&I_KineticRemote_snowflake_solid_24x24, {"coolhi", "coolhigh"}},
        {&I_KineticRemote_snowflake_24x24, {"cool", "coollo", "coollow"}},
        {&I_KineticRemote_sun_solid_24x24, {"heathi", "heathigh"}},
        {&I_KineticRemote_sun_24x24, {"heat", "heatlo", "heatlow"}},
        {&I_KineticRemote_waves_arrow_down_24x24, {"dh", "dry", "dehumidify"}},
    };
    const Icon* fallback = &I_KineticRemote_circle_question_24x24;
    char key[INFRARED_MAX_BUTTON_NAME_LENGTH + 1];
    size_t length = 0;
    const char* end = name + strlen(name);
    while(end > name && strchr(" _\t", end[-1]))
        --end;

    // A trailing minus means decrease, while an internal hyphen separates words.
    for(; name < end; ++name) {
        if(strchr(" _\t", *name) || (*name == '-' && name + 1 < end)) continue;
        if(length == sizeof(key) - 1) return fallback;
        key[length++] = *name;
    }
    key[length] = '\0';

    for(size_t i = 0; i < COUNT_OF(icons); ++i) {
        for(size_t j = 0; j < COUNT_OF(icons[i].names) && icons[i].names[j]; ++j) {
            if(strcasecmp(key, icons[i].names[j]) == 0) return icons[i].icon;
        }
    }
    return fallback;
}

static size_t infrared_quick_remote_scroll_offset(size_t steps) {
    return MAX(steps, INFRARED_QUICK_SCROLL_DELAY) - INFRARED_QUICK_SCROLL_DELAY;
}

static void infrared_quick_remote_draw(Canvas* canvas, void* context) {
    const InfraredQuickRemoteModel* model = context;
    const size_t count = infrared_remote_get_signal_count(model->remote);
    const size_t first = model->first_row * INFRARED_QUICK_COLUMNS;
    const size_t row_count = (count + INFRARED_QUICK_COLUMNS - 1) / INFRARED_QUICK_COLUMNS;
    const uint8_t column_width = canvas_width(canvas) / INFRARED_QUICK_COLUMNS;
    const size_t title_scroll = infrared_quick_remote_scroll_offset(model->title_scroll);
    const size_t command_scroll = infrared_quick_remote_scroll_offset(model->command_scroll);

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    FuriString* label = furi_string_alloc_set(infrared_remote_get_name(model->remote));
    elements_scrollable_text_line(
        canvas, InfraredRemoteMargin, 12, InfraredRemoteColumn, label, title_scroll, false);
    infrared_remote_draw_rule(canvas);

    canvas_set_bitmap_mode(canvas, true);
    for(size_t i = first; i < MIN(count, first + INFRARED_QUICK_ROWS * INFRARED_QUICK_COLUMNS);
        ++i) {
        const uint8_t center_x = (i % INFRARED_QUICK_COLUMNS) * column_width + column_width / 2;
        const uint8_t y =
            INFRARED_QUICK_TOP + ((i - first) / INFRARED_QUICK_COLUMNS) * INFRARED_QUICK_ROW_H;
        const char* name = infrared_remote_get_signal_name(model->remote, i);
        const Icon* icon = infrared_quick_remote_icon(name);
        infrared_remote_draw_button(canvas, center_x, y, icon, i == model->selected);
    }
    canvas_set_bitmap_mode(canvas, false);

    // The focused command is named below the grid, inside the 56 px content column.
    canvas_set_font(canvas, FontSecondary);
    furi_string_set(label, infrared_remote_get_signal_name(model->remote, model->selected));
    elements_scrollable_text_line(
        canvas,
        InfraredRemoteMargin,
        InfraredRemoteLabelBaseline,
        InfraredRemoteColumn,
        label,
        command_scroll,
        false);
    furi_string_free(label);

    // Left footer slot: a one-word result, otherwise the position in a scrolling grid.
    const uint8_t slot_baseline = InfraredRemoteFooterY + 9;
    if(model->result == InfraredQuickRemoteResultSent) {
        canvas_draw_str(canvas, InfraredRemoteMargin, slot_baseline, "Sent");
    } else if(model->result == InfraredQuickRemoteResultFailed) {
        canvas_draw_str(canvas, InfraredRemoteMargin, slot_baseline, "Failed");
    } else if(row_count > INFRARED_QUICK_ROWS) {
        char position[24];
        snprintf(position, sizeof(position), "%zu/%zu", model->selected + 1, count);
        canvas_draw_str(canvas, InfraredRemoteMargin, slot_baseline, position);
    }
    canvas_draw_icon(
        canvas, InfraredRemoteFooterCenterX, InfraredRemoteFooterY, &I_KineticActionSend_12x12);
    canvas_draw_icon(
        canvas, InfraredRemoteFooterRightX, InfraredRemoteFooterY, &I_KineticActionBack_12x12);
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

static size_t infrared_quick_remote_next_selection(size_t selected, size_t count, InputKey key) {
    const size_t column = selected % INFRARED_QUICK_COLUMNS;
    switch(key) {
    case InputKeyUp:
        if(selected >= INFRARED_QUICK_COLUMNS) return selected - INFRARED_QUICK_COLUMNS;
        break;
    case InputKeyDown: {
        const size_t next_row = selected - column + INFRARED_QUICK_COLUMNS;
        if(next_row < count) return MIN(next_row + column, count - 1);
        break;
    }
    case InputKeyLeft:
        if(column > 0) return selected - 1;
        break;
    case InputKeyRight:
        if(column + 1 < INFRARED_QUICK_COLUMNS && selected + 1 < count) return selected + 1;
        break;
    default:
        break;
    }
    return selected;
}

static bool infrared_quick_remote_input(InputEvent* event, void* context) {
    InfraredQuickRemote* quick_remote = context;
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;

    if(event->key == InputKeyUp || event->key == InputKeyDown || event->key == InputKeyLeft ||
       event->key == InputKeyRight) {
        with_view_model(
            quick_remote->view,
            InfraredQuickRemoteModel * model,
            {
                const size_t count = infrared_remote_get_signal_count(model->remote);
                const size_t selected =
                    infrared_quick_remote_next_selection(model->selected, count, event->key);
                if(selected != model->selected) model->command_scroll = 0;
                model->selected = selected;
                const size_t row = selected / INFRARED_QUICK_COLUMNS;
                if(row < model->first_row) {
                    model->first_row = row;
                } else if(row >= model->first_row + INFRARED_QUICK_ROWS) {
                    model->first_row = row - INFRARED_QUICK_ROWS + 1;
                }
                model->result = InfraredQuickRemoteResultNone;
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
        {
            model->result = sent ? InfraredQuickRemoteResultSent : InfraredQuickRemoteResultFailed;
        },
        true);
    return true;
}

static uint32_t infrared_quick_remote_back(void* context) {
    UNUSED(context);
    return VIEW_NONE;
}

static int infrared_saved_remotes_compare(const FuriString* name, const char* other) {
    const int order = strcasecmp(furi_string_get_cstr(name), other);
    return order ? order : strcmp(furi_string_get_cstr(name), other);
}

// Lists saved remotes by name only: no folders, dotfiles, or file extensions reach the UI.
static void infrared_saved_remotes_scan(InfraredApp* infrared, InfraredSavedRemotes* saved) {
    const size_t extension_length = strlen(INFRARED_APP_EXTENSION);
    File* directory = storage_file_alloc(infrared->storage);
    if(storage_dir_open(directory, INFRARED_APP_FOLDER)) {
        FileInfo info;
        char name[256];
        while(saved->count < INFRARED_SAVED_MAX &&
              storage_dir_read(directory, &info, name, sizeof(name))) {
            if(file_info_is_dir(&info) || name[0] == '.') continue;
            const size_t length = strlen(name);
            if(length <= extension_length ||
               strcasecmp(name + length - extension_length, INFRARED_APP_EXTENSION) != 0) {
                continue;
            }
            name[length - extension_length] = '\0';

            size_t index = saved->count;
            while(index > 0 && infrared_saved_remotes_compare(saved->names[index - 1], name) > 0) {
                saved->names[index] = saved->names[index - 1];
                --index;
            }
            saved->names[index] = furi_string_alloc_set(name);
            ++saved->count;
        }
    }
    storage_dir_close(directory);
    storage_file_free(directory);
}

static void infrared_saved_remotes_draw(Canvas* canvas, void* context) {
    const InfraredSavedRemotesModel* model = context;
    const InfraredSavedRemotes* saved = model->saved;
    canvas_clear(canvas);
    infrared_remote_draw_title(canvas, "Saved");

    if(saved->count == 0) {
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 32, 48, AlignCenter, AlignBottom, "No remotes");
        canvas_set_font(canvas, FontSecondary);
        elements_multiline_text_aligned(
            canvas, 32, 58, AlignCenter, AlignTop, "Learn one in\nSignal Lock");
        canvas_draw_icon(
            canvas, InfraredRemoteFooterRightX, InfraredRemoteFooterY, &I_KineticActionBack_12x12);
        return;
    }

    FuriString* label = furi_string_alloc();
    const size_t last = MIN(saved->count, model->first + INFRARED_SAVED_ROWS);
    for(size_t i = model->first; i < last; ++i) {
        const int32_t y = INFRARED_SAVED_TOP + (int32_t)(i - model->first) * INFRARED_SAVED_PITCH;
        if(i == model->selected) {
            canvas_draw_rbox(canvas, 3, y, 58, INFRARED_SAVED_ROW_H, 4);
            canvas_set_color(canvas, ColorWhite);
        }
        furi_string_set(label, saved->names[i]);
        canvas_set_font(canvas, FontPrimary);
        if(canvas_string_width(canvas, furi_string_get_cstr(label)) > INFRARED_SAVED_LABEL_W) {
            canvas_set_font(canvas, FontSecondary);
            elements_string_fit_width(canvas, label, INFRARED_SAVED_LABEL_W);
        }
        canvas_draw_str_aligned(
            canvas,
            INFRARED_SAVED_LABEL_X,
            y + INFRARED_SAVED_ROW_H / 2,
            AlignLeft,
            AlignCenter,
            furi_string_get_cstr(label));
        canvas_set_color(canvas, ColorBlack);
    }
    furi_string_free(label);

    if(saved->count > INFRARED_SAVED_ROWS) {
        // Subtle 2 px thumb beside the rows, plus the position in the left footer slot.
        const size_t track = INFRARED_SAVED_ROWS * INFRARED_SAVED_PITCH - 1;
        const size_t thumb = MAX(track * INFRARED_SAVED_ROWS / saved->count, (size_t)6);
        const size_t offset =
            (track - thumb) * model->first / (saved->count - INFRARED_SAVED_ROWS);
        canvas_draw_box(canvas, 62, INFRARED_SAVED_TOP + offset, 2, thumb);

        char position[12];
        snprintf(position, sizeof(position), "%zu/%zu", model->selected + 1, saved->count);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, InfraredRemoteMargin, InfraredRemoteFooterY + 9, position);
    }
    canvas_draw_icon(
        canvas, InfraredRemoteFooterCenterX, InfraredRemoteFooterY, &I_KineticActionNext_12x12);
    canvas_draw_icon(
        canvas, InfraredRemoteFooterRightX, InfraredRemoteFooterY, &I_KineticActionBack_12x12);
}

static bool infrared_saved_remotes_input(InputEvent* event, void* context) {
    InfraredSavedRemotesList* list = context;
    const size_t count = list->saved->count;
    if((event->type == InputTypeShort || event->type == InputTypeRepeat) &&
       (event->key == InputKeyUp || event->key == InputKeyDown)) {
        if(count == 0) return true;
        with_view_model(
            list->view,
            InfraredSavedRemotesModel * model,
            {
                // Moving past either end wraps to the other end.
                if(event->key == InputKeyUp) {
                    model->selected = (model->selected + count - 1) % count;
                } else {
                    model->selected = (model->selected + 1) % count;
                }
                if(model->selected < model->first) {
                    model->first = model->selected;
                } else if(model->selected >= model->first + INFRARED_SAVED_ROWS) {
                    model->first = model->selected - INFRARED_SAVED_ROWS + 1;
                }
            },
            true);
        return true;
    }
    if(event->key != InputKeyOk || event->type != InputTypeShort) return false;
    if(count == 0) return true;

    size_t selected;
    with_view_model(
        list->view, InfraredSavedRemotesModel * model, { selected = model->selected; }, false);
    furi_string_printf(
        list->infrared->file_path,
        "%s/%s%s",
        INFRARED_APP_FOLDER,
        furi_string_get_cstr(list->saved->names[selected]),
        INFRARED_APP_EXTENSION);
    list->chosen = true;
    view_dispatcher_switch_to_view(list->infrared->view_dispatcher, VIEW_NONE);
    return true;
}

// Shows the Saved list until a remote is chosen (true) or Back leaves it (false).
static bool infrared_saved_remotes_pick(InfraredSavedRemotesList* list) {
    ViewDispatcher* dispatcher = list->infrared->view_dispatcher;
    list->chosen = false;
    view_dispatcher_add_view(dispatcher, InfraredViewQuickRemote, list->view);
    view_dispatcher_switch_to_view(dispatcher, InfraredViewQuickRemote);
    view_dispatcher_run(dispatcher);
    view_dispatcher_remove_view(dispatcher, InfraredViewQuickRemote);
    return list->chosen;
}

static bool infrared_quick_remote_load(InfraredApp* infrared) {
    InfraredErrorCode error =
        infrared_remote_load(infrared->remote, furi_string_get_cstr(infrared->file_path));
    if(INFRARED_ERROR_PRESENT(error)) {
        infrared_show_error_message(infrared, "Cannot open\nremote file");
    } else if(infrared_remote_get_signal_count(infrared->remote) == 0) {
        infrared_show_error_message(infrared, "Remote has\nno commands");
    } else {
        return true;
    }
    return false;
}

// Shows the button grid for the already-loaded remote until Back. Shared by the
// Saved list and the SD card database browser. The caller owns dispatcher attach.
void infrared_quick_remote_grid_run(InfraredApp* infrared) {
    ViewDispatcher* dispatcher = infrared->view_dispatcher;

    View* view = view_alloc();
    InfraredQuickRemote quick_remote = {.infrared = infrared, .view = view};
    view_set_context(view, &quick_remote);
    view_set_orientation(view, ViewOrientationVertical);
    view_set_draw_callback(view, infrared_quick_remote_draw);
    view_set_input_callback(view, infrared_quick_remote_input);
    view_set_previous_callback(view, infrared_quick_remote_back);
    view_allocate_model(view, ViewModelTypeLocking, sizeof(InfraredQuickRemoteModel));
    FuriEventLoopTimer* scroll_timer = furi_event_loop_timer_alloc(
        view_dispatcher_get_event_loop(dispatcher),
        infrared_quick_remote_scroll,
        FuriEventLoopTimerTypePeriodic,
        view);

    with_view_model(
        view,
        InfraredQuickRemoteModel * model,
        {
            model->remote = infrared->remote;
            model->selected = 0;
            model->first_row = 0;
            model->title_scroll = 0;
            model->command_scroll = 0;
            model->result = InfraredQuickRemoteResultNone;
        },
        false);
    view_dispatcher_add_view(dispatcher, InfraredViewQuickRemote, view);
    view_dispatcher_switch_to_view(dispatcher, InfraredViewQuickRemote);
    furi_event_loop_timer_start(scroll_timer, furi_ms_to_ticks(INFRARED_QUICK_SCROLL_MS));
    view_dispatcher_run(dispatcher);
    furi_event_loop_timer_stop(scroll_timer);
    view_dispatcher_remove_view(dispatcher, InfraredViewQuickRemote);

    furi_event_loop_timer_free(scroll_timer);
    view_free(view);
}

void infrared_quick_remote_run(InfraredApp* infrared) {
    ViewDispatcher* dispatcher = infrared->view_dispatcher;
    view_dispatcher_attach_to_gui(dispatcher, infrared->gui, ViewDispatcherTypeFullscreen);
    if(storage_sd_status(infrared->storage) != FSE_OK) {
        infrared_show_error_message(infrared, "SD card\nunavailable");
        return;
    }

    InfraredSavedRemotes* saved = malloc(sizeof(InfraredSavedRemotes));
    saved->count = 0;
    infrared_saved_remotes_scan(infrared, saved);

    View* list_view = view_alloc();
    InfraredSavedRemotesList list = {.infrared = infrared, .view = list_view, .saved = saved};
    view_set_context(list_view, &list);
    view_set_orientation(list_view, ViewOrientationVertical);
    view_set_draw_callback(list_view, infrared_saved_remotes_draw);
    view_set_input_callback(list_view, infrared_saved_remotes_input);
    view_set_previous_callback(list_view, infrared_quick_remote_back);
    view_allocate_model(list_view, ViewModelTypeLocking, sizeof(InfraredSavedRemotesModel));
    with_view_model(
        list_view,
        InfraredSavedRemotesModel * model,
        {
            model->saved = saved;
            model->selected = 0;
            model->first = 0;
        },
        false);

    // Back from the button grid returns to the Saved list; Back from the list leaves.
    while(infrared_saved_remotes_pick(&list)) {
        if(!infrared_quick_remote_load(infrared)) continue;
        infrared_quick_remote_grid_run(infrared);
    }

    view_free(list_view);
    for(size_t i = 0; i < saved->count; ++i) {
        furi_string_free(saved->names[i]);
    }
    free(saved);
    UNUSED(dispatcher);
}
