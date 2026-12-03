#include <furi.h>
#include <gui/canvas.h>
#include <gui/elements.h>
#include <assets_icons.h>

#include "desktop_settings_view_home_screen.h"

#define HOME_SCREEN_ROWS       (8)
#define HOME_SCREEN_ROW_HEIGHT (10)
#define HOME_SCREEN_LIST_Y     (18)
#define HOME_SCREEN_HINT_Y     (101)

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
    canvas_set_color(canvas, ColorBlack);

    // Heading: left-aligned title and rule
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 4, 12, AlignLeft, AlignBottom, "Home");
    canvas_draw_line(canvas, 4, 15, 59, 15);
    if(!model->settings) return;

    const DesktopSettings* settings = model->settings;
    canvas_set_font(canvas, FontSecondary);
    FuriString* label = furi_string_alloc();

    for(size_t row = 0; row < HOME_SCREEN_ROWS; row++) {
        const size_t i = model->scroll + row;
        if(i >= DESKTOP_HOME_ITEM_COUNT) break;

        const uint8_t id = settings->home_order[i];
        const DesktopHomeItemInfo* info = desktop_settings_home_item(id);
        if(!info) continue;

        const int32_t y = HOME_SCREEN_LIST_Y + (int32_t)row * HOME_SCREEN_ROW_HEIGHT;
        const bool shown = settings->home_visible_mask & DESKTOP_HOME_ITEM_BIT(id);

        canvas_set_color(canvas, ColorBlack);
        if(i == model->selected) {
            canvas_draw_rbox(canvas, 0, y, 60, HOME_SCREEN_ROW_HEIGHT + 1, 4);
            canvas_set_color(canvas, ColorWhite);
        }

        // Checkbox: a frame, crossed when the item is shown on the home screen
        canvas_draw_frame(canvas, 3, y + 2, 7, 7);
        if(shown) {
            canvas_draw_line(canvas, 5, y + 4, 7, y + 6);
            canvas_draw_line(canvas, 7, y + 4, 5, y + 6);
        }
        furi_string_set(label, info->label);
        elements_string_fit_width(canvas, label, 46);
        canvas_draw_str(canvas, 13, y + 9, furi_string_get_cstr(label));
    }
    furi_string_free(label);

    canvas_set_color(canvas, ColorBlack);
    elements_scrollbar_pos(
        canvas,
        64,
        HOME_SCREEN_LIST_Y,
        HOME_SCREEN_ROWS * HOME_SCREEN_ROW_HEIGHT,
        model->selected,
        DESKTOP_HOME_ITEM_COUNT);

    // Key hints for the focused row
    const uint8_t id = settings->home_order[model->selected];
    const bool shown = settings->home_visible_mask & DESKTOP_HOME_ITEM_BIT(id);
    canvas_draw_line(canvas, 4, HOME_SCREEN_HINT_Y - 3, 59, HOME_SCREEN_HINT_Y - 3);
    canvas_draw_icon(canvas, 4, HOME_SCREEN_HINT_Y, &I_ButtonCenter_7x7);
    canvas_draw_str(canvas, 14, HOME_SCREEN_HINT_Y + 7, shown ? "Hide" : "Show");
    canvas_draw_icon(canvas, 4, HOME_SCREEN_HINT_Y + 9, &I_ButtonLeft_4x7);
    canvas_draw_icon(canvas, 9, HOME_SCREEN_HINT_Y + 9, &I_ButtonRight_4x7);
    canvas_draw_str(canvas, 14, HOME_SCREEN_HINT_Y + 16, "Move");
    canvas_draw_str(canvas, 4, HOME_SCREEN_HINT_Y + 25, "Hold OK: reset");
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
    view_set_orientation(instance->view, ViewOrientationVertical);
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
