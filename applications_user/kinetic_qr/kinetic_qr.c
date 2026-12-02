#include "kinetic_qr_encode.h"

#include <furi.h>
#include <gui/gui.h>
#include <input/input.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

/* 64 x 128 portrait, KineticOS UI Kit.
 *   0..15    header: title at (4, 4), rule x = 4..59 at y = 14
 *   16..111  content: rows at pitch 15, or the QR code and its text
 *   112..127 footer: 12 px slots at x = 4 (status), 26 (OK), 49 (Back), y = 116
 */
#define SCREEN_W      64
#define MARGIN        4
#define CONTENT_W     (SCREEN_W - 2 * MARGIN)
#define RULE_Y        14
#define ROW_Y         18
#define ROW_PITCH     15
#define ROW_H         14
#define ROWS_VISIBLE  6
#define CHIP_H        15
#define CHIP_PAD      8
#define FOOTER_Y      116
#define SLOT_LEFT_X   4
#define SLOT_CENTER_X 26
#define SLOT_RIGHT_X  49
#define TEXT_BOTTOM   109
#define QR_CENTER_Y   46
#define QR_QUIET_MIN  6 /* px of white each side before 2 px modules are used */

#define KQR_DIR        EXT_PATH("qrcodes")
#define KQR_OWNER_PATH APP_DATA_PATH("owner.txt")
#define KQR_ENTRY_MAX  32
#define KQR_NAME_MAX   64
#define KQR_FILE_MAX   1024
#define KQR_TEXT_MAX   160

static const char kqr_sample_payload[] = "KineticOS QR Card sample";

typedef enum {
    EntryOwner,
    EntrySample,
    EntryFile,
} EntryKind;

typedef struct {
    EntryKind kind;
    char name[KQR_NAME_MAX];
} Entry;

typedef enum {
    ScreenMenu,
    ScreenCard,
} Screen;

typedef struct {
    Gui* gui;
    ViewPort* view_port;
    FuriMessageQueue* queue;
    FuriMutex* mutex;
    Storage* storage;
    NotificationApp* notifications;

    Entry entries[KQR_ENTRY_MAX];
    uint8_t count;
    uint8_t cursor;
    uint8_t top;
    bool sample;

    Screen screen;
    char title[KQR_NAME_MAX];
    char text[KQR_TEXT_MAX];
    bool has_code;
    bool bright;
    KqrCode code;

    char file_buf[KQR_FILE_MAX];
} KqrApp;

int32_t kinetic_qr_app(void* p);

/* ---- text helpers ---- */

static bool kqr_has_ext(const char* name, const char* ext) {
    const char* dot = strrchr(name, '.');
    return dot && strcasecmp(dot, ext) == 0;
}

/* Shortens `text` (a buffer of `size` bytes) in place, ending in "..", until
 * it fits `max_w`. */
static void kqr_fit(Canvas* canvas, char* text, size_t size, size_t max_w) {
    if(size < 3 || canvas_string_width(canvas, text) <= max_w) return;
    char trial[KQR_NAME_MAX + 3];
    size_t len = strlen(text);
    if(len > size - 3) len = size - 3;
    if(len > KQR_NAME_MAX) len = KQR_NAME_MAX;
    for(; len > 0; len--) {
        text[len] = '\0';
        snprintf(trial, sizeof(trial), "%s..", text);
        if(canvas_string_width(canvas, trial) <= max_w) break;
    }
    text[len] = '\0';
    strlcpy(text + len, "..", 3);
}

/* Wraps `text` into the content column from baseline `y`, breaking at spaces
 * where possible and inside long words (URLs) otherwise. '\n' starts a line.
 * The last allowed line ends in ".." when text remains. */
