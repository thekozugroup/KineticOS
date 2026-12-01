#include "../nfc_app_i.h"

static void nfc_scene_kinetic_read_scan_callback(NfcScannerEvent event, void* context) {
    NfcApp* nfc = context;
    if(event.type == NfcScannerEventTypeDetected &&
       nfc_detected_protocols_get_num(nfc->detected_protocols) == 0) {
        nfc_detected_protocols_set(
            nfc->detected_protocols, event.data.protocols, event.data.protocol_num);
        view_dispatcher_send_custom_event(nfc->view_dispatcher, NfcCustomEventWorkerExit);
    }
}

static bool nfc_scene_kinetic_read_input_callback(InputEvent* event, void* context) {
    NfcApp* nfc = context;
    if(event->type != InputTypeShort || event->key != InputKeyOk || nfc->scanner) return false;

    view_dispatcher_send_custom_event(nfc->view_dispatcher, GuiButtonTypeCenter);
    return true;
}

static void nfc_scene_kinetic_read_start_scan(NfcApp* nfc) {
    Widget* widget = nfc->widget;
    widget_reset(widget);
    widget_add_string_element(widget, 4, 12, AlignLeft, AlignTop, FontPrimary, "Read NFC");
    widget_add_icon_element(widget, 20, 33, &I_KineticTagCard_24x24);
    widget_add_string_multiline_element(
        widget, 32, 68, AlignCenter, AlignTop, FontSecondary, "Hold a card to\nFlipper's back");
    widget_add_icon_element(widget, 49, 116, &I_KineticActionCancel_12x12);

    nfc_detected_protocols_reset(nfc->detected_protocols);
    nfc->scanner = nfc_scanner_alloc(nfc->nfc);
    nfc_blink_detect_start(nfc);
    nfc_scanner_start(nfc->scanner, nfc_scene_kinetic_read_scan_callback, nfc);
}

static void nfc_scene_kinetic_read_stop_scan(NfcApp* nfc) {
    if(nfc->scanner) {
        nfc_scanner_stop(nfc->scanner);
        nfc_scanner_free(nfc->scanner);
        nfc->scanner = NULL;
        nfc_blink_stop(nfc);
    }
}

void nfc_scene_kinetic_read_on_enter(void* context) {
    NfcApp* nfc = context;
    View* view = widget_get_view(nfc->widget);
    view_set_orientation(view, ViewOrientationVertical);
    // This launch only uses the widget for the portrait reader.
    view_set_context(view, nfc);
    view_set_input_callback(view, nfc_scene_kinetic_read_input_callback);
    nfc_scene_kinetic_read_start_scan(nfc);
    view_dispatcher_switch_to_view(nfc->view_dispatcher, NfcViewWidget);
}

bool nfc_scene_kinetic_read_on_event(void* context, SceneManagerEvent event) {
    NfcApp* nfc = context;
    if(event.type != SceneManagerEventTypeCustom) return false;

    if(event.event == NfcCustomEventWorkerExit && nfc->scanner) {
        nfc_scene_kinetic_read_stop_scan(nfc);

        // Keep the shortcut at detection. Stock read scenes can start protocol-specific recovery.
        // Portrait copy names the object in plain words; Advanced keeps the technical views.
        FuriString* text = furi_string_alloc_set("Several card types");
        if(nfc_detected_protocols_get_num(nfc->detected_protocols) == 1) {
            NfcProtocol protocol = nfc_detected_protocols_get_selected(nfc->detected_protocols);
            furi_string_set(text, nfc_device_get_protocol_name(protocol));
            static const struct {
                const char* technical;
                const char* friendly;
            } friendly_names[] = {
                {"MIFARE Classic", "Transit-style card"},
                {"NTAG", "Smart tag"},
                {"ISO 14443-3A", "Smart tag"},
                {"ISO 14443-3B", "Smart tag"},
                {"ISO 15693", "Store tag"},
                {"DESFire", "Secure tag"},
                {"ST25TB", "Old access card"},
            };
            for(size_t i = 0; i < COUNT_OF(friendly_names); i++) {
                if(strncmp(
                       furi_string_get_cstr(text),
                       friendly_names[i].technical,
                       strlen(friendly_names[i].technical)) == 0) {
                    furi_string_set_str(text, friendly_names[i].friendly);
                    break;
                }
            }
            furi_string_replace_str(text, " ", "\n");
            furi_string_replace_str(text, "/", "/\n");
        }
        furi_string_cat_str(text, "\n\nMore tools in\nAdvanced");

        Widget* widget = nfc->widget;
        widget_reset(widget);
        widget_add_string_element(widget, 4, 12, AlignLeft, AlignTop, FontPrimary, "Card found");
        widget_add_icon_element(widget, 20, 33, &I_KineticTagCheck_24x24);
        widget_add_string_multiline_element(
            widget, 32, 60, AlignCenter, AlignTop, FontSecondary, furi_string_get_cstr(text));
        widget_add_icon_element(widget, 26, 116, &I_KineticActionRetry_12x12);
        widget_add_icon_element(widget, 49, 116, &I_KineticActionBack_12x12);
        furi_string_free(text);
        return true;
    }

    if(event.event == GuiButtonTypeCenter && !nfc->scanner) {
        nfc_scene_kinetic_read_start_scan(nfc);
        return true;
    }

    return false;
}

void nfc_scene_kinetic_read_on_exit(void* context) {
    NfcApp* nfc = context;
    nfc_scene_kinetic_read_stop_scan(nfc);
    widget_reset(nfc->widget);
}
