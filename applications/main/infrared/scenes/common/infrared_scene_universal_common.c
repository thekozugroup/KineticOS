#include "infrared_scene_universal_common.h"
#include "../../infrared_remote_draw.h"

#include <dolphin/dolphin.h>

#pragma pack(push, 1)
typedef union {
    uint32_t packed_value;
    struct {
        bool is_paused;
        uint8_t padding;
        uint16_t signal_index;
    };
} InfraredSceneState;
#pragma pack(pop)

static void
    infrared_scene_universal_common_item_callback(void* context, uint32_t index, InputType type) {
    InfraredApp* infrared = context;
    if(type == InputTypeShort) {
        uint32_t event = infrared_custom_event_pack(InfraredCustomEventTypeButtonSelected, index);
        view_dispatcher_send_custom_event(infrared->view_dispatcher, event);
    }
}

#define INFRARED_KINETIC_PRESET_MAX_BUTTONS 8U

typedef struct {
    const char* title;
    size_t selected;
    size_t first_row;
    size_t button_count;
    bool ok_down;
    struct {
        const Icon* icon;
        const char* label;
    } buttons[INFRARED_KINETIC_PRESET_MAX_BUTTONS];
} InfraredKineticPresetModel;

static void infrared_kinetic_preset_draw(Canvas* canvas, void* context) {
    const InfraredKineticPresetModel* model = context;
    const uint8_t column_width = canvas_width(canvas) / 2;
    const size_t rows = (model->button_count + 1) / 2;
    const size_t first = model->first_row * 2;
    const size_t last = MIN(model->button_count, first + (size_t)InfraredRemoteGridRows * 2);

    canvas_clear(canvas);
    infrared_remote_draw_title(canvas, model->title);

    // Same grid as saved remotes: three visible rows, scrolling when a preset has more.
    canvas_set_bitmap_mode(canvas, true);
    for(size_t i = first; i < last; ++i) {
        const uint8_t center_x = (i % 2) * column_width + column_width / 2;
        const uint8_t y = InfraredRemoteGridTop + ((i - first) / 2) * InfraredRemoteRowPitch;
        infrared_remote_draw_button(
            canvas, center_x, y, model->buttons[i].icon, i == model->selected);
    }
    canvas_set_bitmap_mode(canvas, false);

    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(
        canvas,
        InfraredRemoteMargin,
        InfraredRemoteLabelBaseline,
        model->buttons[model->selected].label);
    if(rows > InfraredRemoteGridRows) {
        char position[12];
        snprintf(position, sizeof(position), "%zu/%zu", model->selected + 1, model->button_count);
        canvas_draw_str(canvas, InfraredRemoteMargin, InfraredRemoteFooterY + 9, position);
    }
    canvas_draw_icon(
        canvas, InfraredRemoteFooterCenterX, InfraredRemoteFooterY, &I_KineticActionSend_12x12);
    canvas_draw_icon(
        canvas, InfraredRemoteFooterRightX, InfraredRemoteFooterY, &I_KineticActionBack_12x12);
}

static bool infrared_kinetic_preset_input(InputEvent* event, void* context) {
    InfraredApp* infrared = context;
    if(event->key == InputKeyBack) return false;

    View* view = infrared->kinetic_preset_view;
    InfraredKineticPresetModel* model = view_get_model(view);
    const size_t previous = model->selected;
    if(event->key == InputKeyOk) {
        if(event->type == InputTypePress || event->type == InputTypeRelease) {
            model->ok_down = event->type == InputTypePress;
        }
    } else if(!model->ok_down && (event->type == InputTypeShort || event->type == InputTypeRepeat)) {
        switch(event->key) {
        case InputKeyUp:
            if(previous >= 2) model->selected -= 2;
            break;
        case InputKeyDown:
            if(previous + 2 < model->button_count) model->selected += 2;
            break;
        case InputKeyLeft:
            if(previous % 2 == 1) --model->selected;
            break;
        case InputKeyRight:
            if(previous % 2 == 0) ++model->selected;
            break;
        default:
            break;
        }
        const size_t row = model->selected / 2;
        if(row < model->first_row) {
            model->first_row = row;
        } else if(row >= model->first_row + InfraredRemoteGridRows) {
            model->first_row = row - InfraredRemoteGridRows + 1;
        }
    }
    const size_t selected = model->selected;
    view_commit_model(view, selected != previous);

    if(event->key == InputKeyOk) {
        infrared_scene_universal_common_item_callback(infrared, selected, event->type);
    }
    return true;
}

static View* infrared_kinetic_preset_alloc(
    InfraredApp* infrared,
    const InfraredUniversalButton* buttons,
    size_t button_count,
    const char* title) {
    furi_assert(
        button_count >= 2 && button_count <= INFRARED_KINETIC_PRESET_MAX_BUTTONS &&
        button_count % 2 == 0);
    View* view = view_alloc();
    view_set_context(view, infrared);
    view_set_draw_callback(view, infrared_kinetic_preset_draw);
    view_set_input_callback(view, infrared_kinetic_preset_input);
    view_allocate_model(view, ViewModelTypeLocking, sizeof(InfraredKineticPresetModel));
    InfraredKineticPresetModel* model = view_get_model(view);
    model->title = title;
    model->selected = 0;
    model->first_row = 0;
    model->button_count = button_count;
    model->ok_down = false;
    for(size_t i = 0; i < button_count; ++i) {
        model->buttons[i].icon = buttons[i].kinetic_icon;
        model->buttons[i].label = buttons[i].label;
    }
    view_commit_model(view, false);
    return view;
}

