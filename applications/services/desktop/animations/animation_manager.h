#pragma once

#include <gui/view.h>
#include <stdbool.h>

/**
 * KineticOS: the dolphin idle/blocking/level-up animation engine is retired.
 *
 * This is a no-op stand-in that keeps the original call surface so desktop
 * code compiles unchanged. It owns one blank, input-transparent View for the
 * desktop main view stack and never loads assets, starts timers or touches
 * storage. Callbacks are stored but never fired.
 */

typedef struct AnimationManager AnimationManager;

typedef void (*AnimationManagerSetNewIdleAnimationCallback)(void* context);
typedef void (*AnimationManagerCheckBlockingCallback)(void* context);
typedef void (*AnimationManagerInteractCallback)(void*);

AnimationManager* animation_manager_alloc(void);

void animation_manager_free(AnimationManager* animation_manager);

/** Blank View with no draw/input callbacks (input falls through the stack) */
View* animation_manager_get_animation_view(AnimationManager* animation_manager);

void animation_manager_set_context(AnimationManager* animation_manager, void* context);

void animation_manager_set_new_idle_callback(
    AnimationManager* animation_manager,
    AnimationManagerSetNewIdleAnimationCallback callback);

void animation_manager_new_idle_process(AnimationManager* animation_manager);

void animation_manager_set_check_callback(
    AnimationManager* animation_manager,
    AnimationManagerCheckBlockingCallback callback);

void animation_manager_check_blocking_process(AnimationManager* animation_manager);

void animation_manager_set_interact_callback(
    AnimationManager* animation_manager,
    AnimationManagerInteractCallback callback);

/** Always false: nothing to interact with */
bool animation_manager_interact_process(AnimationManager* animation_manager);

/** Always false: no animation is ever loaded */
bool animation_manager_is_animation_loaded(AnimationManager* animation_manager);

void animation_manager_unload_and_stall_animation(AnimationManager* animation_manager);

void animation_manager_load_and_continue_animation(AnimationManager* animation_manager);

void animation_manager_set_dummy_mode_state(AnimationManager* animation_manager, bool enabled);
