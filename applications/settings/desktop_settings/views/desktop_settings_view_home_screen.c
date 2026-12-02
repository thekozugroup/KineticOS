#include <furi.h>
#include <gui/canvas.h>
#include <gui/elements.h>
#include <assets_icons.h>

#include "desktop_settings_view_home_screen.h"

#define HOME_SCREEN_ROWS       (5)
#define HOME_SCREEN_ROW_HEIGHT (10)
#define HOME_SCREEN_BAR_Y      (53)

struct DesktopSettingsViewHomeScreen {
    View* view;
};

typedef struct {
    DesktopSettings* settings;
    size_t selected;
    size_t scroll;
} DesktopSettingsViewHomeScreenModel;

static void home_screen_follow(DesktopSettingsViewHomeScreenModel* model) {
    if(model->selected < model->scroll) {
        model->scroll = model->selected;
    } else if(model->selected >= model->scroll + HOME_SCREEN_ROWS) {
        model->scroll = model->selected - (HOME_SCREEN_ROWS - 1);
    }
}

static void home_screen_draw(Canvas* canvas, void* context) {
    const DesktopSettingsViewHomeScreenModel* model = context;
    canvas_clear(canvas);
    if(!model->settings) return;

    const DesktopSettings* settings = model->settings;
    canvas_set_font(canvas, FontSecondary);

    for(size_t row = 0; row < HOME_SCREEN_ROWS; row++) {
        const size_t i = model->scroll + row;
        if(i >= DESKTOP_HOME_ITEM_COUNT) break;

        const uint8_t id = settings->home_order[i];
        const DesktopHomeItemInfo* info = desktop_settings_home_item(id);
        if(!info) continue;

        const int32_t y = (int32_t)row * HOME_SCREEN_ROW_HEIGHT;
        const bool shown = settings->home_visible_mask & DESKTOP_HOME_ITEM_BIT(id);

        canvas_set_color(canvas, ColorBlack);
        if(i == model->selected) {
            canvas_draw_rbox(canvas, 0, y, 122, HOME_SCREEN_ROW_HEIGHT + 1, 2);
            canvas_set_color(canvas, ColorWhite);
        }

        // Checkbox: a frame, crossed when the item is shown on the home screen
        canvas_draw_frame(canvas, 4, y + 2, 7, 7);
        if(shown) {
            canvas_draw_line(canvas, 6, y + 4, 8, y + 6);
            canvas_draw_line(canvas, 8, y + 4, 6, y + 6);
        }
        canvas_draw_str(canvas, 15, y + 9, info->label);

        // Position of the focused item, right aligned clear of the scrollbar
        if(i == model->selected) {
            char position[8];
            snprintf(
                position,
                sizeof(position),
                "%u/%u",
                (unsigned)(i + 1),
                (unsigned)DESKTOP_HOME_ITEM_COUNT);
            canvas_draw_str_aligned(canvas, 120, y + 9, AlignRight, AlignBottom, position);
        }
    }

    canvas_set_color(canvas, ColorBlack);
    elements_scrollbar_pos(canvas, 128, 0, 50, model->selected, DESKTOP_HOME_ITEM_COUNT);

    // Hint bar for the focused row
    const uint8_t id = settings->home_order[model->selected];
    const bool shown = settings->home_visible_mask & DESKTOP_HOME_ITEM_BIT(id);
    canvas_draw_box(canvas, 0, HOME_SCREEN_BAR_Y, 128, 64 - HOME_SCREEN_BAR_Y);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_icon(canvas, 2, HOME_SCREEN_BAR_Y + 2, &I_ButtonCenter_7x7);
    canvas_draw_str(canvas, 11, 62, shown ? "Hide" : "Show");
    canvas_draw_icon(canvas, 40, HOME_SCREEN_BAR_Y + 2, &I_ButtonLeft_4x7);
    canvas_draw_icon(canvas, 46, HOME_SCREEN_BAR_Y + 2, &I_ButtonRight_4x7);
    canvas_draw_str(canvas, 53, 62, "Move");
    canvas_draw_str_aligned(canvas, 126, 62, AlignRight, AlignBottom, "Hold Reset");
}

