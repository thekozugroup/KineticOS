#include "nfc_kinetic_icons.h"

#include <furi.h>
#include <toolbox/stream/file_stream.h>

// Splits "Name=3" into name and icon. Returns false for malformed lines.
static bool
    nfc_kinetic_icon_parse_line(FuriString* line, FuriString* name, KineticCardIcon* icon) {
    furi_string_trim(line);
    const size_t sep = furi_string_search_rchar(line, '=');
    if(sep == FURI_STRING_FAILURE || sep == 0) return false;

    const char* value = furi_string_get_cstr(line) + sep + 1;
    if(*value < '0' || *value > '9') return false;
    const int id = atoi(value);
    if(id < 0 || id >= KineticCardIconCount) return false;

    furi_string_set_n(name, line, 0, sep);
    *icon = (KineticCardIcon)id;
    return true;
}

KineticCardIcon nfc_kinetic_icon_load(Storage* storage, const char* card_name) {
    furi_check(storage);
    KineticCardIcon result = KineticCardIconCard;
    if(!card_name || !card_name[0]) return result;

    Stream* stream = file_stream_alloc(storage);
    FuriString* line = furi_string_alloc();
    FuriString* name = furi_string_alloc();

    if(file_stream_open(stream, NFC_KINETIC_ICONS_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        while(stream_read_line(stream, line)) {
            KineticCardIcon icon;
            if(nfc_kinetic_icon_parse_line(line, name, &icon) &&
               furi_string_cmp_str(name, card_name) == 0) {
                result = icon;
            }
        }
    }
    file_stream_close(stream);
    stream_free(stream);

    furi_string_free(name);
    furi_string_free(line);
    return result;
}

// Rewrites the file without remove_name, then appends add_name=icon when add_name is set.
static bool nfc_kinetic_icon_update(
    Storage* storage,
    const char* remove_name,
    const char* add_name,
    KineticCardIcon icon) {
    FuriString* content = furi_string_alloc();
    FuriString* line = furi_string_alloc();
    FuriString* name = furi_string_alloc();

    Stream* stream = file_stream_alloc(storage);
    if(file_stream_open(stream, NFC_KINETIC_ICONS_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        while(stream_read_line(stream, line)) {
            KineticCardIcon line_icon;
            if(!nfc_kinetic_icon_parse_line(line, name, &line_icon)) continue;
            if(remove_name && furi_string_cmp_str(name, remove_name) == 0) continue;
            if(add_name && furi_string_cmp_str(name, add_name) == 0) continue;
            furi_string_cat_printf(content, "%s=%d\n", furi_string_get_cstr(name), (int)line_icon);
        }
    }
    file_stream_close(stream);

    if(add_name && add_name[0] && icon != KineticCardIconCard) {
        furi_string_cat_printf(content, "%s=%d\n", add_name, (int)icon);
    }

    bool success = false;
    if(furi_string_empty(content)) {
        // Nothing left to remember: drop the file.
        const FS_Error error = storage_common_remove(storage, NFC_KINETIC_ICONS_PATH);
        success = (error == FSE_OK || error == FSE_NOT_EXIST);
    } else if(file_stream_open(stream, NFC_KINETIC_ICONS_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        success = stream_write_string(stream, content) == furi_string_size(content);
    }
    file_stream_close(stream);
    stream_free(stream);

    furi_string_free(name);
    furi_string_free(line);
    furi_string_free(content);
    return success;
}

bool nfc_kinetic_icon_save(Storage* storage, const char* card_name, KineticCardIcon icon) {
    furi_check(storage);
    if(!card_name || !card_name[0]) return false;
    if(icon >= KineticCardIconCount) icon = KineticCardIconCard;
    return nfc_kinetic_icon_update(storage, card_name, card_name, icon);
}

void nfc_kinetic_icon_rename(Storage* storage, const char* old_name, const char* new_name) {
    furi_check(storage);
    if(!old_name || !old_name[0]) return;
    const KineticCardIcon icon = nfc_kinetic_icon_load(storage, old_name);
    if(icon == KineticCardIconCard) return;
    nfc_kinetic_icon_update(storage, old_name, new_name, icon);
}
