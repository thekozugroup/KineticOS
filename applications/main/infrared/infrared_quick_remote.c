#include "infrared_app_i.h"
#include "infrared_remote_draw.h"

#include <furi.h>
#include <gui/elements.h>
#include <gui/modules/file_browser.h>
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

typedef struct {
    ViewDispatcher* dispatcher;
    bool selected;
} InfraredQuickRemotePicker;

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

static uint32_t infrared_quick_remote_back(void* context) {
    UNUSED(context);
    return VIEW_NONE;
}

static void infrared_quick_remote_file_selected(void* context) {
    InfraredQuickRemotePicker* picker = context;
    picker->selected = true;
    view_dispatcher_switch_to_view(picker->dispatcher, VIEW_NONE);
}

static bool infrared_quick_remote_browse(InfraredApp* infrared) {
    ViewDispatcher* dispatcher = infrared->view_dispatcher;
    InfraredQuickRemotePicker picker = {.dispatcher = dispatcher};
    FileBrowser* browser = file_browser_alloc(infrared->file_path);
    View* view = file_browser_get_view(browser);
    view_set_orientation(view, ViewOrientationVertical);
    view_set_previous_callback(view, infrared_quick_remote_back);
    file_browser_configure(
        browser, INFRARED_APP_EXTENSION, INFRARED_APP_FOLDER, true, true, &I_ir_10px, true);
    file_browser_set_callback(browser, infrared_quick_remote_file_selected, &picker);

    view_dispatcher_add_view(dispatcher, InfraredViewQuickRemote, view);
    file_browser_start(browser, infrared->file_path);
    view_dispatcher_switch_to_view(dispatcher, InfraredViewQuickRemote);
    view_dispatcher_run(dispatcher);
    view_dispatcher_remove_view(dispatcher, InfraredViewQuickRemote);
    file_browser_stop(browser);
    file_browser_free(browser);

    return picker.selected;
}

static bool infrared_quick_remote_pick(InfraredApp* infrared) {
    bool selected = infrared_quick_remote_find_only_saved(infrared);
    if(!selected) furi_string_set(infrared->file_path, INFRARED_APP_FOLDER);
    while(storage_sd_status(infrared->storage) == FSE_OK) {
        FileInfo info;
        if(storage_common_stat(infrared->storage, INFRARED_APP_FOLDER, &info) != FSE_OK ||
           !file_info_is_dir(&info)) {
            infrared_show_error_message(infrared, "No saved\nremotes");
            return false;
        }
        if(!selected && !infrared_quick_remote_browse(infrared)) return false;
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
    ViewDispatcher* dispatcher = infrared->view_dispatcher;
    view_dispatcher_attach_to_gui(dispatcher, infrared->gui, ViewDispatcherTypeFullscreen);
    if(!infrared_quick_remote_pick(infrared)) return;

    View* view = view_alloc();
    InfraredQuickRemote quick_remote = {.infrared = infrared, .view = view};
    view_set_context(view, &quick_remote);
    view_set_orientation(view, ViewOrientationVertical);
    view_set_draw_callback(view, infrared_quick_remote_draw);
    view_set_input_callback(view, infrared_quick_remote_input);
    view_set_previous_callback(view, infrared_quick_remote_back);
    view_allocate_model(view, ViewModelTypeLocking, sizeof(InfraredQuickRemoteModel));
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
