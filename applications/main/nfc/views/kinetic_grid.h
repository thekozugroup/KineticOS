#pragma once

#include <gui/view.h>

// Portrait (64 x 128) KineticOS card grid: header title, a 2 x 3 grid of focusable
// cells, the focused name under the grid, footer icons. The scene manager handles Back.

// Item names live in a KineticGridStore the scene owns: fixed-size slots so a
// set of hundreds of dumps never touches the heap while drawing.

#define KINETIC_GRID_NAME_MAX (24)

typedef struct KineticGrid KineticGrid;
typedef struct KineticGridStore KineticGridStore;

/** Called with the focused item index when OK is pressed. */
typedef void (*KineticGridCallback)(void* context, uint32_t index);

KineticGridStore* kinetic_grid_store_alloc(const char* folder, size_t capacity);

void kinetic_grid_store_free(KineticGridStore* store);

size_t kinetic_grid_store_capacity(const KineticGridStore* store);

/** Folder the items live in, as passed to alloc. */
const char* kinetic_grid_store_folder(const KineticGridStore* store);

/** Appends a name (case-insensitive duplicates are the caller's job to avoid).
 * Returns false when full. Names longer than KINETIC_GRID_NAME_MAX are truncated.
 */
bool kinetic_grid_store_add(KineticGridStore* store, const char* name);
bool kinetic_grid_store_insert(KineticGridStore* store, size_t index, const char* name);

size_t kinetic_grid_store_count(const KineticGridStore* store);

const char* kinetic_grid_store_get(const KineticGridStore* store, size_t index);

/** Index of the name, or -1 when not present. */
int kinetic_grid_store_find(const KineticGridStore* store, const char* name);

KineticGrid* kinetic_grid_alloc(void);

void kinetic_grid_free(KineticGrid* grid);

View* kinetic_grid_get_view(KineticGrid* grid);

/** Clears the title, store, empty text and selection. Keeps the callback. */
void kinetic_grid_reset(KineticGrid* grid);

/** Points the grid at the scene-owned store. Must be called before drawing. */
void kinetic_grid_set_store(KineticGrid* grid, const KineticGridStore* store);

void kinetic_grid_set_title(KineticGrid* grid, const char* title);

/** Text shown when the grid has no items: a title line and a multi-line hint. */
void kinetic_grid_set_empty_text(KineticGrid* grid, const char* header, const char* body);

/** Focuses index, clamped to the item count. */
void kinetic_grid_set_selected(KineticGrid* grid, size_t index);

size_t kinetic_grid_get_selected(KineticGrid* grid);

void kinetic_grid_set_callback(KineticGrid* grid, KineticGridCallback callback, void* context);
