#include "../lfrfid_i.h"

#define LFRFID_SCENE_READ_SUCCESS_MAX_HEX_WIDTH (7UL)

static bool lfrfid_scene_read_success_input_callback(InputEvent* event, void* context) {
    if(event->key != InputKeyOk) return false;

    lfrfid_widget_callback(GuiButtonTypeCenter, event->type, context);
    return true;
}

void lfrfid_scene_read_success_on_enter(void* context) {
    LfRfid* app = context;
    Widget* widget = app->widget;
    const char* protocol = protocol_dict_get_name(app->dict, app->protocol_id);

    if(app->kinetic_read) {
        View* view = widget_get_view(widget);
        view_set_context(view, app);
        view_set_input_callback(view, lfrfid_scene_read_success_input_callback);
        // Plain words first; the technical protocol name stays in the stock landscape app.
        const char* friendly = protocol;
        static const struct {
            const char* technical;
            const char* friendly;
        } friendly_names[] = {
            {"EM4100", "Old access card"},
            {"HID1326", "Building card"},
            {"HID", "Building card"},
            {"AWID", "Building card"},
            {"Paradox", "Building card"},
            {"FDX-A", "Pet tag"},
            {"Indala", "Old access card"},
            {"Pyr", "Old access card"},
            {"GProx", "Old access card"},
            {"Keri", "Old access card"},
            {"T5577", "Rewritable card"},
        };
        for(size_t i = 0; i < COUNT_OF(friendly_names); i++) {
            if(strncasecmp(protocol, friendly_names[i].technical, strlen(friendly_names[i].technical)) ==
               0) {
                friendly = friendly_names[i].friendly;
                break;
            }
        }
        widget_add_string_element(widget, 4, 12, AlignLeft, AlignTop, FontPrimary, "Card found");
        widget_add_icon_element(widget, 20, 33, &I_KineticTagCheck_24x24);
        widget_add_text_box_element(widget, 2, 60, 60, 32, AlignCenter, AlignTop, friendly, false);
        widget_add_icon_element(widget, 26, 116, &I_KineticActionRetry_12x12);
        widget_add_icon_element(widget, 49, 116, &I_KineticActionBack_12x12);
        notification_message_block(app->notifications, &sequence_set_green_255);
        view_dispatcher_switch_to_view(app->view_dispatcher, LfRfidViewWidget);
        return;
    }

    FuriString* display_text = furi_string_alloc();
    const char* manufacturer = protocol_dict_get_manufacturer(app->dict, app->protocol_id);

    if(strcasecmp(protocol, manufacturer) != 0 && strcasecmp(manufacturer, "N/A") != 0) {
        furi_string_printf(display_text, "\e#%s %s\e#", manufacturer, protocol);
    } else {
        furi_string_printf(display_text, "\e#%s\e#", protocol);
    }

    furi_string_cat(display_text, "\nHex: ");

    const size_t data_size = protocol_dict_get_data_size(app->dict, app->protocol_id);
    uint8_t* data = malloc(data_size);

    protocol_dict_get_data(app->dict, app->protocol_id, data, data_size);

    for(size_t i = 0; i < data_size; i++) {
        if(i == LFRFID_SCENE_READ_SUCCESS_MAX_HEX_WIDTH) {
            furi_string_cat(display_text, " ...");
            break;
        }

        furi_string_cat_printf(display_text, "%s%02X", i != 0 ? " " : "", data[i]);
    }

    free(data);

    FuriString* rendered_data = furi_string_alloc();
    protocol_dict_render_brief_data(app->dict, rendered_data, app->protocol_id);
    furi_string_cat_printf(display_text, "\n%s", furi_string_get_cstr(rendered_data));
    furi_string_free(rendered_data);

    widget_add_text_box_element(
        widget, 0, 0, 128, 52, AlignLeft, AlignTop, furi_string_get_cstr(display_text), true);
    widget_add_button_element(widget, GuiButtonTypeLeft, "Retry", lfrfid_widget_callback, app);
    widget_add_button_element(widget, GuiButtonTypeRight, "More", lfrfid_widget_callback, app);

    notification_message_block(app->notifications, &sequence_set_green_255);

    view_dispatcher_switch_to_view(app->view_dispatcher, LfRfidViewWidget);
    furi_string_free(display_text);
}

bool lfrfid_scene_read_success_on_event(void* context, SceneManagerEvent event) {
    LfRfid* app = context;
    SceneManager* scene_manager = app->scene_manager;
    bool consumed = false;

    if(app->kinetic_read) {
        if(event.type == SceneManagerEventTypeBack) {
            scene_manager_stop(scene_manager);
            view_dispatcher_stop(app->view_dispatcher);
            return true;
        }
        if(event.type == SceneManagerEventTypeCustom && event.event == GuiButtonTypeCenter) {
            return scene_manager_previous_scene(scene_manager);
        }
        return false;
    }

    if(event.type == SceneManagerEventTypeBack) {
        scene_manager_next_scene(scene_manager, LfRfidSceneExitConfirm);
        consumed = true;
    } else if(event.type == SceneManagerEventTypeCustom) {
        consumed = true;
        if(event.event == GuiButtonTypeLeft) {
            scene_manager_next_scene(scene_manager, LfRfidSceneRetryConfirm);
        } else if(event.event == GuiButtonTypeRight) {
            scene_manager_next_scene(scene_manager, LfRfidSceneReadKeyMenu);
        }
    }

    return consumed;
}

void lfrfid_scene_read_success_on_exit(void* context) {
    LfRfid* app = context;
    notification_message_block(app->notifications, &sequence_reset_green);
    widget_reset(app->widget);
}
