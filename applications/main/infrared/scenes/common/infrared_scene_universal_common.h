#pragma once

#include "../../infrared_app_i.h"

typedef struct {
    const char* record;
    const char* label;
    uint8_t column;
    uint8_t row;
    uint8_t x;
    uint8_t y;
    const Icon* icon;
    const Icon* selected_icon;
    const Icon* kinetic_icon;
} InfraredUniversalButton;

// Use zero stock rows for presets that use the portrait grid in both menus.
void infrared_scene_universal_common_add_buttons(
    InfraredApp* infrared,
    const InfraredUniversalButton* buttons,
    size_t button_count,
    size_t stock_rows,
    const char* title);

void infrared_scene_universal_common_on_enter(void* context);
bool infrared_scene_universal_common_on_event(void* context, SceneManagerEvent event);
void infrared_scene_universal_common_on_exit(void* context);
