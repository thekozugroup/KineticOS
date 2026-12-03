// SPDX-License-Identifier: GPL-3.0-only
// KineticOS Memory: live heap meter and opt-in heap log. Clean-room implementation.
//
// The screen shows the Furi heap as the allocator sees it: bytes free now, the lowest
// free value since boot, the largest single free block and the heap size. An app crashes
// with "out of memory" when one malloc asks for more than the largest free block, which
// can happen with plenty of total free heap when the heap is fragmented.
//
// OK turns the watchdog log on or off. While it is on, the desktop service appends one
// line per app start and exit to /ext/kinetic-mem.log, and the exit line carries the
// change in free heap since that app started (d=). A delta that keeps going negative for
// the same app is a leak. Up appends a snapshot line from this screen.
#include <furi.h>
#include <gui/gui.h>
#include <input/input.h>
#include <storage/storage.h>

#include <stdio.h>
#include <string.h>

/* Shared with applications/services/desktop/desktop.c. */
#define KMEM_DIR      EXT_PATH("apps_data/kinetic_memory")
#define KMEM_FLAG     EXT_PATH("apps_data/kinetic_memory/watch")
#define KMEM_LOG_PATH EXT_PATH("kinetic-mem.log")
#define KMEM_LOG_MAX  (16 * 1024)

#define KMEM_REFRESH_MS 500
#define KMEM_LOW_FREE   (20 * 1024) /* Below this, large apps may fail to start. */
#define KMEM_TIGHT_BLK  (12 * 1024) /* Below this, one large malloc may fail. */
#define KMEM_NOTICE_MS  1500

/* 64 x 128 portrait layout, following documentation/UI-Kit.md. */
#define SCREEN_W       64
#define MARGIN         4
#define CONTENT_W      (SCREEN_W - 2 * MARGIN)
#define TITLE_Y        4
#define RULE_Y         15
#define CHIP_Y         20
#define CHIP_H         15
#define CHIP_PAD       8
#define CHIP_TEXT_BASE 11
#define ROW_Y          46
#define ROW_PITCH      11
#define BAR_Y          90
#define BAR_H          6
#define HINT_Y         109
#define FOOTER_Y       116
#define ICON_CENTER_X  26
#define ICON_RIGHT_X   49

typedef struct {
    size_t free_heap;
    size_t min_free;
    size_t max_block;
    size_t total;
} KmemSample;

typedef struct {
    KmemSample sample;
    bool watching;
    char notice[16];
    uint32_t notice_tick;
} KmemState;

typedef struct {
    Gui* gui;
    ViewPort* view_port;
    FuriMessageQueue* queue;
    FuriMutex* mutex;
    Storage* storage;
    KmemState state;
} KmemApp;

/* ---- heap and log ---- */

static void kmem_sample(KmemSample* sample) {
    sample->free_heap = memmgr_get_free_heap();
    sample->min_free = memmgr_get_minimum_free_heap();
    sample->max_block = memmgr_heap_get_max_free_block();
    sample->total = memmgr_get_total_heap();
}

/* Appends one line, restarting the file once it passes KMEM_LOG_MAX. */
static bool kmem_log(Storage* storage, const char* event, const KmemSample* sample) {
    char line[96];
    int len = snprintf(
        line,
        sizeof(line),
        "%lu %s free=%u min=%u blk=%u\n",
        (unsigned long)furi_get_tick(),
        event,
        (unsigned)sample->free_heap,
        (unsigned)sample->min_free,
        (unsigned)sample->max_block);
    if(len <= 0) return false;
    if((size_t)len >= sizeof(line)) len = sizeof(line) - 1;

    bool ok = false;
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, KMEM_LOG_PATH, FSAM_WRITE, FSOM_OPEN_APPEND)) {
        if(storage_file_size(file) > KMEM_LOG_MAX) {
            storage_file_close(file);
            storage_file_open(file, KMEM_LOG_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS);
        }
        if(storage_file_is_open(file)) {
            ok = storage_file_write(file, line, (size_t)len) == (size_t)len;
        }
    }
    storage_file_close(file);
    storage_file_free(file);
    return ok;
}