static void kqr_draw_text(Canvas* canvas, int32_t y, const char* text, uint8_t max_lines) {
    char line[KQR_TEXT_MAX + 3];
    const char* p = text;
    for(uint8_t n = 0; n < max_lines && *p; n++) {
        while(*p == ' ')
            p++;
        size_t len = 0;
        size_t brk = 0;
        while(p[len] && p[len] != '\n' && len < KQR_TEXT_MAX) {
            memcpy(line, p, len + 1);
            line[len + 1] = '\0';
            if(canvas_string_width(canvas, line) > CONTENT_W) break;
            len++;
            if(p[len] == ' ') brk = len;
        }
        const bool line_end = p[len] == '\0' || p[len] == '\n';
        size_t take = (!line_end && brk > 0) ? brk : len;
        if(take == 0 && !line_end) take = 1;
        memcpy(line, p, take);
        line[take] = '\0';

        const char* next = p + take;
        while(*next == ' ')
            next++;
        if(*next == '\n') next++;

        if(n + 1 == max_lines && *next) {
            /* Force the ellipsis onto the last line. */
            char trial[sizeof(line) + 2];
            snprintf(trial, sizeof(trial), "%s..", line);
            while(take > 0 && canvas_string_width(canvas, trial) > CONTENT_W) {
                line[--take] = '\0';
                snprintf(trial, sizeof(trial), "%s..", line);
            }
            /* trial now fits CONTENT_W, so it is far shorter than line. */
            strlcpy(line, trial, sizeof(line));
        }
        canvas_draw_str(canvas, MARGIN, y, line);
        y += 10;
        p = next;
    }
}

/* ---- drawing ---- */

typedef enum {
    IconNone,
    IconOpen,
    IconLight,
    IconBack,
} FooterIcon;

static void kqr_draw_icon(Canvas* canvas, int32_t x, int32_t y, FooterIcon icon) {
    switch(icon) {
    case IconOpen:
        canvas_draw_box(canvas, x + 1, y + 5, 9, 2);
        canvas_draw_line(canvas, x + 10, y + 5, x + 6, y + 1);
        canvas_draw_line(canvas, x + 10, y + 6, x + 6, y + 10);
        canvas_draw_line(canvas, x + 9, y + 5, x + 6, y + 2);
        canvas_draw_line(canvas, x + 9, y + 6, x + 6, y + 9);
        break;
    case IconLight:
        /* Sun: solid core with eight rays. */
        canvas_draw_box(canvas, x + 4, y + 4, 4, 4);
        canvas_draw_line(canvas, x + 5, y, x + 6, y);
        canvas_draw_line(canvas, x + 5, y + 11, x + 6, y + 11);
        canvas_draw_line(canvas, x, y + 5, x, y + 6);
        canvas_draw_line(canvas, x + 11, y + 5, x + 11, y + 6);
        canvas_draw_dot(canvas, x + 2, y + 2);
        canvas_draw_dot(canvas, x + 9, y + 2);
        canvas_draw_dot(canvas, x + 2, y + 9);
        canvas_draw_dot(canvas, x + 9, y + 9);
        break;
    case IconBack:
        canvas_draw_line(canvas, x + 1, y + 4, x + 9, y + 4);
        canvas_draw_line(canvas, x + 1, y + 4, x + 4, y + 1);
        canvas_draw_line(canvas, x + 1, y + 4, x + 4, y + 7);
        canvas_draw_line(canvas, x + 9, y + 4, x + 10, y + 5);
        canvas_draw_line(canvas, x + 10, y + 5, x + 10, y + 8);
        canvas_draw_line(canvas, x + 10, y + 8, x + 9, y + 9);
        canvas_draw_line(canvas, x + 9, y + 9, x + 3, y + 9);
        break;
    case IconNone:
    default:
        break;
    }
}

static void kqr_draw_footer(Canvas* canvas, const char* status, FooterIcon center) {
    canvas_set_color(canvas, ColorBlack);
    if(status) {
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, SLOT_LEFT_X, FOOTER_Y + 10, status);
    }
    kqr_draw_icon(canvas, SLOT_CENTER_X, FOOTER_Y, center);
    kqr_draw_icon(canvas, SLOT_RIGHT_X, FOOTER_Y, IconBack);
}

static void kqr_draw_header(Canvas* canvas, const char* title) {
    char buf[KQR_NAME_MAX];
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    strlcpy(buf, title, sizeof(buf));
    kqr_fit(canvas, buf, sizeof(buf), CONTENT_W);
    canvas_draw_str_aligned(canvas, MARGIN, 4, AlignLeft, AlignTop, buf);
    canvas_draw_line(canvas, MARGIN, RULE_Y, SCREEN_W - MARGIN - 1, RULE_Y);
}

/* Outlined (neutral) square chip, centred in the content column. */
static void kqr_draw_chip(Canvas* canvas, int32_t y, const char* label) {
    canvas_set_font(canvas, FontSecondary);
    size_t w = canvas_string_width(canvas, label) + 2 * CHIP_PAD;
    if(w > CONTENT_W) w = CONTENT_W;
    int32_t x = (SCREEN_W - (int32_t)w) / 2;
    canvas_draw_frame(canvas, x, y, w, CHIP_H);
    canvas_draw_str_aligned(
        canvas, SCREEN_W / 2, y + CHIP_H / 2 + 1, AlignCenter, AlignCenter, label);
}

