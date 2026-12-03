#include "dict_attack.h"

#include <gui/elements.h>
#include <assets_icons.h>

#define NFC_CLASSIC_KEYS_PER_SECTOR 2

struct DictAttack {
    View* view;
    DictAttackCallback callback;
    void* context;
};

typedef struct {
    FuriString* header;
    bool card_detected;
    DictAttackType attack_type;

    // MIFARE Classic specific
    uint8_t sectors_total;
    uint8_t sectors_read;
    uint8_t current_sector;
    uint8_t keys_found;
    bool is_key_attack;
    uint8_t key_attack_current_sector;
    MfClassicNestedPhase nested_phase;
    MfClassicPrngType prng_type;
    MfClassicBackdoor backdoor;
    uint16_t nested_target_key;
    uint16_t msb_count;

    // Ultralight C specific
    uint8_t pages_total;
    uint8_t pages_read;
    bool key_found;

    // Common
    size_t dict_keys_total;
    size_t dict_keys_current;
} DictAttackViewModel;

// KineticOS portrait layout (64 x 128, Kinetic UI Kit): title + rule, phase
// line, progress pill, two stat blocks, Skip pill in the footer.
#define DICT_ATTACK_COLUMN (56)

static void dict_attack_draw_header(Canvas* canvas, const char* title) {
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 4, 12, AlignLeft, AlignBottom, title);
    canvas_draw_line(canvas, 4, 15, 59, 15);
}

static void dict_attack_draw_line(Canvas* canvas, int32_t y, Font font, const char* text) {
    FuriString* scratch = furi_string_alloc_set(text);
    canvas_set_font(canvas, font);
    elements_string_fit_width(canvas, scratch, DICT_ATTACK_COLUMN);
    canvas_draw_str_aligned(canvas, 4, y, AlignLeft, AlignTop, furi_string_get_cstr(scratch));
    furi_string_free(scratch);
}

static void dict_attack_draw_stat(Canvas* canvas, int32_t y, const char* label, const char* value) {
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 4, y, AlignLeft, AlignTop, label);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 59, y + 10, AlignRight, AlignTop, value);
}

static void dict_attack_draw_progress(Canvas* canvas, float progress, const char* text) {
    if(progress > 1.0f) progress = 1.0f;
    if(progress < 0.0f) progress = 0.0f;
    elements_progress_bar_with_text(canvas, 4, 42, DICT_ATTACK_COLUMN, progress, text);
}

static void dict_attack_draw_skip(Canvas* canvas) {
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_rbox(canvas, 2, 115, 60, 12, 4);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_icon(canvas, 20, 118, &I_ButtonCenter_7x7);
    canvas_draw_str_aligned(canvas, 30, 121, AlignLeft, AlignCenter, "Skip");
    canvas_set_color(canvas, ColorBlack);
}