static bool kmem_set_watching(Storage* storage, bool on) {
    if(!on) {
        /* Removes only this app's flag; the log itself is kept. */
        return storage_simply_remove(storage, KMEM_FLAG);
    }
    storage_simply_mkdir(storage, EXT_PATH("apps_data"));
    storage_simply_mkdir(storage, KMEM_DIR);
    File* file = storage_file_alloc(storage);
    const bool ok = storage_file_open(file, KMEM_FLAG, FSAM_WRITE, FSOM_CREATE_ALWAYS);
    storage_file_close(file);
    storage_file_free(file);
    return ok;
}

/* ---- drawing ---- */

static void kmem_format_kb(char* out, size_t size, size_t bytes) {
    /* One decimal below 100 KB, whole KB above, so values fit the 56 px column. */
    const unsigned tenths = (unsigned)((bytes * 10u + 512u) / 1024u);
    if(tenths < 1000u) {
        snprintf(out, size, "%u.%uK", tenths / 10u, tenths % 10u);
    } else {
        snprintf(out, size, "%uK", (tenths + 5u) / 10u);
    }
}

static void kmem_draw_chip(Canvas* canvas, const char* label, bool filled) {
    canvas_set_font(canvas, FontSecondary);
    int32_t width = (int32_t)canvas_string_width(canvas, label) + 2 * CHIP_PAD;
    if(width > CONTENT_W) width = CONTENT_W;
    const int32_t x = (SCREEN_W - width) / 2;
    canvas_set_color(canvas, ColorBlack);
    if(filled) {
        canvas_draw_box(canvas, x, CHIP_Y, (size_t)width, CHIP_H);
        canvas_set_color(canvas, ColorWhite);
    } else {
        canvas_draw_frame(canvas, x, CHIP_Y, (size_t)width, CHIP_H);
    }
    canvas_draw_str_aligned(
        canvas, x + width / 2, CHIP_Y + CHIP_TEXT_BASE, AlignCenter, AlignBottom, label);
    canvas_set_color(canvas, ColorBlack);
}

static void kmem_draw_row(Canvas* canvas, int32_t y, const char* label, size_t bytes) {
    char value[12];
    kmem_format_kb(value, sizeof(value), bytes);
    canvas_draw_str_aligned(canvas, MARGIN, y, AlignLeft, AlignBottom, label);
    canvas_draw_str_aligned(canvas, SCREEN_W - MARGIN, y, AlignRight, AlignBottom, value);
}

static void kmem_draw_icon_toggle(Canvas* canvas, int32_t x, int32_t y) {
    for(int32_t d = 0; d < 2; d++) {
        canvas_draw_line(canvas, x + 2, y + 4 + d, x + 5, y + 1 + d);
        canvas_draw_line(canvas, x + 6, y + 1 + d, x + 9, y + 4 + d);
        canvas_draw_line(canvas, x + 2, y + 7 - d, x + 5, y + 10 - d);
        canvas_draw_line(canvas, x + 6, y + 10 - d, x + 9, y + 7 - d);
    }
}

static void kmem_draw_icon_back(Canvas* canvas, int32_t x, int32_t y) {
    canvas_draw_line(canvas, x + 1, y + 4, x + 9, y + 4);
    canvas_draw_line(canvas, x + 1, y + 4, x + 4, y + 1);
    canvas_draw_line(canvas, x + 1, y + 4, x + 4, y + 7);
    canvas_draw_line(canvas, x + 9, y + 4, x + 10, y + 5);
    canvas_draw_line(canvas, x + 10, y + 5, x + 10, y + 8);
    canvas_draw_line(canvas, x + 10, y + 8, x + 9, y + 9);
    canvas_draw_line(canvas, x + 9, y + 9, x + 3, y + 9);
}

