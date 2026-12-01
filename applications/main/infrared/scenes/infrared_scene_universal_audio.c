#include "common/infrared_scene_universal_common.h"

void infrared_scene_universal_audio_on_enter(void* context) {
    InfraredApp* infrared = context;
    static const InfraredUniversalButton buttons[] = {
        {"Power", "Power", 0, 0, 6, 13, &I_power_19x20, &I_power_hover_19x20},
        {"Mute", "Mute", 1, 0, 39, 13, &I_mute_19x20, &I_mute_hover_19x20},
        {"Play", "Play", 0, 1, 6, 42, &I_play_19x20, &I_play_hover_19x20},
        {"Pause", "Pause", 0, 2, 6, 71, &I_pause_19x20, &I_pause_hover_19x20},
        {"Prev", "Prev", 0, 3, 6, 101, &I_prev_19x20, &I_prev_hover_19x20},
        {"Next", "Next", 1, 3, 39, 101, &I_next_19x20, &I_next_hover_19x20},
        {"Vol_dn", "Vol -", 1, 2, 37, 77, &I_voldown_24x21, &I_voldown_hover_24x21},
        {"Vol_up", "Vol +", 1, 1, 37, 43, &I_volup_24x21, &I_volup_hover_24x21},
    };

    infrared_brute_force_set_db_filename(
        infrared->brute_force, EXT_PATH("infrared/assets/audio.ir"));
    infrared_scene_universal_common_add_buttons(infrared, buttons, COUNT_OF(buttons), 4, "Audio");
    if(!infrared->kinetic_remotes) {
        ButtonPanel* panel = infrared->button_panel;
        button_panel_add_icon(panel, 4, 35, &I_power_text_24x5);
        button_panel_add_icon(panel, 39, 35, &I_mute_text_19x5);
        button_panel_add_icon(panel, 6, 64, &I_play_text_19x5);
        button_panel_add_icon(panel, 4, 93, &I_pause_text_23x5);
        button_panel_add_icon(panel, 6, 123, &I_prev_text_19x5);
        button_panel_add_icon(panel, 39, 123, &I_next_text_19x6);
        button_panel_add_icon(panel, 34, 56, &I_vol_ac_text_30x30);
        button_panel_add_label(panel, 1, 10, FontPrimary, "Audio player");
    }

    infrared_scene_universal_common_on_enter(context);
}

bool infrared_scene_universal_audio_on_event(void* context, SceneManagerEvent event) {
    return infrared_scene_universal_common_on_event(context, event);
}

void infrared_scene_universal_audio_on_exit(void* context) {
    infrared_scene_universal_common_on_exit(context);
}
