#include "battery_info.h"
#include <furi.h>
#include <gui/elements.h>
#include <assets_icons.h>
#include <locale/locale.h>

#define LOW_CHARGE_THRESHOLD         (10)
#define HIGH_DRAIN_CURRENT_THRESHOLD (-100)

struct BatteryInfo {
    View* view;
};

static void draw_stat(Canvas* canvas, int x, int y, const Icon* icon, char* val) {
    canvas_draw_frame(canvas, x - 7, y + 7, 30, 13);
    canvas_draw_icon(canvas, x, y, icon);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, x - 4, y + 16, 24, 6);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_str_aligned(canvas, x + 8, y + 22, AlignCenter, AlignBottom, val);
}

static void draw_battery(Canvas* canvas, BatteryInfoModel* data, int x, int y) {
    char header[20] = {};
    char value[20] = {};

    int32_t current = 1000.0f * data->gauge_current;

    // Battery outline with the charge level inside
    canvas_draw_icon(canvas, x, y, &I_BatteryBody_52x28);
    snprintf(value, sizeof(value), "%lu%%", (uint32_t)data->charge);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, x + 24, y + 14, AlignCenter, AlignCenter, value);
    value[0] = '\0';

    // Status text
    if(current > 0) {
        snprintf(header, sizeof(header), "%s", "Charging at");
        snprintf(
            value,
            sizeof(value),
            "%lu.%luV %lumA",
            (uint32_t)(data->vbus_voltage),
            (uint32_t)(data->vbus_voltage * 10) % 10,
            current);
    } else if(current < -5) {
        // 0-5ma deadband
        snprintf(
            header,
            sizeof(header),
            "%s",
            current < HIGH_DRAIN_CURRENT_THRESHOLD ? "High drain" : "Using");
        snprintf(value, sizeof(value), "%ld mA", ABS(current));
    } else if(data->vbus_voltage > 0) {
        if(data->charge_voltage_limit < 4.2f) {
            // Non-default battery charging limit, mention it
            snprintf(header, sizeof(header), "Limited to");
            snprintf(
                value,
                sizeof(value),
                "%lu.%luV",
                (uint32_t)(data->charge_voltage_limit),
                (uint32_t)(data->charge_voltage_limit * 10) % 10);
        } else {
            snprintf(header, sizeof(header), "Charged");
        }
    } else {
        snprintf(header, sizeof(header), "Idle");
    }

    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 32, y + 31, AlignCenter, AlignTop, header);
    canvas_draw_str_aligned(canvas, 32, y + 40, AlignCenter, AlignTop, value);
}

static void battery_info_draw_callback(Canvas* canvas, void* context) {
    furi_assert(context);
    BatteryInfoModel* model = context;

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 4, 12, AlignLeft, AlignBottom, "Battery");
    canvas_draw_line(canvas, 4, 15, 59, 15);

    draw_battery(canvas, model, 6, 19);

    char batt_level[10];
    char temperature[10];
    char voltage[10];
    char health[10];

    snprintf(batt_level, sizeof(batt_level), "%lu%%", (uint32_t)model->charge);
    if(locale_get_measurement_unit() == LocaleMeasurementUnitsMetric) {
        snprintf(temperature, sizeof(temperature), "%lu C", (uint32_t)model->gauge_temperature);
    } else {
        snprintf(
            temperature,
            sizeof(temperature),
            "%lu F",
            (uint32_t)locale_celsius_to_fahrenheit(model->gauge_temperature));
    }
    snprintf(
        voltage,
        sizeof(voltage),
        "%lu.%01lu V",
        (uint32_t)model->gauge_voltage,
        (uint32_t)(model->gauge_voltage * 10) % 10UL);
    snprintf(health, sizeof(health), "%d%%", model->health);

    // 2 x 2 stat tiles
    canvas_set_font(canvas, FontSecondary);
    draw_stat(canvas, 9, 68, &I_Battery_16x16, batt_level);
    draw_stat(canvas, 40, 68, &I_Temperature_16x16, temperature);
    draw_stat(canvas, 9, 93, &I_Voltage_16x16, voltage);
    draw_stat(canvas, 40, 93, &I_Health_16x16, health);

    canvas_draw_icon(canvas, 49, 116, &I_KineticActionBack_12x12);
}

BatteryInfo* battery_info_alloc(void) {
    BatteryInfo* battery_info = malloc(sizeof(BatteryInfo));
    battery_info->view = view_alloc();
    view_set_context(battery_info->view, battery_info);
    view_set_orientation(battery_info->view, ViewOrientationVertical);
    view_allocate_model(battery_info->view, ViewModelTypeLocking, sizeof(BatteryInfoModel));
    view_set_draw_callback(battery_info->view, battery_info_draw_callback);

    return battery_info;
}

void battery_info_free(BatteryInfo* battery_info) {
    furi_assert(battery_info);
    view_free(battery_info->view);
    free(battery_info);
}

View* battery_info_get_view(BatteryInfo* battery_info) {
    furi_assert(battery_info);
    return battery_info->view;
}

void battery_info_set_data(BatteryInfo* battery_info, BatteryInfoModel* data) {
    furi_assert(battery_info);
    furi_assert(data);
    with_view_model(
        battery_info->view,
        BatteryInfoModel * model,
        { memcpy(model, data, sizeof(BatteryInfoModel)); },
        true);
}