static void kmem_draw(Canvas* canvas, const KmemState* state) {
    const KmemSample* s = &state->sample;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, MARGIN, TITLE_Y, AlignLeft, AlignTop, "Memory");
    canvas_draw_line(canvas, MARGIN, RULE_Y, SCREEN_W - MARGIN - 1, RULE_Y);

    if(s->free_heap < KMEM_LOW_FREE) {
        kmem_draw_chip(canvas, "Low", true);
    } else if(s->max_block < KMEM_TIGHT_BLK) {
        kmem_draw_chip(canvas, "Tight", true);
    } else {
        kmem_draw_chip(canvas, "Healthy", false);
    }

    canvas_set_font(canvas, FontSecondary);
    kmem_draw_row(canvas, ROW_Y, "Free", s->free_heap);
    kmem_draw_row(canvas, ROW_Y + ROW_PITCH, "Block", s->max_block);
    kmem_draw_row(canvas, ROW_Y + 2 * ROW_PITCH, "Lowest", s->min_free);
    kmem_draw_row(canvas, ROW_Y + 3 * ROW_PITCH, "Heap", s->total);

    /* Used share of the heap. */
    canvas_draw_frame(canvas, MARGIN, BAR_Y, CONTENT_W, BAR_H);
    if(s->total) {
        const size_t used = s->total > s->free_heap ? s->total - s->free_heap : 0;
        const size_t fill = (used * (CONTENT_W - 2)) / s->total;
        if(fill) canvas_draw_box(canvas, MARGIN + 1, BAR_Y + 1, fill, BAR_H - 2);
    }

    const bool notice = state->notice[0] &&
                        (furi_get_tick() - state->notice_tick) < furi_ms_to_ticks(KMEM_NOTICE_MS);
    canvas_draw_str_aligned(
        canvas,
        SCREEN_W / 2,
        HINT_Y,
        AlignCenter,
        AlignBottom,
        notice ? state->notice : (state->watching ? "Log: on" : "Log: off"));

    kmem_draw_icon_toggle(canvas, ICON_CENTER_X, FOOTER_Y);
    kmem_draw_icon_back(canvas, ICON_RIGHT_X, FOOTER_Y);
}

/* ---- callbacks ---- */

static void kmem_draw_callback(Canvas* canvas, void* context) {
    KmemApp* app = context;
    KmemState snapshot;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    snapshot = app->state;
    furi_mutex_release(app->mutex);
    kmem_draw(canvas, &snapshot);
}

static void kmem_input_callback(InputEvent* event, void* context) {
    KmemApp* app = context;
    furi_message_queue_put(app->queue, event, FuriWaitForever);
}

static void kmem_set_notice(KmemApp* app, const char* text) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    strlcpy(app->state.notice, text, sizeof(app->state.notice));
    app->state.notice_tick = furi_get_tick();
    furi_mutex_release(app->mutex);
}

/* Returns true when the app should exit. Storage work runs outside the mutex. */
static bool kmem_handle_input(KmemApp* app, const InputEvent* event) {
    if(event->type != InputTypeShort) return false;

    if(event->key == InputKeyBack) return true;

    if(event->key == InputKeyOk) {
        const bool on = !app->state.watching;
        if(kmem_set_watching(app->storage, on)) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            app->state.watching = on;
            furi_mutex_release(app->mutex);
            if(on) {
                KmemSample sample;
                kmem_sample(&sample);
                kmem_log(app->storage, "watch", &sample);
            }
        } else {
            kmem_set_notice(app, "No SD card");
        }
    } else if(event->key == InputKeyUp) {
        KmemSample sample;
        kmem_sample(&sample);
        kmem_set_notice(app, kmem_log(app->storage, "snap", &sample) ? "Logged" : "No SD card");
    }
    return false;
}

/* ---- entry point ---- */

int32_t kinetic_memory_app(void* p) {
    UNUSED(p);
    KmemApp* app = malloc(sizeof(KmemApp));
    memset(app, 0, sizeof(*app));

    app->queue = furi_message_queue_alloc(8, sizeof(InputEvent));
    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->storage = furi_record_open(RECORD_STORAGE);

    app->state.watching = storage_file_exists(app->storage, KMEM_FLAG);
    kmem_sample(&app->state.sample);

    app->view_port = view_port_alloc();
    view_port_set_orientation(app->view_port, ViewPortOrientationVertical);
    view_port_draw_callback_set(app->view_port, kmem_draw_callback, app);
    view_port_input_callback_set(app->view_port, kmem_input_callback, app);

    app->gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);

    InputEvent event;
    bool exit = false;
    while(!exit) {
        if(furi_message_queue_get(app->queue, &event, KMEM_REFRESH_MS) == FuriStatusOk) {
            exit = kmem_handle_input(app, &event);
        }
        KmemSample sample;
        kmem_sample(&sample);
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        app->state.sample = sample;
        furi_mutex_release(app->mutex);
        view_port_update(app->view_port);
    }

    view_port_enabled_set(app->view_port, false);
    gui_remove_view_port(app->gui, app->view_port);
    furi_record_close(RECORD_GUI);
    view_port_free(app->view_port);
    furi_record_close(RECORD_STORAGE);
    furi_mutex_free(app->mutex);
    furi_message_queue_free(app->queue);
    free(app);
    return 0;
}
