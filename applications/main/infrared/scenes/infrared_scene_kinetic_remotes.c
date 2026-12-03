#include "../infrared_app_i.h"
#include "../infrared_remote_draw.h"

// KineticOS portrait Remotes hub. Categories map onto the SD card IR library
// under /ext/infrared/database: the five that ship a built-in universal remote
// offer "Universal Remote" or "From SD Card"; the rest open the SD library
// directly; "Other" browses every library folder.

#define KINETIC_HUB_ROWS       5
#define KINETIC_HUB_TOP        19
#define KINETIC_HUB_PITCH      15
#define KINETIC_HUB_ROW_H      14
#define KINETIC_HUB_LABEL_X    6

typedef enum {
    InfraredKineticHubActionNone,
    InfraredKineticHubActionSaved,
    InfraredKineticHubActionAskMenu, // ask Universal vs From SD Card for this category
    InfraredKineticHubActionUniversal, // run the built-in universal scene
    InfraredKineticHubActionBrowse, // browse one library folder
    InfraredKineticHubActionBrowseAll, // browse every library folder
} InfraredKineticHubAction;

typedef struct {
    const char* label;
    const char* folder; // NULL = no SD library folder
    bool has_universal;
    InfraredScene universal; // valid when has_universal
} InfraredKineticHubDestination;

static const InfraredKineticHubDestination destinations[] = {
    {"Saved", NULL, false, InfraredSceneNum},
    {"TVs", "tv", true, InfraredSceneUniversalTV},
    {"Audio", "audio", true, InfraredSceneUniversalAudio},
    {"A/C", "ac", true, InfraredSceneUniversalAC},
    {"Fans", "fan", true, InfraredSceneUniversalFan},
    {"Projectors", "projector", true, InfraredSceneUniversalProjector},
    {"Set-top", "settop", false, InfraredSceneNum},
    {"Media", "media", false, InfraredSceneNum},
    {"Cameras", "camera", false, InfraredSceneNum},
    {"Cars", "car", false, InfraredSceneNum},
    {"Computers", "pc", false, InfraredSceneNum},
    {"Other", NULL, false, InfraredSceneNum},
};

#define KINETIC_HUB_SAVED_INDEX   0
#define KINETIC_HUB_OTHER_INDEX   (COUNT_OF(destinations) - 1)

typedef struct {
    InfraredApp* infrared;
    View* view;
    InfraredKineticHubAction action;
    size_t action_index;
} InfraredKineticRemotes;

typedef struct {
    size_t selected;
    size_t first;
} InfraredKineticHubModel;

static void infrared_kinetic_remotes_render(Canvas* canvas, const InfraredKineticHubModel* model) {
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    infrared_remote_draw_title(canvas, "Remotes");

    canvas_set_font(canvas, FontSecondary);
    const size_t last = MIN(COUNT_OF(destinations), model->first + KINETIC_HUB_ROWS);
    for(size_t i = model->first; i < last; ++i) {
        const int32_t y = KINETIC_HUB_TOP + (int32_t)(i - model->first) * KINETIC_HUB_PITCH;
        if(i == model->selected) {
            canvas_draw_rbox(canvas, 2, y, 60, KINETIC_HUB_ROW_H, 4);
            canvas_set_color(canvas, ColorWhite);
            canvas_draw_icon(canvas, 54, y + 4, &I_ButtonRightSmall_3x5);
        }
        canvas_draw_str_aligned(
            canvas, KINETIC_HUB_LABEL_X, y + KINETIC_HUB_ROW_H / 2, AlignLeft, AlignCenter,
            destinations[i].label);
        canvas_set_color(canvas, ColorBlack);
    }

    if(COUNT_OF(destinations) > KINETIC_HUB_ROWS) {
        const size_t track = KINETIC_HUB_ROWS * KINETIC_HUB_PITCH - 1;
        const size_t thumb = MAX(track * KINETIC_HUB_ROWS / COUNT_OF(destinations), (size_t)6);
        const size_t offset =
            (track - thumb) * model->first / (COUNT_OF(destinations) - KINETIC_HUB_ROWS);
        canvas_draw_box(canvas, 62, KINETIC_HUB_TOP + offset, 2, thumb);
    }

    canvas_draw_icon(
        canvas, InfraredRemoteFooterCenterX, InfraredRemoteFooterY, &I_KineticActionNext_12x12);
    canvas_draw_icon(
        canvas, InfraredRemoteFooterRightX, InfraredRemoteFooterY, &I_KineticActionBack_12x12);
}

static void infrared_kinetic_remotes_draw_cb(Canvas* canvas, void* _model) {
    infrared_kinetic_remotes_render(canvas, (const InfraredKineticHubModel*)_model);
}

