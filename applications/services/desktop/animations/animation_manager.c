#include "animation_manager.h"

#include <furi.h>

struct AnimationManager {
    View* view;
    void* context;
    AnimationManagerSetNewIdleAnimationCallback new_idle_callback;
    AnimationManagerCheckBlockingCallback check_blocking_callback;
    AnimationManagerInteractCallback interact_callback;
};

AnimationManager* animation_manager_alloc(void) {
    AnimationManager* animation_manager = malloc(sizeof(AnimationManager));
    animation_manager->view = view_alloc();
    animation_manager->context = NULL;
    animation_manager->new_idle_callback = NULL;
    animation_manager->check_blocking_callback = NULL;
    animation_manager->interact_callback = NULL;
    return animation_manager;
}

void animation_manager_free(AnimationManager* animation_manager) {
    furi_assert(animation_manager);
    view_free(animation_manager->view);
    free(animation_manager);
}

View* animation_manager_get_animation_view(AnimationManager* animation_manager) {
    furi_assert(animation_manager);
    return animation_manager->view;
}

void animation_manager_set_context(AnimationManager* animation_manager, void* context) {
    furi_assert(animation_manager);
    animation_manager->context = context;
}

void animation_manager_set_new_idle_callback(
    AnimationManager* animation_manager,
    AnimationManagerSetNewIdleAnimationCallback callback) {
    furi_assert(animation_manager);
    animation_manager->new_idle_callback = callback;
}

void animation_manager_new_idle_process(AnimationManager* animation_manager) {
    furi_assert(animation_manager);
}

void animation_manager_set_check_callback(
    AnimationManager* animation_manager,
    AnimationManagerCheckBlockingCallback callback) {
    furi_assert(animation_manager);
    animation_manager->check_blocking_callback = callback;
}

void animation_manager_check_blocking_process(AnimationManager* animation_manager) {
    furi_assert(animation_manager);
}

void animation_manager_set_interact_callback(
    AnimationManager* animation_manager,
    AnimationManagerInteractCallback callback) {
    furi_assert(animation_manager);
    animation_manager->interact_callback = callback;
}

bool animation_manager_interact_process(AnimationManager* animation_manager) {
    furi_assert(animation_manager);
    return false;
}

bool animation_manager_is_animation_loaded(AnimationManager* animation_manager) {
    furi_assert(animation_manager);
    return false;
}

void animation_manager_unload_and_stall_animation(AnimationManager* animation_manager) {
    furi_assert(animation_manager);
}

void animation_manager_load_and_continue_animation(AnimationManager* animation_manager) {
    furi_assert(animation_manager);
}

void animation_manager_set_dummy_mode_state(AnimationManager* animation_manager, bool enabled) {
    furi_assert(animation_manager);
    UNUSED(enabled);
}
