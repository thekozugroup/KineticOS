#include "../lfrfid_i.h"
#include <dolphin/dolphin.h>

#define LFRFID_SCENE_READ_SUCCESS_MAX_HEX_WIDTH (7UL)
#define LFRFID_SCENE_READ_SUCCESS_SHORT_HEX     (5UL)

// KineticOS portrait Card Found actions, in row order
typedef enum {
    LfRfidReadSuccessActionEmulate,
    LfRfidReadSuccessActionSave,
    LfRfidReadSuccessActionWrite,
    LfRfidReadSuccessActionRetry,
} LfRfidReadSuccessAction;

/** Plain-word card family for the chip; the technical protocol name goes below it. */
static const char* lfrfid_scene_read_success_friendly_type(const char* protocol) {
    static const struct {
        const char* prefix;
        const char* friendly;
    } types[] = {
        {"FDX", "Pet Tag"},      {"H10301", "Building"},    {"HID", "Building"},
        {"AWID", "Building"},    {"Paradox", "Building"},   {"IoProx", "Building"},
        {"Pyramid", "Building"}, {"Keri", "Building"},      {"Gallagher", "Building"},
        {"GProx", "Building"},   {"Nexwatch", "Building"},  {"SecuraKey", "Building"},
        {"PAC", "Building"},     {"Jablotron", "Building"}, {"Viking", "Building"},
        {"EM", "Access"},        {"Indala", "Access"},      {"Electra", "Access"},
        {"Idteck", "Access"},    {"Noralsy", "Access"},     {"InstaFob", "Access"},
    };

    for(size_t i = 0; i < COUNT_OF(types); i++) {
        if(strncasecmp(protocol, types[i].prefix, strlen(types[i].prefix)) == 0) {
            return types[i].friendly;
        }
    }
    return "Tag";
}

static void lfrfid_scene_read_success_kinetic_setup(LfRfid* app) {
    LfRfidKineticStatus* status = app->kinetic_status;
    const char* protocol = protocol_dict_get_name(app->dict, app->protocol_id);

    // Protocol on one line, short hex on the next
    FuriString* details = furi_string_alloc_printf("%s\n", protocol);
    const size_t data_size = protocol_dict_get_data_size(app->dict, app->protocol_id);
    uint8_t* data = malloc(data_size);
    protocol_dict_get_data(app->dict, app->protocol_id, data, data_size);
    for(size_t i = 0; i < data_size && i < LFRFID_SCENE_READ_SUCCESS_SHORT_HEX; i++) {
        furi_string_cat_printf(details, "%02X", data[i]);
    }
    if(data_size > LFRFID_SCENE_READ_SUCCESS_SHORT_HEX) {
        furi_string_cat(details, "..");
    }
    free(data);

    lfrfid_kinetic_status_reset(status);
    lfrfid_kinetic_status_set_header(status, "Card Found");
    lfrfid_kinetic_status_set_chip(
        status, lfrfid_scene_read_success_friendly_type(protocol), true);
    lfrfid_kinetic_status_set_body(status, furi_string_get_cstr(details));
    lfrfid_kinetic_status_add_action(status, "Emulate");
    lfrfid_kinetic_status_add_action(status, "Save");
    lfrfid_kinetic_status_add_action(status, "Write");
    lfrfid_kinetic_status_add_action(status, "Retry");
    lfrfid_kinetic_status_set_selected(
        status, scene_manager_get_scene_state(app->scene_manager, LfRfidSceneReadSuccess));
    lfrfid_kinetic_status_set_footer(
        status, NULL, &I_KineticActionNext_12x12, &I_KineticActionBack_12x12);
    lfrfid_kinetic_status_set_callback(status, lfrfid_kinetic_status_callback, app);

    furi_string_free(details);

    notification_message_block(app->notifications, &sequence_set_green_255);
    view_dispatcher_switch_to_view(app->view_dispatcher, LfRfidViewKineticStatus);
}

static bool lfrfid_scene_read_success_kinetic_event(LfRfid* app, SceneManagerEvent event) {
    SceneManager* scene_manager = app->scene_manager;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeBack) {
        // Back one level: the Read screen starts scanning again
        scene_manager_set_scene_state(scene_manager, LfRfidSceneReadSuccess, 0);
        scene_manager_previous_scene(scene_manager);
        consumed = true;
    } else if(event.type == SceneManagerEventTypeCustom && event.event == LfRfidEventKineticOk) {
        const size_t action = lfrfid_kinetic_status_get_selected(app->kinetic_status);
        scene_manager_set_scene_state(scene_manager, LfRfidSceneReadSuccess, action);
        consumed = true;

        if(action == LfRfidReadSuccessActionEmulate) {
            scene_manager_next_scene(scene_manager, LfRfidSceneEmulate);
            dolphin_deed(DolphinDeedRfidEmulate);
        } else if(action == LfRfidReadSuccessActionSave) {
            furi_string_reset(app->file_name);
            scene_manager_next_scene(scene_manager, LfRfidSceneSaveName);
        } else if(action == LfRfidReadSuccessActionWrite) {
            scene_manager_next_scene(scene_manager, LfRfidSceneWrite);
        } else {
            scene_manager_set_scene_state(scene_manager, LfRfidSceneReadSuccess, 0);
            scene_manager_search_and_switch_to_previous_scene(scene_manager, LfRfidSceneRead);
        }
    } else if(event.type == SceneManagerEventTypeCustom) {
        consumed = true;
    }

    return consumed;
}

void lfrfid_scene_read_success_on_enter(void* context) {
    LfRfid* app = context;

    if(app->kinetic_read) {
        lfrfid_scene_read_success_kinetic_setup(app);
        return;
    }

    Widget* widget = app->widget;
    const char* protocol = protocol_dict_get_name(app->dict, app->protocol_id);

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
    widget_add_button_element(widget, GuiButtonTypeCenter, "Emulate", lfrfid_widget_callback, app);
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
        return lfrfid_scene_read_success_kinetic_event(app, event);
    }

    if(event.type == SceneManagerEventTypeBack) {
        scene_manager_next_scene(scene_manager, LfRfidSceneExitConfirm);
        consumed = true;
    } else if(event.type == SceneManagerEventTypeCustom) {
        consumed = true;
        if(event.event == GuiButtonTypeLeft) {
            scene_manager_next_scene(scene_manager, LfRfidSceneRetryConfirm);
        } else if(event.event == GuiButtonTypeCenter) {
            // One press: emulate the card that was just read
            scene_manager_next_scene(scene_manager, LfRfidSceneEmulate);
            dolphin_deed(DolphinDeedRfidEmulate);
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
    lfrfid_kinetic_status_reset(app->kinetic_status);
}
