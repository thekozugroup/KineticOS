#include "common/infrared_scene_universal_common.h"

void infrared_scene_universal_tv_on_enter(void* context) {
    InfraredApp* infrared = context;
    static const InfraredUniversalButton buttons[] = {
        {"Power",
         "Power",
         0,
         0,
         6,
         16,
         &I_power_19x20,
         &I_power_hover_19x20,
         &I_KineticRemote_power_24x24},
        {"Mute",
         "Mute",
         1,
         0,
         39,
         16,
         &I_mute_19x20,
         &I_mute_hover_19x20,
         &I_KineticRemote_volume_x_24x24},
        {"Vol_up",
         "Volume +",
         1,
         1,
         38,
         53,
         &I_volup_24x21,
         &I_volup_hover_24x21,
         &I_KineticRemote_volume_3_24x24},
        {"Ch_next",
         "Channel +",
         0,
         1,
         3,
         53,
         &I_ch_up_24x21,
         &I_ch_up_hover_24x21,
         &I_KineticRemote_chevron_up_2_24x24},
        {"Vol_dn",
         "Volume -",
         1,
         2,
         38,
         91,
         &I_voldown_24x21,
         &I_voldown_hover_24x21,
         &I_KineticRemote_volume_1_24x24},
        {"Ch_prev",
         "Channel -",
         0,
         2,
         3,
         91,
         &I_ch_down_24x21,
         &I_ch_down_hover_24x21,
         &I_KineticRemote_chevron_down_2_24x24},
    };

    infrared_brute_force_set_db_filename(infrared->brute_force, EXT_PATH("infrared/assets/tv.ir"));
    infrared_scene_universal_common_add_buttons(infrared, buttons, COUNT_OF(buttons), 3, "TVs");
    if(!infrared->kinetic_remotes) {
        ButtonPanel* panel = infrared->button_panel;
        button_panel_add_icon(panel, 4, 38, &I_power_text_24x5);
        button_panel_add_icon(panel, 39, 38, &I_mute_text_19x5);
        button_panel_add_icon(panel, 0, 66, &I_ch_text_31x34);
        button_panel_add_icon(panel, 35, 66, &I_vol_tv_text_29x34);
        button_panel_add_label(panel, 25, 10, FontPrimary, "TV");
    }

    infrared_scene_universal_common_on_enter(context);
}

bool infrared_scene_universal_tv_on_event(void* context, SceneManagerEvent event) {
    return infrared_scene_universal_common_on_event(context, event);
}

void infrared_scene_universal_tv_on_exit(void* context) {
    infrared_scene_universal_common_on_exit(context);
}
