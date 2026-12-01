#include "common/infrared_scene_universal_common.h"

void infrared_scene_universal_fan_on_enter(void* context) {
    InfraredApp* infrared = context;
    static const InfraredUniversalButton buttons[] = {
        {.record = "Power", .label = "Power", .kinetic_icon = &I_KineticRemote_power_24x24},
        {.record = "Mode", .label = "Mode", .kinetic_icon = &I_KineticRemote_menu_24x24},
        {.record = "Speed_up", .label = "Speed +", .kinetic_icon = &I_KineticRemote_arrow_up_24x24},
        {.record = "Speed_dn",
         .label = "Speed -",
         .kinetic_icon = &I_KineticRemote_arrow_down_24x24},
        {.record = "Rotate",
         .label = "Rotate",
         .kinetic_icon = &I_KineticRemote_corner_up_left_24x24},
        {.record = "Timer", .label = "Timer", .kinetic_icon = &I_KineticRemote_clock_24x24},
    };

    infrared_brute_force_set_db_filename(
        infrared->brute_force, EXT_PATH("infrared/assets/fans.ir"));
    infrared_scene_universal_common_add_buttons(infrared, buttons, COUNT_OF(buttons), 0, "Fans");
    infrared_scene_universal_common_on_enter(context);
}

bool infrared_scene_universal_fan_on_event(void* context, SceneManagerEvent event) {
    return infrared_scene_universal_common_on_event(context, event);
}

void infrared_scene_universal_fan_on_exit(void* context) {
    infrared_scene_universal_common_on_exit(context);
}