static void kqr_entry_label(const Entry* entry, char* out, size_t size) {
    switch(entry->kind) {
    case EntryOwner:
        strlcpy(out, "Owner card", size);
        break;
    case EntrySample:
        strlcpy(out, "Sample", size);
        break;
    case EntryFile:
    default: {
        strlcpy(out, entry->name, size);
        char* dot = strrchr(out, '.');
        if(dot && dot != out) *dot = '\0';
        break;
    }
    }
}

static void kqr_draw_menu(Canvas* canvas, const KqrApp* app) {
    kqr_draw_header(canvas, "QR Card");
    canvas_set_font(canvas, FontSecondary);

    uint8_t shown = 0;
    for(uint8_t i = app->top; i < app->count && shown < ROWS_VISIBLE; i++, shown++) {
        const int32_t y = ROW_Y + ROW_PITCH * shown;
        char label[KQR_NAME_MAX];
        kqr_entry_label(&app->entries[i], label, sizeof(label));
        kqr_fit(canvas, label, sizeof(label), 52);
        canvas_set_color(canvas, ColorBlack);
        if(i == app->cursor) {
            canvas_draw_rbox(canvas, 2, y, 60, ROW_H, 4);
            canvas_set_color(canvas, ColorWhite);
        }
        canvas_draw_str(canvas, 6, y + 10, label);
        canvas_set_color(canvas, ColorBlack);
    }

    if(app->sample) {
        const int32_t chip_y = ROW_Y + ROW_PITCH * shown + 8;
        kqr_draw_chip(canvas, chip_y, "SAMPLE");
        kqr_draw_text(
            canvas, chip_y + CHIP_H + 12, "Add .qrcode or .txt files to qrcodes on SD.", 3);
    }

    char position[8];
    const char* status = NULL;
    if(app->count > ROWS_VISIBLE) {
        snprintf(position, sizeof(position), "%u/%u", app->cursor + 1u, (unsigned)app->count);
        status = position;
    }
    kqr_draw_footer(canvas, status, IconOpen);
}

static void kqr_draw_code(Canvas* canvas, const KqrCode* code, int32_t* bottom) {
    const int32_t size = code->size;
    const int32_t scale = (size * 2 + 2 * QR_QUIET_MIN <= SCREEN_W) ? 2 : 1;
    const int32_t px = size * scale;
    const int32_t x0 = (SCREEN_W - px) / 2;
    const int32_t y0 = QR_CENTER_Y - px / 2;
    canvas_set_color(canvas, ColorBlack);
    for(int32_t y = 0; y < size; y++) {
        for(int32_t x = 0; x < size; x++) {
            if(!kqr_module(code, (uint8_t)x, (uint8_t)y)) continue;
            if(scale == 1) {
                canvas_draw_dot(canvas, x0 + x, y0 + y);
            } else {
                canvas_draw_box(canvas, x0 + x * scale, y0 + y * scale, 2, 2);
            }
        }
    }
    *bottom = y0 + px;
}

static void kqr_draw_card(Canvas* canvas, const KqrApp* app) {
    kqr_draw_header(canvas, app->title);
    canvas_set_font(canvas, FontSecondary);
    if(app->has_code) {
        int32_t bottom = 0;
        kqr_draw_code(canvas, &app->code, &bottom);
        /* Text baseline 12 px under the code keeps a white quiet band. */
        const int32_t base = bottom + 12;
        const int32_t lines = base > TEXT_BOTTOM ? 0 : 1 + (TEXT_BOTTOM - base) / 10;
        canvas_set_font(canvas, FontSecondary);
        kqr_draw_text(canvas, base, app->text, (uint8_t)lines);
        kqr_draw_footer(canvas, app->bright ? "Lit" : NULL, IconLight);
    } else {
        kqr_draw_text(canvas, 28, app->text, 8);
        kqr_draw_footer(canvas, NULL, IconNone);
    }
}

static void kqr_draw_callback(Canvas* canvas, void* context) {
    KqrApp* app = context;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    canvas_clear(canvas);
    if(app->screen == ScreenCard) {
        kqr_draw_card(canvas, app);
    } else {
        kqr_draw_menu(canvas, app);
    }
    furi_mutex_release(app->mutex);
}