void infrared_scene_universal_common_add_buttons(
    InfraredApp* infrared,
    const InfraredUniversalButton* buttons,
    size_t button_count,
    size_t stock_rows,
    const char* title) {
    ButtonPanel* panel = infrared->button_panel;
    const bool use_grid = infrared->kinetic_remotes || stock_rows == 0;
    if(use_grid) {
        infrared->kinetic_preset_view =
            infrared_kinetic_preset_alloc(infrared, buttons, button_count, title);
    } else {
        button_panel_reserve(panel, 2, stock_rows);
    }

    for(size_t i = 0; i < button_count; ++i) {
        const InfraredUniversalButton* button = &buttons[i];
        if(!use_grid) {
            button_panel_add_item(
                panel,
                i,
                button->column,
                button->row,
                button->x,
                button->y,
                button->icon,
                button->selected_icon,
                infrared_scene_universal_common_item_callback,
                infrared);
        }
        infrared_brute_force_add_record(infrared->brute_force, i, button->record);
    }
}

static void infrared_scene_universal_common_progress_input_callback(
    void* context,
    InfraredProgressViewInput input) {
    InfraredApp* infrared = context;
    uint32_t event = infrared_custom_event_pack(InfraredCustomEventTypePopupInput, input);
    view_dispatcher_send_custom_event(infrared->view_dispatcher, event);
}

static void
    infrared_scene_universal_common_show_popup(InfraredApp* infrared, uint32_t record_count) {
    ViewStack* view_stack = infrared->view_stack;
    InfraredProgressView* progress = infrared->progress;
    infrared_progress_view_set_progress_total(progress, record_count);
    infrared_progress_view_set_input_callback(
        progress, infrared_scene_universal_common_progress_input_callback, infrared);
    view_stack_add_view(view_stack, infrared_progress_view_get_view(progress));
    infrared_play_notification_message(infrared, InfraredNotificationMessageBlinkStartSend);
}

static void infrared_scene_universal_common_hide_popup(InfraredApp* infrared) {
    ViewStack* view_stack = infrared->view_stack;
    InfraredProgressView* progress = infrared->progress;
    view_stack_remove_view(view_stack, infrared_progress_view_get_view(progress));
    infrared_play_notification_message(infrared, InfraredNotificationMessageBlinkStop);
}

static int32_t infrared_scene_universal_common_task_callback(void* context) {
    InfraredApp* infrared = context;
    const InfraredErrorCode error = infrared_brute_force_calculate_messages(infrared->brute_force);
    view_dispatcher_send_custom_event(
        infrared->view_dispatcher,
        infrared_custom_event_pack(InfraredCustomEventTypeTaskFinished, 0));

    return error;
}

void infrared_scene_universal_common_on_enter(void* context) {
    InfraredApp* infrared = context;
    view_set_orientation(view_stack_get_view(infrared->view_stack), ViewOrientationVertical);
    View* grid = infrared->kinetic_preset_view;
    View* panel = grid ? grid : button_panel_get_view(infrared->button_panel);
    view_stack_add_view(infrared->view_stack, panel);

    // Load universal remote data in background
    infrared_blocking_task_start(infrared, infrared_scene_universal_common_task_callback);
}

