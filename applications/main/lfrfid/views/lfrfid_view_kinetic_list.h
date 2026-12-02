#pragma once
#include <gui/view.h>

/** KineticOS portrait (64 x 128) list: RFID hub, Saved tags and tag actions. */

#define LFRFID_KINETIC_LIST_MAX_ITEMS 64

typedef struct LfRfidKineticList LfRfidKineticList;

typedef void (*LfRfidKineticListCallback)(void* context, uint32_t index);

LfRfidKineticList* lfrfid_kinetic_list_alloc(void);

void lfrfid_kinetic_list_free(LfRfidKineticList* list);

View* lfrfid_kinetic_list_get_view(LfRfidKineticList* list);

/** Remove all items, header and empty-state text, and reset the selection. */
void lfrfid_kinetic_list_reset(LfRfidKineticList* list);

void lfrfid_kinetic_list_set_header(LfRfidKineticList* list, const char* header);

/** Text shown when the list has no items: a title (split on '\n') and a hint. */
void lfrfid_kinetic_list_set_empty_text(
    LfRfidKineticList* list,
    const char* title,
    const char* hint);

/** Append an item. Returns false once LFRFID_KINETIC_LIST_MAX_ITEMS is reached. */
bool lfrfid_kinetic_list_add_item(LfRfidKineticList* list, const char* label);

/** Sort items alphabetically (case-insensitive insertion sort). */
void lfrfid_kinetic_list_sort(LfRfidKineticList* list);

size_t lfrfid_kinetic_list_get_count(LfRfidKineticList* list);

/** Copy the label of item `index` into `out`. Returns false if out of range. */
bool lfrfid_kinetic_list_get_item(LfRfidKineticList* list, size_t index, FuriString* out);

void lfrfid_kinetic_list_set_selected(LfRfidKineticList* list, size_t index);

size_t lfrfid_kinetic_list_get_selected(LfRfidKineticList* list);

/** OK on a focused item calls `callback(context, index)`. */
void lfrfid_kinetic_list_set_callback(
    LfRfidKineticList* list,
    LfRfidKineticListCallback callback,
    void* context);