static void kqr_input_callback(InputEvent* event, void* context) {
    KqrApp* app = context;
    furi_message_queue_put(app->queue, event, FuriWaitForever);
}

/* ---- storage ---- */

/* Reads up to KQR_FILE_MAX - 1 bytes into app->file_buf. Returns false when
 * the file cannot be opened. */
static bool kqr_read_file(KqrApp* app, const char* path, size_t* out_len) {
    File* file = storage_file_alloc(app->storage);
    bool ok = storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING);
    size_t len = 0;
    if(ok) {
        len = storage_file_read(file, app->file_buf, KQR_FILE_MAX - 1);
    }
    app->file_buf[len] = '\0';
    storage_file_close(file);
    storage_file_free(file);
    *out_len = len;
    return ok;
}

/* Removes carriage returns and trailing whitespace in place. */
static size_t kqr_clean(char* text) {
    size_t w = 0;
    for(size_t r = 0; text[r]; r++) {
        if(text[r] != '\r') text[w++] = text[r];
    }
    while(w > 0 && (text[w - 1] == '\n' || text[w - 1] == ' ' || text[w - 1] == '\t'))
        w--;
    text[w] = '\0';
    return w;
}

/* Finds the "Message:" line of a .qrcode file and moves its value to the
 * start of the buffer. */
static bool kqr_extract_message(char* buf) {
    char* line = buf;
    while(line && *line) {
        if(strncmp(line, "Message:", 8) == 0) {
            char* value = line + 8;
            while(*value == ' ')
                value++;
            char* end = strchr(value, '\n');
            if(end) *end = '\0';
            memmove(buf, value, strlen(value) + 1);
            return true;
        }
        line = strchr(line, '\n');
        if(line) line++;
    }
    return false;
}

static void kqr_scan_dir(KqrApp* app) {
    app->count = 0;
    app->entries[app->count].kind = EntryOwner;
    app->entries[app->count].name[0] = '\0';
    app->count++;

    File* dir = storage_file_alloc(app->storage);
    if(storage_dir_open(dir, KQR_DIR)) {
        FileInfo info;
        char name[KQR_NAME_MAX];
        while(app->count < KQR_ENTRY_MAX && storage_dir_read(dir, &info, name, sizeof(name))) {
            if(info.flags & FSF_DIRECTORY) continue;
            if(name[0] == '.') continue;
            if(!kqr_has_ext(name, ".qrcode") && !kqr_has_ext(name, ".txt")) continue;
            /* Insertion sort by name, after the owner row. */
            uint8_t at = app->count;
            while(at > 1 && strcasecmp(app->entries[at - 1].name, name) > 0) {
                app->entries[at] = app->entries[at - 1];
                at--;
            }
            app->entries[at].kind = EntryFile;
            strlcpy(app->entries[at].name, name, sizeof(app->entries[at].name));
            app->count++;
        }
    }
    storage_dir_close(dir);
    storage_file_free(dir);

    app->sample = app->count == 1;
    if(app->sample) {
        app->entries[app->count].kind = EntrySample;
        app->entries[app->count].name[0] = '\0';
        app->count++;
    }
}

/* Loads and encodes the focused entry. Storage work happens without the lock;
 * the result is published under it. */
