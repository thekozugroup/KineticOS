#include "kinetic_grid.h"

#include <furi.h>
#include <gui/elements.h>
#include <assets_icons.h>

// Portrait 64 x 128 card grid: 2 columns x 3 rows of 26 x 20 cells, one page
// at a time. The focused card's name is drawn under the grid; the position
// counter sits in the left footer slot. Keys arrive remapped for portrait by
// the view port (physical Up/Down move left/right, Left/Right move rows).

#define KINETIC_GRID_COLUMNS     (2)
#define KINETIC_GRID_ROWS        (3)
#define KINETIC_GRID_PAGE_ITEMS  (KINETIC_GRID_COLUMNS * KINETIC_GRID_ROWS)

#define KINETIC_GRID_CELL_W      (26)
#define KINETIC_GRID_CELL_H      (20)
#define KINETIC_GRID_CELL_RADIUS (4)
#define KINETIC_GRID_COLUMN_WIDTH (30)
#define KINETIC_GRID_COLUMN_X0    (2)
#define KINETIC_GRID_GRID_TOP     (22)
#define KINETIC_GRID_ROW_PITCH    (24)

#define KINETIC_GRID_NAME_MAX           (24)
#define KINETIC_GRID_STORE_NAME_BYTES   (KINETIC_GRID_NAME_MAX + 1)

struct KineticGridStore {
    FuriString* folder;
    size_t capacity;
    size_t count;
    char* names; // capacity x KINETIC_GRID_STORE_NAME_BYTES
};

struct KineticGrid {
    View* view;
    KineticGridCallback callback;
    void* context;
};

typedef struct {
    const KineticGridStore* store; // Owned by the scene; read-only while drawn
    FuriString* title;
    FuriString* empty_header;
    FuriString* empty_body;
    FuriString* scratch; // Draw-time buffer, allocated once so drawing never mallocs
    size_t selected;
} KineticGridModel;

KineticGridStore* kinetic_grid_store_alloc(const char* folder, size_t capacity) {
    KineticGridStore* store = malloc(sizeof(KineticGridStore));
    store->folder = furi_string_alloc_set(folder);
    store->capacity = capacity;
    store->count = 0;
    // calloc(0) becomes pvPortMalloc(0), which asserts. An empty folder is valid.
    store->names = capacity ? calloc(capacity, KINETIC_GRID_STORE_NAME_BYTES) : NULL;
    return store;
}

void kinetic_grid_store_free(KineticGridStore* store) {
    if(!store) return;
    furi_string_free(store->folder);
    free(store->names);
    free(store);
}

size_t kinetic_grid_store_capacity(const KineticGridStore* store) {
    return store ? store->capacity : 0;
}

const char* kinetic_grid_store_folder(const KineticGridStore* store) {
    return store ? furi_string_get_cstr(store->folder) : "";
}

bool kinetic_grid_store_insert(KineticGridStore* store, size_t index, const char* name) {
    if(!store || store->count >= store->capacity) return false;
    if(index > store->count) index = store->count;
    // Shift the tail up one slot, then write the new name in place
    memmove(
        store->names + (index + 1) * KINETIC_GRID_STORE_NAME_BYTES,
        store->names + index * KINETIC_GRID_STORE_NAME_BYTES,
        (store->count - index) * KINETIC_GRID_STORE_NAME_BYTES);
    store->count++;
    char* dst = store->names + index * KINETIC_GRID_STORE_NAME_BYTES;
    size_t len = 0;
    while(len < KINETIC_GRID_STORE_NAME_BYTES - 1 && name[len] != '\0') len++;
    memcpy(dst, name, len);
    dst[len] = '\0';
    return true;
}

bool kinetic_grid_store_add(KineticGridStore* store, const char* name) {
    if(!store) return false;
    return kinetic_grid_store_insert(store, store->count, name);
}

size_t kinetic_grid_store_count(const KineticGridStore* store) {
    return store ? store->count : 0;
}

const char* kinetic_grid_store_get(const KineticGridStore* store, size_t index) {
    if(!store || index >= store->count) return NULL;
    return store->names + index * KINETIC_GRID_STORE_NAME_BYTES;
}

int kinetic_grid_store_find(const KineticGridStore* store, const char* name) {
    if(!store) return -1;
    for(size_t i = 0; i < store->count; i++) {
        if(strcasecmp(kinetic_grid_store_get(store, i), name) == 0) return (int)i;
    }
    return -1;
}

// "ACFig_KK_Slider" -> "KK Slider": drop the leading underscore group when the
// name has more than one, and turn the remaining underscores into spaces.
static void kinetic_grid_beautify(FuriString* name) {
    const char* s = furi_string_get_cstr(name);
    const char* first = strchr(s, '_');
    if(first && strchr(first + 1, '_')) {
        furi_string_right(name, (size_t)(first - s) + 1);
    }
    furi_string_replace_all_str(name, "_", " ");
    while(!furi_string_empty(name) &&
          furi_string_get_char(name, furi_string_size(name) - 1) == ' ') {
        furi_string_left(name, furi_string_size(name) - 1);
    }
}

