#pragma once

#include <storage/storage.h>
#include "../views/kinetic_status.h"

// Per-card icon choices for KineticOS, kept apart from the .nfc files so those stay
// compatible with stock firmware and companion apps.
// File format: one "CardName=icon_id" line per card in /ext/nfc/.kinetic_icons.

#define NFC_KINETIC_ICONS_PATH EXT_PATH("nfc/.kinetic_icons")

/** Returns the saved icon for a card name, or KineticCardIconCard when none is saved. */
KineticCardIcon nfc_kinetic_icon_load(Storage* storage, const char* card_name);

/** Saves the icon for a card name. The default icon removes the entry. */
bool nfc_kinetic_icon_save(Storage* storage, const char* card_name, KineticCardIcon icon);

/** Moves an icon entry after a rename. */
void nfc_kinetic_icon_rename(Storage* storage, const char* old_name, const char* new_name);
