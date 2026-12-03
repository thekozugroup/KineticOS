#include "gpio_usb_uart.h"
#include "../usb_uart_bridge.h"
#include <furi_hal.h>
#include <gui/elements.h>
#include <assets_icons.h>

struct GpioUsbUart {
    View* view;
    GpioUsbUartCallback callback;
    void* context;
};

typedef struct {
    uint32_t baudrate;
    uint32_t tx_cnt;
    uint32_t rx_cnt;
    uint8_t vcp_port;
    uint8_t tx_pin;
    uint8_t rx_pin;
    bool tx_active;
    bool rx_active;
} GpioUsbUartModel;

static void gpio_usb_uart_draw_count(Canvas* canvas, int32_t y, uint32_t count) {
    char temp_str[18];
    if(count < 100000000) {
        snprintf(temp_str, sizeof(temp_str), "%lu B", count);
    } else {
        snprintf(temp_str, sizeof(temp_str), "%lu KiB", count / 1024);
    }
    canvas_set_font(canvas, FontKeyboard);
    canvas_draw_str_aligned(canvas, 59, y, AlignRight, AlignTop, temp_str);
}

static void gpio_usb_uart_draw_channel(
    Canvas* canvas,
    int32_t y,
    const char* label,
    uint8_t pin,
    bool active,
    bool down) {
    char temp_str[18];
    canvas_draw_icon_ex(
        canvas,
        4,
        y,
        active ? &I_ArrowUpFilled_14x15 : &I_ArrowUpEmpty_14x15,
        down ? IconRotation180 : IconRotation0);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 22, y + 1, AlignLeft, AlignTop, label);
    canvas_set_font(canvas, FontSecondary);
    snprintf(temp_str, sizeof(temp_str), "Pin %u", pin);
    canvas_draw_str_aligned(canvas, 59, y + 2, AlignRight, AlignTop, temp_str);
}

static void gpio_usb_uart_draw_callback(Canvas* canvas, void* _model) {
    GpioUsbUartModel* model = _model;
    char temp_str[18];

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    // Heading: left-aligned title and rule
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 4, 12, AlignLeft, AlignBottom, "USB Serial");
    canvas_draw_line(canvas, 4, 15, 59, 15);

    canvas_set_font(canvas, FontSecondary);
    snprintf(temp_str, sizeof(temp_str), "COM port %u", model->vcp_port);
    canvas_draw_str_aligned(canvas, 4, 19, AlignLeft, AlignTop, temp_str);

    // Sent and received, each with its live activity arrow
    gpio_usb_uart_draw_channel(canvas, 31, "TX", model->tx_pin, model->tx_active, false);
    gpio_usb_uart_draw_count(canvas, 48, model->tx_cnt);
    canvas_draw_line(canvas, 4, 59, 59, 59);
    gpio_usb_uart_draw_channel(canvas, 63, "RX", model->rx_pin, model->rx_active, true);
    gpio_usb_uart_draw_count(canvas, 80, model->rx_cnt);
    canvas_draw_line(canvas, 4, 91, 59, 91);

    canvas_set_font(canvas, FontSecondary);
    if(model->baudrate == 0)
        snprintf(temp_str, sizeof(temp_str), "Baud: --");
    else
        snprintf(temp_str, sizeof(temp_str), "Baud: %lu", model->baudrate);
    canvas_draw_str_aligned(canvas, 4, 95, AlignLeft, AlignTop, temp_str);

    // Left key opens the config, as before
    canvas_draw_rbox(canvas, 2, 115, 60, 12, 4);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_icon(canvas, 6, 118, &I_ButtonLeft_4x7);
    canvas_draw_str_aligned(canvas, 14, 122, AlignLeft, AlignCenter, "Config");
    canvas_set_color(canvas, ColorBlack);
}

static bool gpio_usb_uart_input_callback(InputEvent* event, void* context) {
    furi_assert(context);
    GpioUsbUart* usb_uart = context;
    bool consumed = false;

    if(event->type == InputTypeShort) {
        if(event->key == InputKeyLeft) {
            consumed = true;
            furi_assert(usb_uart->callback);
            usb_uart->callback(GpioUsbUartEventConfig, usb_uart->context);
        }
    }

    return consumed;
}

GpioUsbUart* gpio_usb_uart_alloc(void) {
    GpioUsbUart* usb_uart = malloc(sizeof(GpioUsbUart));

    usb_uart->view = view_alloc();
    view_allocate_model(usb_uart->view, ViewModelTypeLocking, sizeof(GpioUsbUartModel));
    view_set_context(usb_uart->view, usb_uart);
    view_set_orientation(usb_uart->view, ViewOrientationVertical);
    view_set_draw_callback(usb_uart->view, gpio_usb_uart_draw_callback);
    view_set_input_callback(usb_uart->view, gpio_usb_uart_input_callback);

    return usb_uart;
}

void gpio_usb_uart_free(GpioUsbUart* usb_uart) {
    furi_assert(usb_uart);
    view_free(usb_uart->view);
    free(usb_uart);
}

View* gpio_usb_uart_get_view(GpioUsbUart* usb_uart) {
    furi_assert(usb_uart);
    return usb_uart->view;
}

void gpio_usb_uart_set_callback(GpioUsbUart* usb_uart, GpioUsbUartCallback callback, void* context) {
    furi_assert(usb_uart);
    furi_assert(callback);

    with_view_model(
        usb_uart->view,
        GpioUsbUartModel * model,
        {
            UNUSED(model);
            usb_uart->callback = callback;
            usb_uart->context = context;
        },
        false);
}

void gpio_usb_uart_update_state(GpioUsbUart* instance, UsbUartConfig* cfg, UsbUartState* st) {
    furi_assert(instance);
    furi_assert(cfg);
    furi_assert(st);

    with_view_model(
        instance->view,
        GpioUsbUartModel * model,
        {
            model->baudrate = st->baudrate_cur;
            model->vcp_port = cfg->vcp_ch;
            model->tx_pin = (cfg->uart_ch == 0) ? (13) : (15);
            model->rx_pin = (cfg->uart_ch == 0) ? (14) : (16);
            model->tx_active = (model->tx_cnt != st->tx_cnt);
            model->rx_active = (model->rx_cnt != st->rx_cnt);
            model->tx_cnt = st->tx_cnt;
            model->rx_cnt = st->rx_cnt;
        },
        true);
}