static void infrared_scene_universal_common_handle_popup_input(
    InfraredApp* infrared,
    InfraredProgressViewInput input) {
    InfraredBruteForce* brute_force = infrared->brute_force;
    SceneManager* scene_manager = infrared->scene_manager;
    uint32_t scene_id = scene_manager_get_current_scene(infrared->scene_manager);
    switch(input) {
    case InfraredProgressViewInputStop: {
        infrared_brute_force_stop(brute_force);
        infrared_scene_universal_common_hide_popup(infrared);
        break;
    }

    case InfraredProgressViewInputPause: {
        infrared_play_notification_message(infrared, InfraredNotificationMessageBlinkStop);
        infrared_progress_view_set_paused(infrared->progress, true);
        InfraredSceneState scene_state = {
            .packed_value = scene_manager_get_scene_state(scene_manager, scene_id)};
        scene_state.is_paused = true;
        if(scene_state.signal_index)
            scene_state.signal_index--; // when running, the state stores the next index
        scene_manager_set_scene_state(scene_manager, scene_id, scene_state.packed_value);
        break;
    }

    case InfraredProgressViewInputResume: {
        infrared_play_notification_message(infrared, InfraredNotificationMessageBlinkStartSend);
        infrared_progress_view_set_paused(infrared->progress, false);
        InfraredSceneState scene_state = {
            .packed_value = scene_manager_get_scene_state(scene_manager, scene_id)};
        scene_state.is_paused = false;
        scene_manager_set_scene_state(scene_manager, scene_id, scene_state.packed_value);
        break;
    }

    case InfraredProgressViewInputNextSignal: {
        InfraredSceneState scene_state = {
            .packed_value = scene_manager_get_scene_state(scene_manager, scene_id)};
        scene_state.signal_index++;
        if(infrared_progress_view_set_progress(infrared->progress, scene_state.signal_index + 1))
            scene_manager_set_scene_state(scene_manager, scene_id, scene_state.packed_value);
        break;
    }

    case InfraredProgressViewInputPreviousSignal: {
        InfraredSceneState scene_state = {
            .packed_value = scene_manager_get_scene_state(scene_manager, scene_id)};
        if(scene_state.signal_index) {
            scene_state.signal_index--;
            if(infrared_progress_view_set_progress(
                   infrared->progress, scene_state.signal_index + 1))
                scene_manager_set_scene_state(scene_manager, scene_id, scene_state.packed_value);
        }
        break;
    }

    case InfraredProgressViewInputSendSingle: {
        InfraredSceneState scene_state = {
            .packed_value = scene_manager_get_scene_state(scene_manager, scene_id)};
        infrared_play_notification_message(infrared, InfraredNotificationMessageBlinkStartSend);
        infrared_brute_force_send(infrared->brute_force, scene_state.signal_index);
        infrared_play_notification_message(infrared, InfraredNotificationMessageBlinkStop);
        break;
    }

    default:
        furi_crash();
    }
}

bool infrared_scene_universal_common_on_event(void* context, SceneManagerEvent event) {
    InfraredApp* infrared = context;
    SceneManager* scene_manager = infrared->scene_manager;
    InfraredBruteForce* brute_force = infrared->brute_force;
    uint32_t scene_id = scene_manager_get_current_scene(infrared->scene_manager);
    bool consumed = false;

    if(infrared_brute_force_is_started(brute_force)) {
        if(event.type == SceneManagerEventTypeTick) {
            InfraredSceneState scene_state = {
                .packed_value = scene_manager_get_scene_state(scene_manager, scene_id)};

            if(!scene_state.is_paused) {
                bool success = infrared_brute_force_send(brute_force, scene_state.signal_index);
                if(success) {
                    success = infrared_progress_view_set_progress(
                        infrared->progress, scene_state.signal_index + 1);
                    scene_state.signal_index++;
                    scene_manager_set_scene_state(
                        scene_manager, scene_id, scene_state.packed_value);
                }
                if(!success) {
                    infrared_brute_force_stop(brute_force);
                    infrared_scene_universal_common_hide_popup(infrared);
                }
                consumed = true;
            }
        } else if(event.type == SceneManagerEventTypeCustom) {
            uint16_t event_type;
            int16_t event_value;
            infrared_custom_event_unpack(event.event, &event_type, &event_value);
            if(event_type == InfraredCustomEventTypePopupInput) {
                infrared_scene_universal_common_handle_popup_input(infrared, event_value);
                consumed = true;
            }
        }
    } else {
        if(event.type == SceneManagerEventTypeBack) {
            scene_manager_previous_scene(scene_manager);
            consumed = true;
        } else if(event.type == SceneManagerEventTypeCustom) {
            uint16_t event_type;
            int16_t event_value;
            infrared_custom_event_unpack(event.event, &event_type, &event_value);

            if(event_type == InfraredCustomEventTypeButtonSelected) {
                uint32_t record_count;
                if(infrared_brute_force_start(brute_force, event_value, &record_count)) {
                    scene_manager_set_scene_state(infrared->scene_manager, scene_id, 0);
                    dolphin_deed(DolphinDeedIrSend);
                    infrared_scene_universal_common_show_popup(infrared, record_count);
                } else {
                    scene_manager_next_scene(scene_manager, InfraredSceneErrorDatabases);
                }
            } else if(event_type == InfraredCustomEventTypeTaskFinished) {
                const InfraredErrorCode task_error = infrared_blocking_task_finalize(infrared);

                if(INFRARED_ERROR_PRESENT(task_error)) {
                    scene_manager_next_scene(infrared->scene_manager, InfraredSceneErrorDatabases);
                } else {
                    view_dispatcher_switch_to_view(infrared->view_dispatcher, InfraredViewStack);
                }
            }
            consumed = true;
        }
    }

    return consumed;
}

void infrared_scene_universal_common_on_exit(void* context) {
    InfraredApp* infrared = context;
    View* grid = infrared->kinetic_preset_view;
    if(grid && infrared_brute_force_is_started(infrared->brute_force)) {
        infrared_brute_force_stop(infrared->brute_force);
        infrared_scene_universal_common_hide_popup(infrared);
    }
    View* panel = grid ? grid : button_panel_get_view(infrared->button_panel);
    view_stack_remove_view(infrared->view_stack, panel);
    infrared_brute_force_reset(infrared->brute_force);
    if(grid) {
        view_free(grid);
        infrared->kinetic_preset_view = NULL;
    } else {
        button_panel_reset(infrared->button_panel);
    }
}
