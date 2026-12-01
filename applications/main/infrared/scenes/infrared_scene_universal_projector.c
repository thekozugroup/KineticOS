#include "common/infrared_scene_universal_common.h"

void infrared_scene_universal_projector_on_enter(void* context) {
    InfraredApp* infrared = context;
    static const InfraredUniversalButton buttons[] = {
        {"Power",
         "Power",
         0,
         0,
         6,
         23,
         &I_power_19x20,
         &I_power_hover_19x20,
         &I_KineticRemote_power_24x24},
        {"Mute",
         "Mute",
         1,
         0,
         39,
         23,
         &I_mute_19x20,
         &I_mute_hover_19x20,
         &I_KineticRemote_volume_x_24x24},
        {"Vol_up",
         "Volume +",
         0,
         1,
         20,
         59,
         &I_volup_24x21,
         &I_volup_hover_24x21,
         &I_KineticRemote_volume_3_24x24},
        {"Vol_dn",
         "Volume -",
         0,
         2,
         20,
         93,
         &I_voldown_24x21,
         &I_voldown_hover_24x21,
         &I_KineticRemote_volume_1_24x24},
    };

    infrared_brute_force_set_db_filename(
        infrared->brute_force, EXT_PATH("infrared/assets/projector.ir"));
    infrared_scene_universal_common_add_buttons(
        infrared, buttons, COUNT_OF(buttons), 3, "Projector");
    if(!infrared->kinetic_remotes) {
        ButtonPanel* panel = infrared->button_panel;
        button_panel_add_icon(panel, 4, 45, &I_power_text_24x5);
        button_panel_add_icon(panel, 39, 45, &I_mute_text_19x5);
        button_panel_add_icon(panel, 17, 72, &I_vol_ac_text_30x30);
        button_panel_add_label(panel, 10, 11, FontPrimary, "Projector");
    }

    infrared_scene_universal_common_on_enter(context);
}

bool infrared_scene_universal_projector_on_event(void* context, SceneManagerEvent event) {
    return infrared_scene_universal_common_on_event(context, event);
}

void infrared_scene_universal_projector_on_exit(void* context) {
    infrared_scene_universal_common_on_exit(context);
}
