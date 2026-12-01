#include "common/infrared_scene_universal_common.h"

void infrared_scene_universal_ac_on_enter(void* context) {
    InfraredApp* infrared = context;
    const bool metric = furi_hal_rtc_get_locale_units() == FuriHalRtcLocaleUnitsMetric;
    const Icon* temperature_icon = metric ? &I_celsius_24x23 : &I_fahren_24x23;
    const Icon* temperature_selected = metric ? &I_celsius_hover_24x23 : &I_fahren_hover_24x23;
    const InfraredUniversalButton buttons[] = {
        {"Off",
         "Off",
         0,
         0,
         6,
         15,
         &I_off_19x20,
         &I_off_hover_19x20,
         &I_KineticRemote_power_off_24x24},
        {"Dh",
         "Dry",
         1,
         0,
         39,
         15,
         &I_dry_19x20,
         &I_dry_hover_19x20,
         &I_KineticRemote_waves_arrow_down_24x24},
        {"Cool_hi",
         "Cool high",
         0,
         1,
         3,
         49,
         &I_max_24x23,
         &I_max_hover_24x23,
         &I_KineticRemote_snowflake_solid_24x24},
        {"Heat_hi",
         "Heat high",
         1,
         1,
         37,
         49,
         &I_max_24x23,
         &I_max_hover_24x23,
         &I_KineticRemote_sun_solid_24x24},
        {"Cool_lo",
         "Cool low",
         0,
         2,
         3,
         100,
         temperature_icon,
         temperature_selected,
         &I_KineticRemote_snowflake_24x24},
        {"Heat_lo",
         "Heat low",
         1,
         2,
         37,
         100,
         temperature_icon,
         temperature_selected,
         &I_KineticRemote_sun_24x24},
    };

    infrared_brute_force_set_db_filename(infrared->brute_force, EXT_PATH("infrared/assets/ac.ir"));
    infrared_scene_universal_common_add_buttons(infrared, buttons, COUNT_OF(buttons), 3, "A/C");
    if(!infrared->kinetic_remotes) {
        ButtonPanel* panel = infrared->button_panel;
        button_panel_add_icon(panel, 10, 37, &I_off_text_12x5);
        button_panel_add_icon(panel, 41, 37, &I_dry_text_15x5);
        button_panel_add_icon(panel, 0, 60, &I_cool_30x51);
        button_panel_add_icon(panel, 34, 60, &I_heat_30x51);
        button_panel_add_label(panel, 24, 10, FontPrimary, "AC");
    }

    infrared_scene_universal_common_on_enter(context);
}

bool infrared_scene_universal_ac_on_event(void* context, SceneManagerEvent event) {
    return infrared_scene_universal_common_on_event(context, event);
}

void infrared_scene_universal_ac_on_exit(void* context) {
    infrared_scene_universal_common_on_exit(context);
}