// A short hint of the name inside the cell; the full name shows under the grid.
static void kinetic_grid_draw_cell(
    Canvas* canvas,
    size_t column,
    size_t row,
    const char* name,
    bool focused,
    FuriString* scratch) {
    UNUSED(row);
    const int32_t x = KINETIC_GRID_COLUMN_X0 + (int32_t)column * KINETIC_GRID_COLUMN_WIDTH;
    const int32_t y = KINETIC_GRID_GRID_TOP + (int32_t)row * KINETIC_GRID_ROW_PITCH;
    canvas_set_color(canvas, ColorBlack);
    if(focused) {
        canvas_draw_rbox(
            canvas, x, y, KINETIC_GRID_CELL_W, KINETIC_GRID_CELL_H, KINETIC_GRID_CELL_RADIUS);
        canvas_set_color(canvas, ColorWhite);
    } else {
        canvas_draw_rframe(
            canvas, x, y, KINETIC_GRID_CELL_W, KINETIC_GRID_CELL_H, KINETIC_GRID_CELL_RADIUS);
    }

    furi_string_set(scratch, name);
    kinetic_grid_beautify(scratch);
    if(furi_string_size(scratch) > 4) furi_string_left(scratch, 4);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(
        canvas,
        x + KINETIC_GRID_CELL_W / 2,
        y + KINETIC_GRID_CELL_H / 2,
        AlignCenter,
        AlignCenter,
        furi_string_get_cstr(scratch));
    canvas_set_color(canvas, ColorBlack);
}

static void kinetic_grid_draw_callback(Canvas* canvas, void* _model) {
    KineticGridModel* model = _model;
    const KineticGridStore* store = model->store;
    const size_t count = kinetic_grid_store_count(store);
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(
        canvas, 4, 12, AlignLeft, AlignBottom, furi_string_get_cstr(model->title));
    canvas_draw_line(canvas, 4, 15, 59, 15);

    if(count == 0) {
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(
            canvas, 32, 44, AlignCenter, AlignTop, furi_string_get_cstr(model->empty_header));
        canvas_set_font(canvas, FontSecondary);
        elements_multiline_text_aligned(
            canvas, 32, 60, AlignCenter, AlignTop, furi_string_get_cstr(model->empty_body));
        canvas_draw_icon(canvas, 49, 116, &I_KineticActionBack_12x12);
        return;
    }

    if(model->selected >= count) model->selected = count - 1;

    // The selection's page is the visible window.
    const size_t page = model->selected / KINETIC_GRID_PAGE_ITEMS;
    const size_t first = page * KINETIC_GRID_PAGE_ITEMS;
    const size_t last = MIN(count, first + KINETIC_GRID_PAGE_ITEMS);

    FuriString* scratch = model->scratch;
    for(size_t index = first; index < last; index++) {
        const size_t cell = index - first;
        kinetic_grid_draw_cell(
            canvas,
            cell % KINETIC_GRID_COLUMNS,
            cell / KINETIC_GRID_COLUMNS,
            kinetic_grid_store_get(store, index),
            index == model->selected,
            scratch);
    }

    // Focused name under the grid, ellipsised to the content column.
    canvas_set_font(canvas, FontSecondary);
    furi_string_set(scratch, kinetic_grid_store_get(store, model->selected));
    kinetic_grid_beautify(scratch);
    elements_string_fit_width(canvas, scratch, 56);
    canvas_draw_str_aligned(canvas, 4, 112, AlignLeft, AlignBottom, furi_string_get_cstr(scratch));

    // Footer: position, Open and Back icons.
    canvas_set_font(canvas, FontSecondary);
    if(count > KINETIC_GRID_PAGE_ITEMS) {
        char position[24];
        snprintf(position, sizeof(position), "%zu/%zu", model->selected + 1, count);
        canvas_draw_str(canvas, 4, 125, position);
    }
    canvas_draw_icon(canvas, 26, 116, &I_KineticActionNext_12x12);
    canvas_draw_icon(canvas, 49, 116, &I_KineticActionBack_12x12);
}

// Two-column navigation that wraps inside its column and row, so the user can
// keep moving through the whole set; the page follows the selection.
static size_t kinetic_grid_next(size_t selected, size_t count, InputKey key) {
    const size_t column = selected % KINETIC_GRID_COLUMNS;
    size_t bottom = column;
    while(bottom + KINETIC_GRID_COLUMNS < count) bottom += KINETIC_GRID_COLUMNS;

    switch(key) {
    case InputKeyUp:
        if(selected >= KINETIC_GRID_COLUMNS) return selected - KINETIC_GRID_COLUMNS;
        return bottom; // top row wraps to the bottom of the column
    case InputKeyDown: {
        const size_t next = selected + KINETIC_GRID_COLUMNS;
        if(next < count) return next;
        return column; // bottom of the column wraps to the top
    }
    case InputKeyLeft:
        if(column > 0) return selected - 1;
        if(selected + 1 < count) return selected + 1;
        break;
    case InputKeyRight:
        if(column + 1 < KINETIC_GRID_COLUMNS && selected + 1 < count) return selected + 1;
        if(selected >= KINETIC_GRID_COLUMNS) return selected - 1;
        break;
    default:
        break;
    }
    return selected;
}