static void dict_attack_draw_mf_classic(Canvas* canvas, DictAttackViewModel* m) {
    char draw_str[32] = {};

    switch(m->nested_phase) {
    case MfClassicNestedPhaseAnalyzePRNG:
        furi_string_set(m->header, "PRNG check");
        break;
    case MfClassicNestedPhaseDictAttack:
    case MfClassicNestedPhaseDictAttackVerify:
    case MfClassicNestedPhaseDictAttackResume:
        furi_string_set(m->header, "Nested dict");
        break;
    case MfClassicNestedPhaseCalibrate:
    case MfClassicNestedPhaseRecalibrate:
        furi_string_set(m->header, "Calibrating");
        break;
    case MfClassicNestedPhaseCollectNtEnc:
        furi_string_set(m->header, "Nonces");
        break;
    default:
        break;
    }

    if(m->prng_type == MfClassicPrngTypeHard) {
        furi_string_cat(m->header, " (Hard)");
    }

    if(m->backdoor != MfClassicBackdoorNone && m->backdoor != MfClassicBackdoorUnknown) {
        if(m->nested_phase != MfClassicNestedPhaseNone) {
            furi_string_cat(m->header, " (BD)");
        } else {
            furi_string_set(m->header, "Backdoor read");
        }
    }

    dict_attack_draw_header(canvas, "Keys");
    dict_attack_draw_line(canvas, 19, FontSecondary, furi_string_get_cstr(m->header));

    if(m->nested_phase == MfClassicNestedPhaseCollectNtEnc) {
        uint8_t nonce_sector =
            m->nested_target_key / (m->prng_type == MfClassicPrngTypeWeak ? 4 : 2);
        snprintf(draw_str, sizeof(draw_str), "Sector %d", nonce_sector);
    } else if(m->is_key_attack) {
        snprintf(draw_str, sizeof(draw_str), "Reuse key: %d", m->key_attack_current_sector);
    } else {
        snprintf(draw_str, sizeof(draw_str), "Sector %d", m->current_sector);
    }
    dict_attack_draw_line(canvas, 29, FontSecondary, draw_str);

    float dict_progress = 0;
    if(m->nested_phase == MfClassicNestedPhaseAnalyzePRNG ||
       m->nested_phase == MfClassicNestedPhaseDictAttack ||
       m->nested_phase == MfClassicNestedPhaseDictAttackVerify ||
       m->nested_phase == MfClassicNestedPhaseDictAttackResume) {
        // Phase: Nested dictionary attack
        uint8_t target_sector =
            m->nested_target_key / (m->prng_type == MfClassicPrngTypeWeak ? 2 : 16);
        dict_progress = m->sectors_total ? (float)(target_sector) / (float)(m->sectors_total) : 0;
        snprintf(draw_str, sizeof(draw_str), "%d/%d", target_sector, m->sectors_total);
    } else if(
        m->nested_phase == MfClassicNestedPhaseCalibrate ||
        m->nested_phase == MfClassicNestedPhaseRecalibrate ||
        m->nested_phase == MfClassicNestedPhaseCollectNtEnc) {
        // Phase: Nonce collection
        if(m->prng_type == MfClassicPrngTypeWeak) {
            uint8_t target_sector = m->nested_target_key / 4;
            dict_progress =
                m->sectors_total ? (float)(target_sector) / (float)(m->sectors_total) : 0;
            snprintf(draw_str, sizeof(draw_str), "%d/%d", target_sector, m->sectors_total);
        } else {
            uint16_t max_msb = UINT8_MAX + 1;
            dict_progress = (float)(m->msb_count) / (float)(max_msb);
            snprintf(draw_str, sizeof(draw_str), "%d/%d", m->msb_count, max_msb);
        }
    } else {
        dict_progress = m->dict_keys_total == 0 ?
                            0 :
                            (float)(m->dict_keys_current) / (float)(m->dict_keys_total);
        if(m->dict_keys_current == 0) {
            // Cause when people see 0 they think it's broken
            snprintf(draw_str, sizeof(draw_str), "%d/%zu", 1, m->dict_keys_total);
        } else {
            snprintf(
                draw_str, sizeof(draw_str), "%zu/%zu", m->dict_keys_current, m->dict_keys_total);
        }
    }
    dict_attack_draw_progress(canvas, dict_progress, draw_str);

    snprintf(
        draw_str,
        sizeof(draw_str),
        "%d/%d",
        m->keys_found,
        m->sectors_total * NFC_CLASSIC_KEYS_PER_SECTOR);
    dict_attack_draw_stat(canvas, 60, "Keys found", draw_str);
    snprintf(draw_str, sizeof(draw_str), "%d/%d", m->sectors_read, m->sectors_total);
    dict_attack_draw_stat(canvas, 86, "Sectors read", draw_str);
}

static void dict_attack_draw_mf_ultralight_c(Canvas* canvas, DictAttackViewModel* m) {
    char draw_str[32] = {};

    dict_attack_draw_header(canvas, "Unlock");
    dict_attack_draw_line(
        canvas,
        19,
        FontSecondary,
        furi_string_empty(m->header) ? "Ultralight C" : furi_string_get_cstr(m->header));
    dict_attack_draw_line(canvas, 29, FontSecondary, "Trying keys");

    float dict_progress =
        m->dict_keys_total == 0 ? 0 : (float)(m->dict_keys_current) / (float)(m->dict_keys_total);
    if(m->dict_keys_current == 0) {
        snprintf(draw_str, sizeof(draw_str), "%d/%zu", 1, m->dict_keys_total);
    } else {
        snprintf(draw_str, sizeof(draw_str), "%zu/%zu", m->dict_keys_current, m->dict_keys_total);
    }
    dict_attack_draw_progress(canvas, dict_progress, draw_str);

    dict_attack_draw_stat(canvas, 60, "Key found", m->key_found ? "Yes" : "No");
    snprintf(draw_str, sizeof(draw_str), "%d/%d", m->pages_read, m->pages_total);
    dict_attack_draw_stat(canvas, 86, "Pages read", draw_str);
}

