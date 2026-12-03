#include "dolphin_i.h"

/**
 * KineticOS: the dolphin mascot (XP, levels, mood, daily limits) is retired.
 *
 * This stub keeps the "dolphin" record and every exported SDK function with its
 * original signature so existing apps and FAPs keep linking. Nothing is
 * persisted, no timers run and no thread is kept alive: the record is created
 * once from a system start hook and all calls return fixed values.
 */

#define TAG "Dolphin"

static const DolphinStats dolphin_stub_stats = {
    .icounter = 0,
    .butthurt = 0,
    .timestamp = 0,
    .level = 1,
    .level_up_is_pending = false,
};

// Public API

void dolphin_deed(DolphinDeed deed) {
    UNUSED(deed);
}

void dolphin_get_settings(Dolphin* dolphin, DolphinSettings* settings) {
    furi_check(dolphin);
    furi_check(settings);
    settings->happy_mode = false;
}

void dolphin_set_settings(Dolphin* dolphin, DolphinSettings* settings) {
    furi_check(dolphin);
    furi_check(settings);
}

DolphinStats dolphin_stats(Dolphin* dolphin) {
    furi_check(dolphin);
    return dolphin_stub_stats;
}

void dolphin_flush(Dolphin* dolphin) {
    furi_check(dolphin);
}

void dolphin_upgrade_level(Dolphin* dolphin) {
    furi_check(dolphin);
}

FuriPubSub* dolphin_get_pubsub(Dolphin* dolphin) {
    furi_check(dolphin);
    return dolphin->pubsub;
}

// System start hook

void dolphin_on_system_start(void) {
    Dolphin* dolphin = malloc(sizeof(Dolphin));
    dolphin->pubsub = furi_pubsub_alloc();
    furi_record_create(RECORD_DOLPHIN, dolphin);
    FURI_LOG_D(TAG, "Stub record ready");
}