static bool infrared_kinetic_remotes_input(InputEvent* event, void* context) {
    InfraredKineticRemotes* hub = context;
    if((event->type == InputTypeShort || event->type == InputTypeRepeat) &&
       (event->key == InputKeyUp || event->key == InputKeyDown)) {
        with_view_model(
            hub->view,
            InfraredKineticHubModel * model,
            {
                // Moving past either end wraps to the other end.
                const size_t count = COUNT_OF(destinations);
                if(event->key == InputKeyUp) {
                    model->selected = (model->selected + count - 1) % count;
                } else {
                    model->selected = (model->selected + 1) % count;
                }
                if(model->selected < model->first) {
                    model->first = model->selected;
                } else if(model->selected >= model->first + KINETIC_HUB_ROWS) {
                    model->first = model->selected - KINETIC_HUB_ROWS + 1;
                }
            },
            true);
        return true;
    }
    if(event->key != InputKeyOk || event->type != InputTypeShort) return false;

    size_t index;
    with_view_model(
        hub->view, InfraredKineticHubModel * model, { index = model->selected; }, false);

    hub->action = InfraredKineticHubActionNone;
    hub->action_index = index;

    if(index == KINETIC_HUB_SAVED_INDEX) {
        hub->action = InfraredKineticHubActionSaved;
    } else if(index == KINETIC_HUB_OTHER_INDEX) {
        hub->action = InfraredKineticHubActionBrowseAll;
    } else if(destinations[index].has_universal) {
        hub->action = InfraredKineticHubActionAskMenu;
    } else {
        hub->action = InfraredKineticHubActionBrowse;
    }

    if(hub->action != InfraredKineticHubActionNone) {
        view_dispatcher_switch_to_view(hub->infrared->view_dispatcher, VIEW_NONE);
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
    view_set_draw_callback(view, infrared_kinetic_remotes_draw_cb);
    view_set_input_callback(view, infrared_kinetic_remotes_input);
    view_allocate_model(view, ViewModelTypeLocking, sizeof(InfraredKineticHubModel));
    with_view_model(
        view,
        InfraredKineticHubModel * model,
        {
            model->selected = 0;
            model->first = 0;
        },
        false);

    ViewDispatcher* dispatcher = infrared->view_dispatcher;
    view_set_orientation(loading_get_view(infrared->loading), ViewOrientationVertical);
    view_dispatcher_add_view(dispatcher, InfraredViewKineticRemotes, view);
    view_dispatcher_attach_to_gui(dispatcher, infrared->gui, ViewDispatcherTypeFullscreen);
    scene_manager_next_scene(infrared->scene_manager, InfraredSceneKineticRemotes);

    while(true) {
        hub.action = InfraredKineticHubActionNone;
        view_dispatcher_run(dispatcher);

        if(hub.action == InfraredKineticHubActionNone) {
            // Back from the hub itself leaves the app.
            break;
        }

        if(hub.action == InfraredKineticHubActionAskMenu) {
            // Menu on the hub dispatcher picks Universal or From SD Card.
            const int choice = infrared_kinetic_db_menu_run(
                infrared, dispatcher, destinations[hub.action_index].label, true);
            if(choice < 0) {
                hub.action = InfraredKineticHubActionNone; // Back out of the menu
            } else {
                hub.action = choice == 0 ? InfraredKineticHubActionUniversal
                                         : InfraredKineticHubActionBrowse;
            }
        }

        switch(hub.action) {
        case InfraredKineticHubActionNone:
        case InfraredKineticHubActionAskMenu: // resolved to another action above
            break;
        case InfraredKineticHubActionSaved: {
            // Saved attaches its dispatcher before running, so give it a fresh one.
            infrared->view_dispatcher = view_dispatcher_alloc();
            view_dispatcher_set_navigation_event_callback(
                infrared->view_dispatcher, infrared_kinetic_saved_back);
            infrared_quick_remote_run(infrared);
            view_dispatcher_free(infrared->view_dispatcher);
            infrared->view_dispatcher = dispatcher;
            break;
        }
        case InfraredKineticHubActionUniversal: {
            const InfraredScene scene = destinations[hub.action_index].universal;
            if(scene < InfraredSceneNum) {
                // The scene switches to its own views and keeps this run alive;
                // Back from it returns to the hub view via the scene manager.
                scene_manager_next_scene(infrared->scene_manager, scene);
                continue;
            }
            break;
        }
        case InfraredKineticHubActionBrowse:
            infrared_kinetic_db_browse_run(
                infrared,
                dispatcher,
                destinations[hub.action_index].label,
                destinations[hub.action_index].folder);
            break;
        case InfraredKineticHubActionBrowseAll:
            infrared_kinetic_db_browse_run(infrared, dispatcher, "Brands", NULL);
            break;
        }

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