static void dict_attack_draw_callback(Canvas* canvas, void* model) {
    DictAttackViewModel* m = model;
    canvas_clear(canvas);
    if(!m->card_detected) {
        dict_attack_draw_header(canvas, "Lost tag");
        canvas_set_font(canvas, FontSecondary);
        elements_multiline_text_aligned(
            canvas, 32, 48, AlignCenter, AlignTop, "Keep the tag\non the back\nof the device");
    } else {
        if(m->attack_type == DictAttackTypeMfClassic) {
            dict_attack_draw_mf_classic(canvas, m);
        } else if(m->attack_type == DictAttackTypeMfUltralightC) {
            dict_attack_draw_mf_ultralight_c(canvas, m);
        }
    }
    dict_attack_draw_skip(canvas);
}

static bool dict_attack_input_callback(InputEvent* event, void* context) {
    DictAttack* instance = context;
    bool consumed = false;

    if(event->type == InputTypeShort && event->key == InputKeyOk) {
        if(instance->callback) {
            instance->callback(DictAttackEventSkipPressed, instance->context);
        }
        consumed = true;
    }

    return consumed;
}

DictAttack* dict_attack_alloc(void) {
    DictAttack* instance = malloc(sizeof(DictAttack));
    instance->view = view_alloc();
    // KineticOS: portrait progress screen
    view_set_orientation(instance->view, ViewOrientationVertical);
    view_allocate_model(instance->view, ViewModelTypeLocking, sizeof(DictAttackViewModel));
    view_set_draw_callback(instance->view, dict_attack_draw_callback);
    view_set_input_callback(instance->view, dict_attack_input_callback);
    view_set_context(instance->view, instance);
    with_view_model(
        instance->view,
        DictAttackViewModel * model,
        { model->header = furi_string_alloc(); },
        false);

    return instance;
}

void dict_attack_free(DictAttack* instance) {
    furi_assert(instance);

    with_view_model(
        instance->view, DictAttackViewModel * model, { furi_string_free(model->header); }, false);

    view_free(instance->view);
    free(instance);
}

void dict_attack_reset(DictAttack* instance) {
    furi_assert(instance);

    with_view_model(
        instance->view,
        DictAttackViewModel * model,
        {
            model->attack_type = DictAttackTypeMfClassic;

            // MIFARE Classic fields
            model->sectors_total = 0;
            model->sectors_read = 0;
            model->current_sector = 0;
            model->keys_found = 0;
            model->is_key_attack = false;
            model->nested_phase = MfClassicNestedPhaseNone;
            model->prng_type = MfClassicPrngTypeUnknown;
            model->backdoor = MfClassicBackdoorUnknown;
            model->nested_target_key = 0;
            model->msb_count = 0;

            // Ultralight C fields
            model->pages_total = 0;
            model->pages_read = 0;
            model->key_found = false;

            // Common fields
            model->dict_keys_total = 0;
            model->dict_keys_current = 0;
            furi_string_reset(model->header);
        },
        false);
}

View* dict_attack_get_view(DictAttack* instance) {
    furi_assert(instance);

    return instance->view;
}

void dict_attack_set_callback(DictAttack* instance, DictAttackCallback callback, void* context) {
    furi_assert(instance);
    furi_assert(callback);

    instance->callback = callback;
    instance->context = context;
}

void dict_attack_set_header(DictAttack* instance, const char* header) {
    furi_assert(instance);
    furi_assert(header);

    with_view_model(
        instance->view,
        DictAttackViewModel * model,
        { furi_string_set(model->header, header); },
        true);
}

void dict_attack_set_card_state(DictAttack* instance, bool detected) {
    furi_assert(instance);

    with_view_model(
        instance->view, DictAttackViewModel * model, { model->card_detected = detected; }, true);
}