static bool kinetic_grid_input_callback(InputEvent* event, void* context) {
    KineticGrid* grid = context;
    bool consumed = false;

    if(event->type == InputTypeShort || event->type == InputTypeRepeat) {
        switch(event->key) {
        case InputKeyUp:
        case InputKeyDown:
        case InputKeyLeft:
        case InputKeyRight:
            with_view_model(
                grid->view,
                KineticGridModel * model,
                {
                    const size_t count = kinetic_grid_store_count(model->store);
                    if(count > 0) {
                        model->selected = kinetic_grid_next(model->selected, count, event->key);
                    }
                },
                true);
            consumed = true;
            break;
        default:
            break;
        }
    }

    if(event->type == InputTypeShort && event->key == InputKeyOk) {
        size_t count = 0;
        size_t selected = 0;
        with_view_model(
            grid->view,
            KineticGridModel * model,
            {
                count = kinetic_grid_store_count(model->store);
                selected = model->selected;
            },
            false);
        if(count > 0 && grid->callback) {
            grid->callback(grid->context, (uint32_t)selected);
        }
        consumed = true;
    }

    // Back falls through to the scene manager.
    return consumed;
}

KineticGrid* kinetic_grid_alloc(void) {
    KineticGrid* grid = malloc(sizeof(KineticGrid));
    grid->callback = NULL;
    grid->context = NULL;
    grid->view = view_alloc();
    view_set_orientation(grid->view, ViewOrientationVertical);
    view_allocate_model(grid->view, ViewModelTypeLocking, sizeof(KineticGridModel));
    view_set_context(grid->view, grid);
    view_set_draw_callback(grid->view, kinetic_grid_draw_callback);
    view_set_input_callback(grid->view, kinetic_grid_input_callback);

    with_view_model(
        grid->view,
        KineticGridModel * model,
        {
            model->store = NULL;
            model->title = furi_string_alloc();
            model->empty_header = furi_string_alloc();
            model->empty_body = furi_string_alloc();
            model->scratch = furi_string_alloc();
            model->selected = 0;
        },
        false);

    return grid;
}

void kinetic_grid_free(KineticGrid* grid) {
    furi_check(grid);
    kinetic_grid_reset(grid);
    with_view_model(
        grid->view,
        KineticGridModel * model,
        {
            furi_string_free(model->title);
            furi_string_free(model->empty_header);
            furi_string_free(model->empty_body);
            furi_string_free(model->scratch);
        },
        false);
    view_free(grid->view);
    free(grid);
}

View* kinetic_grid_get_view(KineticGrid* grid) {
    furi_check(grid);
    return grid->view;
}

void kinetic_grid_reset(KineticGrid* grid) {
    furi_check(grid);
    with_view_model(
        grid->view,
        KineticGridModel * model,
        {
            model->store = NULL;
            furi_string_reset(model->title);
            furi_string_reset(model->empty_header);
            furi_string_reset(model->empty_body);
            model->selected = 0;
        },
        true);
}

void kinetic_grid_set_store(KineticGrid* grid, const KineticGridStore* store) {
    furi_check(grid);
    with_view_model(
        grid->view,
        KineticGridModel * model,
        {
            model->store = store;
            model->selected = 0;
        },
        true);
}

void kinetic_grid_set_title(KineticGrid* grid, const char* title) {
    furi_check(grid);
    with_view_model(
        grid->view, KineticGridModel * model, { furi_string_set(model->title, title); }, true);
}

void kinetic_grid_set_empty_text(KineticGrid* grid, const char* header, const char* body) {
    furi_check(grid);
    with_view_model(
        grid->view,
        KineticGridModel * model,
        {
            furi_string_set(model->empty_header, header);
            furi_string_set(model->empty_body, body);
        },
        true);
}

void kinetic_grid_set_selected(KineticGrid* grid, size_t index) {
    furi_check(grid);
    with_view_model(
        grid->view,
        KineticGridModel * model,
        {
            const size_t count = kinetic_grid_store_count(model->store);
            model->selected = MIN(index, count ? count - 1 : 0);
        },
        true);
}

size_t kinetic_grid_get_selected(KineticGrid* grid) {
    furi_check(grid);
    size_t selected = 0;
    with_view_model(grid->view, KineticGridModel * model, { selected = model->selected; }, false);
    return selected;
}

void kinetic_grid_set_callback(KineticGrid* grid, KineticGridCallback callback, void* context) {
    furi_check(grid);
    grid->callback = callback;
    grid->context = context;
}
