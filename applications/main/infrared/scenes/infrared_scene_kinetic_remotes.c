#include "../infrared_app_i.h"

#include <gui/elements.h>

static const struct {
    const char* label;
    InfraredScene scene;
} destinations[] = {
    {"Saved", InfraredSceneNum},
    {"TVs", InfraredSceneUniversalTV},
    {"Audio", InfraredSceneUniversalAudio},
    {"Projectors", InfraredSceneUniversalProjector},
    {"A/C", InfraredSceneUniversalAC},
};

typedef struct {
    InfraredApp* infrared;
    View* view;
    bool open_saved;
} InfraredKineticRemotes;

static void infrared_kinetic_remotes_draw(Canvas* canvas, void* model) {
    const size_t selected = *(const size_t*)model;
    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 5, 12, "Remotes");
    canvas_draw_line(canvas, 0, 16, 63, 16);

    canvas_set_font(canvas, FontSecondary);
    for(size_t i = 0; i < COUNT_OF(destinations); ++i) {
        const int32_t y = 20 + i * 18;
        if(i == selected) {
            elements_slightly_rounded_box(canvas, 3, y, 58, 16);
            canvas_set_color(canvas, ColorWhite);
            canvas_draw_icon(canvas, 54, y + 5, &I_ButtonRightSmall_3x5);
        }
        canvas_draw_str(canvas, 7, y + 11, destinations[i].label);
        canvas_set_color(canvas, ColorBlack);
    }

    canvas_draw_line(canvas, 0, 115, 63, 115);
    canvas_draw_str(canvas, 3, 125, "OK Open");
    canvas_draw_str_aligned(canvas, 61, 125, AlignRight, AlignBottom, "Back");
}

static bool infrared_kinetic_remotes_input(InputEvent* event, void* context) {
    InfraredKineticRemotes* hub = context;
    if((event->type == InputTypeShort || event->type == InputTypeRepeat) &&
       (event->key == InputKeyUp || event->key == InputKeyDown)) {
        with_view_model(
            hub->view,
            size_t * selected,
            {
                if(event->key == InputKeyUp && *selected > 0) {
                    --*selected;
                } else if(event->key == InputKeyDown && *selected + 1 < COUNT_OF(destinations)) {
                    ++*selected;
                }
            },
            true);
        return true;
    }
    if(event->key != InputKeyOk || event->type != InputTypeShort) return false;

    InfraredScene scene;
    with_view_model(
        hub->view, size_t * selected, { scene = destinations[*selected].scene; }, false);
    if(scene == InfraredSceneNum) {
        hub->open_saved = true;
        view_dispatcher_switch_to_view(hub->infrared->view_dispatcher, VIEW_NONE);
    } else {
        scene_manager_next_scene(hub->infrared->scene_manager, scene);
    }
    return true;
}

static bool infrared_kinetic_saved_back(void* context) {
    UNUSED(context);
    return false;
}

void infrared_kinetic_remotes_run(InfraredApp* infrared) {
    View* view = view_alloc();
    InfraredKineticRemotes hub = {.infrared = infrared, .view = view};
    view_set_context(view, &hub);
    view_set_orientation(view, ViewOrientationVertical);
    view_set_draw_callback(view, infrared_kinetic_remotes_draw);
    view_set_input_callback(view, infrared_kinetic_remotes_input);
    view_allocate_model(view, ViewModelTypeLocking, sizeof(size_t));
    with_view_model(view, size_t * selected, { *selected = 0; }, false);

    ViewDispatcher* dispatcher = infrared->view_dispatcher;
    infrared->kinetic_pause_hint = NULL;
    view_set_orientation(loading_get_view(infrared->loading), ViewOrientationVertical);
    view_dispatcher_add_view(dispatcher, InfraredViewKineticRemotes, view);
    view_dispatcher_attach_to_gui(dispatcher, infrared->gui, ViewDispatcherTypeFullscreen);
    scene_manager_next_scene(infrared->scene_manager, InfraredSceneKineticRemotes);

    while(true) {
        view_dispatcher_run(dispatcher);
        if(!hub.open_saved) break;
        hub.open_saved = false;

        // Saved attaches its dispatcher before running, so give it a fresh one.
        infrared->view_dispatcher = view_dispatcher_alloc();
        view_dispatcher_set_navigation_event_callback(
            infrared->view_dispatcher, infrared_kinetic_saved_back);
        infrared_quick_remote_run(infrared);
        view_dispatcher_free(infrared->view_dispatcher);
        infrared->view_dispatcher = dispatcher;

        view_dispatcher_switch_to_view(dispatcher, InfraredViewKineticRemotes);
    }

    // An exit signal can arrive while a preset database is loading.
    furi_thread_join(infrared->task_thread);
    scene_manager_stop(infrared->scene_manager);
    view_dispatcher_remove_view(dispatcher, InfraredViewKineticRemotes);
    view_free(view);
}

void infrared_scene_kinetic_remotes_on_enter(void* context) {
    InfraredApp* infrared = context;
    view_dispatcher_switch_to_view(infrared->view_dispatcher, InfraredViewKineticRemotes);
}

bool infrared_scene_kinetic_remotes_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}

void infrared_scene_kinetic_remotes_on_exit(void* context) {
    UNUSED(context);
}