static void kqr_open_entry(KqrApp* app, const Entry* entry) {
    char title[KQR_NAME_MAX];
    char text[KQR_TEXT_MAX];
    const char* payload = NULL;
    size_t len = 0;
    text[0] = '\0';

    if(entry->kind == EntrySample) {
        strlcpy(title, "Sample", sizeof(title));
        payload = kqr_sample_payload;
        len = strlen(payload);
    } else if(entry->kind == EntryOwner) {
        strlcpy(title, "If found", sizeof(title));
        if(kqr_read_file(app, KQR_OWNER_PATH, &len)) {
            len = kqr_clean(app->file_buf);
            payload = app->file_buf;
        } else {
            strlcpy(
                text,
                "No owner card yet. Put your contact text in apps_data/kinetic_qr/owner.txt",
                sizeof(text));
        }
    } else {
        char path[sizeof(KQR_DIR) + KQR_NAME_MAX + 1];
        snprintf(path, sizeof(path), "%s/%s", KQR_DIR, entry->name);
        kqr_entry_label(entry, title, sizeof(title));
        if(!kqr_read_file(app, path, &len)) {
            strlcpy(text, "Can't open this file.", sizeof(text));
        } else if(kqr_has_ext(entry->name, ".qrcode") && !kqr_extract_message(app->file_buf)) {
            strlcpy(text, "No Message line in this file.", sizeof(text));
        } else {
            len = kqr_clean(app->file_buf);
            payload = app->file_buf;
        }
    }

    KqrCode code;
    memset(&code, 0, sizeof(code));
    bool has_code = false;
    if(payload) {
        if(len == 0) {
            strlcpy(text, "This file is empty.", sizeof(text));
        } else if(len > KQR_PAYLOAD_MAX || !kqr_encode(&code, (const uint8_t*)payload, len)) {
            snprintf(
                text,
                sizeof(text),
                "Too long for a QR code. %u bytes max.",
                (unsigned)KQR_PAYLOAD_MAX);
        } else {
            has_code = true;
            strlcpy(text, payload, sizeof(text));
        }
    }

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    strlcpy(app->title, title, sizeof(app->title));
    strlcpy(app->text, text, sizeof(app->text));
    app->has_code = has_code;
    if(has_code) app->code = code;
    app->screen = ScreenCard;
    furi_mutex_release(app->mutex);
}

static void kqr_set_bright(KqrApp* app, bool bright) {
    if(app->bright == bright) return;
    notification_message(
        app->notifications,
        bright ? &sequence_display_backlight_enforce_on :
                 &sequence_display_backlight_enforce_auto);
    app->bright = bright;
}

/* ---- main loop ---- */

/* Returns false when the app should exit. */
static bool kqr_handle_input(KqrApp* app, const InputEvent* event) {
    const bool press = event->type == InputTypeShort;
    const bool move = press || event->type == InputTypeRepeat;

    if(app->screen == ScreenMenu) {
        if(press && event->key == InputKeyBack) return false;
        if(move && (event->key == InputKeyUp || event->key == InputKeyDown)) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            if(event->key == InputKeyDown) {
                app->cursor = (uint8_t)((app->cursor + 1) % app->count);
            } else {
                app->cursor = (uint8_t)((app->cursor + app->count - 1) % app->count);
            }
            if(app->cursor < app->top) app->top = app->cursor;
            if(app->cursor >= app->top + ROWS_VISIBLE)
                app->top = (uint8_t)(app->cursor - ROWS_VISIBLE + 1);
            furi_mutex_release(app->mutex);
        } else if(press && event->key == InputKeyOk) {
            Entry entry = app->entries[app->cursor];
            kqr_open_entry(app, &entry);
        }
    } else {
        if(press && event->key == InputKeyBack) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            kqr_set_bright(app, false);
            app->screen = ScreenMenu;
            furi_mutex_release(app->mutex);
        } else if(press && event->key == InputKeyOk && app->has_code) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            kqr_set_bright(app, !app->bright);
            furi_mutex_release(app->mutex);
        }
    }
    return true;
}

int32_t kinetic_qr_app(void* p) {
    UNUSED(p);
    KqrApp* app = malloc(sizeof(KqrApp));
    memset(app, 0, sizeof(*app));

    app->queue = furi_message_queue_alloc(8, sizeof(InputEvent));
    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->storage = furi_record_open(RECORD_STORAGE);
    app->notifications = furi_record_open(RECORD_NOTIFICATION);

    /* Make the owner card folder visible on the SD card. */
    storage_simply_mkdir(app->storage, APP_DATA_PATH(""));
    kqr_scan_dir(app);

    app->view_port = view_port_alloc();
    view_port_set_orientation(app->view_port, ViewPortOrientationVertical);
    view_port_draw_callback_set(app->view_port, kqr_draw_callback, app);
    view_port_input_callback_set(app->view_port, kqr_input_callback, app);
    app->gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);

    InputEvent event;
    bool running = true;
    while(running) {
        if(furi_message_queue_get(app->queue, &event, FuriWaitForever) != FuriStatusOk) continue;
        running = kqr_handle_input(app, &event);
        view_port_update(app->view_port);
    }

    kqr_set_bright(app, false);

    view_port_enabled_set(app->view_port, false);
    gui_remove_view_port(app->gui, app->view_port);
    view_port_free(app->view_port);
    furi_record_close(RECORD_GUI);
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_STORAGE);
    furi_mutex_free(app->mutex);
    furi_message_queue_free(app->queue);
    free(app);
    return 0;
}