static void home_screen_swap(DesktopSettings* settings, size_t a, size_t b) {
    const uint8_t tmp = settings->home_order[a];
    settings->home_order[a] = settings->home_order[b];
    settings->home_order[b] = tmp;
}

static bool home_screen_input(InputEvent* event, void* context) {
    DesktopSettingsViewHomeScreen* instance = context;
    if(event->key == InputKeyBack) return false;

    const bool short_press = event->type == InputTypeShort;
    const bool repeat = event->type == InputTypeRepeat;
    const bool long_press = event->type == InputTypeLong;
    if(!short_press && !repeat && !long_press) return true;

    bool update = false;
    DesktopSettingsViewHomeScreenModel* model = view_get_model(instance->view);
    DesktopSettings* settings = model->settings;

    if(settings) {
        const size_t count = DESKTOP_HOME_ITEM_COUNT;
        if(event->key == InputKeyUp && (short_press || repeat)) {
            model->selected = (model->selected + count - 1) % count;
            update = true;
        } else if(event->key == InputKeyDown && (short_press || repeat)) {
            model->selected = (model->selected + 1) % count;
            update = true;
        } else if(event->key == InputKeyLeft && (short_press || repeat)) {
            // Move the focused item up in the home screen order
            if(model->selected > 0) {
                home_screen_swap(settings, model->selected, model->selected - 1);
                model->selected--;
                update = true;
            }
        } else if(event->key == InputKeyRight && (short_press || repeat)) {
            // Move the focused item down in the home screen order
            if(model->selected + 1 < count) {
                home_screen_swap(settings, model->selected, model->selected + 1);
                model->selected++;
                update = true;
            }
        } else if(event->key == InputKeyOk && short_press) {
            const uint32_t bit = DESKTOP_HOME_ITEM_BIT(settings->home_order[model->selected]);
            const uint32_t mask = settings->home_visible_mask ^ bit;
            // Keep at least one item on the home screen
            if(mask & DESKTOP_HOME_ITEM_ALL_MASK) {
                settings->home_visible_mask = mask;
                update = true;
            }
        } else if(event->key == InputKeyOk && long_press) {
            desktop_settings_reset_home(settings);
            model->selected = 0;
            model->scroll = 0;
            update = true;
        }
        home_screen_follow(model);
    }

    view_commit_model(instance->view, update);
    return true;
}

DesktopSettingsViewHomeScreen* desktop_settings_view_home_screen_alloc(void) {
    DesktopSettingsViewHomeScreen* instance = malloc(sizeof(DesktopSettingsViewHomeScreen));
    instance->view = view_alloc();
    view_set_context(instance->view, instance);
    view_allocate_model(
        instance->view, ViewModelTypeLocking, sizeof(DesktopSettingsViewHomeScreenModel));
    view_set_draw_callback(instance->view, home_screen_draw);
    view_set_input_callback(instance->view, home_screen_input);
    return instance;
}

void desktop_settings_view_home_screen_free(DesktopSettingsViewHomeScreen* instance) {
    furi_assert(instance);
    view_free(instance->view);
    free(instance);
}

View* desktop_settings_view_home_screen_get_view(DesktopSettingsViewHomeScreen* instance) {
    furi_assert(instance);
    return instance->view;
}

void desktop_settings_view_home_screen_set_settings(
    DesktopSettingsViewHomeScreen* instance,
    DesktopSettings* settings) {
    furi_assert(instance);
    furi_assert(settings);

    desktop_settings_sanitize_home(settings);
    with_view_model(
        instance->view,
        DesktopSettingsViewHomeScreenModel * model,
        {
            model->settings = settings;
            model->selected = 0;
            model->scroll = 0;
        },
        true);
}