void dict_attack_set_sectors_total(DictAttack* instance, uint8_t sectors_total) {
    furi_assert(instance);

    with_view_model(
        instance->view,
        DictAttackViewModel * model,
        { model->sectors_total = sectors_total; },
        true);
}

void dict_attack_set_sectors_read(DictAttack* instance, uint8_t sectors_read) {
    furi_assert(instance);

    with_view_model(
        instance->view, DictAttackViewModel * model, { model->sectors_read = sectors_read; }, true);
}

void dict_attack_set_keys_found(DictAttack* instance, uint8_t keys_found) {
    furi_assert(instance);

    with_view_model(
        instance->view, DictAttackViewModel * model, { model->keys_found = keys_found; }, true);
}

void dict_attack_set_current_sector(DictAttack* instance, uint8_t current_sector) {
    furi_assert(instance);

    with_view_model(
        instance->view,
        DictAttackViewModel * model,
        { model->current_sector = current_sector; },
        true);
}

void dict_attack_set_total_dict_keys(DictAttack* instance, size_t dict_keys_total) {
    furi_assert(instance);

    with_view_model(
        instance->view,
        DictAttackViewModel * model,
        { model->dict_keys_total = dict_keys_total; },
        true);
}

void dict_attack_set_current_dict_key(DictAttack* instance, size_t cur_key_num) {
    furi_assert(instance);

    with_view_model(
        instance->view,
        DictAttackViewModel * model,
        { model->dict_keys_current = cur_key_num; },
        true);
}

void dict_attack_set_key_attack(DictAttack* instance, uint8_t sector) {
    furi_assert(instance);

    with_view_model(
        instance->view,
        DictAttackViewModel * model,
        {
            model->is_key_attack = true;
            model->key_attack_current_sector = sector;
        },
        true);
}

void dict_attack_reset_key_attack(DictAttack* instance) {
    furi_assert(instance);

    with_view_model(
        instance->view, DictAttackViewModel * model, { model->is_key_attack = false; }, true);
}

void dict_attack_set_nested_phase(DictAttack* instance, MfClassicNestedPhase nested_phase) {
    furi_assert(instance);

    with_view_model(
        instance->view, DictAttackViewModel * model, { model->nested_phase = nested_phase; }, true);
}

void dict_attack_set_prng_type(DictAttack* instance, MfClassicPrngType prng_type) {
    furi_assert(instance);

    with_view_model(
        instance->view, DictAttackViewModel * model, { model->prng_type = prng_type; }, true);
}

void dict_attack_set_backdoor(DictAttack* instance, MfClassicBackdoor backdoor) {
    furi_assert(instance);

    with_view_model(
        instance->view, DictAttackViewModel * model, { model->backdoor = backdoor; }, true);
}

void dict_attack_set_nested_target_key(DictAttack* instance, uint16_t nested_target_key) {
    furi_assert(instance);

    with_view_model(
        instance->view,
        DictAttackViewModel * model,
        { model->nested_target_key = nested_target_key; },
        true);
}

void dict_attack_set_msb_count(DictAttack* instance, uint16_t msb_count) {
    furi_assert(instance);

    with_view_model(
        instance->view, DictAttackViewModel * model, { model->msb_count = msb_count; }, true);
}

void dict_attack_set_type(DictAttack* instance, DictAttackType type) {
    furi_assert(instance);

    with_view_model(
        instance->view, DictAttackViewModel * model, { model->attack_type = type; }, true);
}

void dict_attack_set_pages_total(DictAttack* instance, uint8_t pages_total) {
    furi_assert(instance);

    with_view_model(
        instance->view, DictAttackViewModel * model, { model->pages_total = pages_total; }, true);
}

void dict_attack_set_pages_read(DictAttack* instance, uint8_t pages_read) {
    furi_assert(instance);

    with_view_model(
        instance->view, DictAttackViewModel * model, { model->pages_read = pages_read; }, true);
}

void dict_attack_set_key_found(DictAttack* instance, bool key_found) {
    furi_assert(instance);

    with_view_model(
        instance->view, DictAttackViewModel * model, { model->key_found = key_found; }, true);
}
