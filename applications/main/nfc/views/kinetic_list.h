#pragma once

#include <gui/view.h>

// Portrait (64 x 128) KineticOS list: header title, up to five 16 px rows, footer icons.
// Used by the NFC hub and the saved cards list. Back is left to the scene manager.

#define KINETIC_LIST_MAX_ITEMS (64)

typedef struct KineticList KineticList;

/** Called with the focused item index when OK is pressed. */
typedef void (*KineticListCallback)(void* context, uint32_t index);

KineticList* kinetic_list_alloc(void);

void kinetic_list_free(KineticList* list);

View* kinetic_list_get_view(KineticList* list);

/** Clears the title, items, empty text and selection. Keeps the callback. */
void kinetic_list_reset(KineticList* list);

void kinetic_list_set_title(KineticList* list, const char* title);

/** Text shown when the list has no items: a title line and a multi-line hint. */
void kinetic_list_set_empty_text(KineticList* list, const char* header, const char* body);

/** Appends an item. Returns false when the list is full. */
bool kinetic_list_add_item(KineticList* list, const char* label);

size_t kinetic_list_get_count(KineticList* list);

/** Copies the item label into label. Returns false for an out-of-range index. */
bool kinetic_list_get_item(KineticList* list, size_t index, FuriString* label);

/** Focuses index, clamped to the item count, and scrolls it into view. */
void kinetic_list_set_selected(KineticList* list, size_t index);

size_t kinetic_list_get_selected(KineticList* list);

void kinetic_list_set_callback(KineticList* list, KineticListCallback callback, void* context);
