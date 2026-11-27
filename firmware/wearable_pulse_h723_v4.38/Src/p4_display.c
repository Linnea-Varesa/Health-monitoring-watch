#include "p4_display.h"
#include "p4_config.h"
#include "p4_peripherals.h"
#include "p4_sensor.h"
#include "stm32h7xx_hal.h"
#include <string.h>
#include <stdio.h>

/*
 * Exact SPI2 mapping from watch_down_cpt.ioc (CubeMX reference):
 * PD3 = SPI2_SCK, PC1 = SPI2_MOSI, PB12 = CS, PD8 = DC, PD12 = RST,
 * PD13 = backlight.  It remains independent from the ADS8685 SPI1 bus.
 */
#define LCD_CS_PORT             GPIOB
#define LCD_CS_PIN              GPIO_PIN_12
#define LCD_SCK_PORT            GPIOD
#define LCD_SCK_PIN             GPIO_PIN_3
#define LCD_MOSI_PORT           GPIOC
#define LCD_MOSI_PIN            GPIO_PIN_1
#define LCD_RST_PORT            GPIOD
#define LCD_RST_PIN             GPIO_PIN_12
#define LCD_DC_PORT             GPIOD
#define LCD_DC_PIN              GPIO_PIN_8
#define LCD_BL_PORT             GPIOD
#define LCD_BL_PIN              GPIO_PIN_13

#define LCD_WIDTH               240U
#define LCD_HEIGHT              280U
#define LCD_Y_OFFSET            20U

#define RGB565_BLACK            0x0000U
#define RGB565_WHITE            0xFFFFU
#define RGB565_NAVY             0x000FU
#define RGB565_BLUE             0x001FU
#define RGB565_CYAN             0x07FFU
#define RGB565_GREEN            0x07E0U
#define RGB565_YELLOW           0xFFE0U
#define RGB565_ORANGE           0xFD20U
#define RGB565_RED              0xF800U
#define RGB565_DARK_GREY        0x4208U

static uint8_t g_line[LCD_WIDTH * 2U];
static uint8_t g_ready = 0U;
static uint32_t g_last_update_ms = 0U;
static uint32_t g_last_touch_ms = 0U;
static uint16_t g_last_bpm = 0xFFFFU;
static uint8_t g_last_bpm_valid = 0xFFU;
static uint8_t g_last_running = 0xFFU;
typedef enum
{
    P4_PAGE_MONITOR = 0,
    P4_PAGE_CONTROL,
    P4_PAGE_ALIGN
} P4_DisplayPage;
static P4_DisplayPage g_page = P4_PAGE_MONITOR;
static P4_DisplayAction g_pending_action = P4_DISPLAY_ACTION_NONE;
#if P4_LCD_POWER_PROBE_ENABLE
static uint8_t g_power_probe_step = 0U;
static uint32_t g_power_probe_last_ms = 0U;
#endif
#if P4_LCD_BACKLIGHT_PROBE_ENABLE
static uint8_t g_backlight_probe_high = 1U;
static uint32_t g_backlight_probe_last_ms = 0U;
#endif

static void lcd_write(const uint8_t *data, uint16_t length)
{
    if ((data == NULL) || (length == 0U)) return;
    (void)HAL_SPI_Transmit(&hspi2, (uint8_t *)data, length, 100U);
}

#if P4_LCD_BACKLIGHT_PROBE_ENABLE
static void lcd_backlight_probe_task(void)
{
    uint32_t now = HAL_GetTick();

    if ((uint32_t)(now - g_backlight_probe_last_ms) < 3000U) return;
    g_backlight_probe_last_ms = now;
    g_backlight_probe_high ^= 1U;
    HAL_GPIO_WritePin(LCD_BL_PORT, LCD_BL_PIN,
                      (g_backlight_probe_high != 0U) ? GPIO_PIN_SET : GPIO_PIN_RESET);
}
#endif

static void lcd_select(void)
{
    HAL_GPIO_WritePin(LCD_CS_PORT, LCD_CS_PIN, GPIO_PIN_RESET);
}

static void lcd_unselect(void)
{
    HAL_GPIO_WritePin(LCD_CS_PORT, LCD_CS_PIN, GPIO_PIN_SET);
}

static void lcd_command(uint8_t command)
{
    HAL_GPIO_WritePin(LCD_DC_PORT, LCD_DC_PIN, GPIO_PIN_RESET);
    lcd_select();
    lcd_write(&command, 1U);
    lcd_unselect();
}

static void lcd_data(const uint8_t *data, uint16_t length)
{
    if ((data == NULL) || (length == 0U)) return;
    HAL_GPIO_WritePin(LCD_DC_PORT, LCD_DC_PIN, GPIO_PIN_SET);
    lcd_select();
    lcd_write(data, length);
    lcd_unselect();
}

static void lcd_command_data(uint8_t command, const uint8_t *data, uint16_t length)
{
    lcd_command(command);
    lcd_data(data, length);
}

static void lcd_set_window(uint16_t x, uint16_t y, uint16_t width, uint16_t height)
{
    uint8_t address[4];
    uint16_t x_end = (uint16_t)(x + width - 1U);
    uint16_t y_end = (uint16_t)(y + height - 1U + LCD_Y_OFFSET);
    y = (uint16_t)(y + LCD_Y_OFFSET);

    address[0] = (uint8_t)(x >> 8);
    address[1] = (uint8_t)x;
    address[2] = (uint8_t)(x_end >> 8);
    address[3] = (uint8_t)x_end;
    lcd_command_data(0x2AU, address, sizeof(address));

    address[0] = (uint8_t)(y >> 8);
    address[1] = (uint8_t)y;
    address[2] = (uint8_t)(y_end >> 8);
    address[3] = (uint8_t)y_end;
    lcd_command_data(0x2BU, address, sizeof(address));
    lcd_command(0x2CU);
}

static void lcd_fill_rect(uint16_t x, uint16_t y, uint16_t width, uint16_t height,
                          uint16_t color)
{
    uint16_t row;
    uint16_t i;

    if ((width == 0U) || (height == 0U) || (x >= LCD_WIDTH) || (y >= LCD_HEIGHT)) return;
    if ((uint32_t)x + width > LCD_WIDTH) width = (uint16_t)(LCD_WIDTH - x);
    if ((uint32_t)y + height > LCD_HEIGHT) height = (uint16_t)(LCD_HEIGHT - y);

    for (i = 0U; i < width; ++i)
    {
        g_line[i * 2U] = (uint8_t)(color >> 8);
        g_line[i * 2U + 1U] = (uint8_t)color;
    }

    lcd_set_window(x, y, width, height);
    HAL_GPIO_WritePin(LCD_DC_PORT, LCD_DC_PIN, GPIO_PIN_SET);
    lcd_select();
    for (row = 0U; row < height; ++row)
    {
        lcd_write(g_line, (uint16_t)(width * 2U));
    }
    lcd_unselect();
}

#if P4_LCD_POWER_PROBE_ENABLE
/*
 * The first two entries are deliberately LOW, then the next two HIGH:
 *
 *   state 0 = LCD_EN low,  LCD_BL low  -> red
 *   state 1 = LCD_EN low,  LCD_BL high -> green
 *   state 2 = LCD_EN high, LCD_BL low  -> blue
 *   state 3 = LCD_EN high, LCD_BL high -> white
 *
 * The observed colour identifies the power-control polarity without driving
 * any additional, unknown pins on this undocumented H723 board.
 */
static void lcd_set_power_probe_state(uint8_t state)
{
    GPIO_PinState en = ((state & 0x02U) != 0U) ? GPIO_PIN_SET : GPIO_PIN_RESET;
    GPIO_PinState bl = ((state & 0x01U) != 0U) ? GPIO_PIN_SET : GPIO_PIN_RESET;

    HAL_GPIO_WritePin(LCD_EN_PORT, LCD_EN_PIN, en);
    HAL_GPIO_WritePin(LCD_BL_PORT, LCD_BL_PIN, bl);
}

static void lcd_draw_power_probe_screen(uint8_t state)
{
    static const uint16_t probe_colours[4] = {
        RGB565_RED, RGB565_GREEN, RGB565_BLUE, RGB565_WHITE
    };
    static const uint8_t pixel_format = 0x55U;

    /* Re-wake the controller in case LCD_EN removed its supply. */
    HAL_Delay(50U);
    lcd_command(0x01U);
    HAL_Delay(10U);
    lcd_command(0x11U);
    HAL_Delay(120U);
    lcd_command_data(0x3AU, &pixel_format, 1U);
    lcd_command(0x29U);
    HAL_Delay(20U);
    lcd_fill_rect(0U, 0U, LCD_WIDTH, LCD_HEIGHT, probe_colours[state & 0x03U]);
}

static void lcd_power_probe_task(void)
{
    uint32_t now = HAL_GetTick();

    if ((uint32_t)(now - g_power_probe_last_ms) < 4000U) return;
    g_power_probe_last_ms = now;
    g_power_probe_step = (uint8_t)((g_power_probe_step + 1U) & 0x03U);
    lcd_set_power_probe_state(g_power_probe_step);
    lcd_draw_power_probe_screen(g_power_probe_step);
}
#endif

static void glyph_columns(char ch, uint8_t columns[5])
{
    static const uint8_t digits[10][5] = {
        {0x3EU, 0x51U, 0x49U, 0x45U, 0x3EU}, {0x00U, 0x42U, 0x7FU, 0x40U, 0x00U},
        {0x42U, 0x61U, 0x51U, 0x49U, 0x46U}, {0x21U, 0x41U, 0x45U, 0x4BU, 0x31U},
        {0x18U, 0x14U, 0x12U, 0x7FU, 0x10U}, {0x27U, 0x45U, 0x45U, 0x45U, 0x39U},
        {0x3CU, 0x4AU, 0x49U, 0x49U, 0x30U}, {0x01U, 0x71U, 0x09U, 0x05U, 0x03U},
        {0x36U, 0x49U, 0x49U, 0x49U, 0x36U}, {0x06U, 0x49U, 0x49U, 0x29U, 0x1EU}
    };
    uint8_t i;

    memset(columns, 0, 5U);
    if ((ch >= '0') && (ch <= '9'))
    {
        memcpy(columns, digits[(uint8_t)(ch - '0')], 5U);
        return;
    }

    switch (ch)
    {
        case 'A': { const uint8_t t[5] = {0x7EU,0x11U,0x11U,0x11U,0x7EU}; memcpy(columns,t,5U); } break;
        case 'B': { const uint8_t t[5] = {0x7FU,0x49U,0x49U,0x49U,0x36U}; memcpy(columns,t,5U); } break;
        case 'C': { const uint8_t t[5] = {0x3EU,0x41U,0x41U,0x41U,0x22U}; memcpy(columns,t,5U); } break;
        case 'D': { const uint8_t t[5] = {0x7FU,0x41U,0x41U,0x22U,0x1CU}; memcpy(columns,t,5U); } break;
        case 'E': { const uint8_t t[5] = {0x7FU,0x49U,0x49U,0x49U,0x41U}; memcpy(columns,t,5U); } break;
        case 'F': { const uint8_t t[5] = {0x7FU,0x09U,0x09U,0x09U,0x01U}; memcpy(columns,t,5U); } break;
        case 'H': { const uint8_t t[5] = {0x7FU,0x08U,0x08U,0x08U,0x7FU}; memcpy(columns,t,5U); } break;
        case 'G': { const uint8_t t[5] = {0x3EU,0x41U,0x49U,0x49U,0x7AU}; memcpy(columns,t,5U); } break;
        case 'I': { const uint8_t t[5] = {0x00U,0x41U,0x7FU,0x41U,0x00U}; memcpy(columns,t,5U); } break;
        case 'L': { const uint8_t t[5] = {0x7FU,0x40U,0x40U,0x40U,0x40U}; memcpy(columns,t,5U); } break;
        case 'M': { const uint8_t t[5] = {0x7FU,0x02U,0x0CU,0x02U,0x7FU}; memcpy(columns,t,5U); } break;
        case 'N': { const uint8_t t[5] = {0x7FU,0x02U,0x0CU,0x10U,0x7FU}; memcpy(columns,t,5U); } break;
        case 'O': { const uint8_t t[5] = {0x3EU,0x41U,0x41U,0x41U,0x3EU}; memcpy(columns,t,5U); } break;
        case 'P': { const uint8_t t[5] = {0x7FU,0x09U,0x09U,0x09U,0x06U}; memcpy(columns,t,5U); } break;
        case 'R': { const uint8_t t[5] = {0x7FU,0x09U,0x19U,0x29U,0x46U}; memcpy(columns,t,5U); } break;
        case 'Q': { const uint8_t t[5] = {0x3EU,0x41U,0x51U,0x21U,0x5EU}; memcpy(columns,t,5U); } break;
        case 'S': { const uint8_t t[5] = {0x46U,0x49U,0x49U,0x49U,0x31U}; memcpy(columns,t,5U); } break;
        case 'T': { const uint8_t t[5] = {0x01U,0x01U,0x7FU,0x01U,0x01U}; memcpy(columns,t,5U); } break;
        case 'U': { const uint8_t t[5] = {0x3FU,0x40U,0x40U,0x40U,0x3FU}; memcpy(columns,t,5U); } break;
        case 'V': { const uint8_t t[5] = {0x1FU,0x20U,0x40U,0x20U,0x1FU}; memcpy(columns,t,5U); } break;
        case 'W': { const uint8_t t[5] = {0x7FU,0x20U,0x18U,0x20U,0x7FU}; memcpy(columns,t,5U); } break;
        case 'Y': { const uint8_t t[5] = {0x07U,0x08U,0x70U,0x08U,0x07U}; memcpy(columns,t,5U); } break;
        case 'Z': { const uint8_t t[5] = {0x61U,0x51U,0x49U,0x45U,0x43U}; memcpy(columns,t,5U); } break;
        case '+': { const uint8_t t[5] = {0x08U,0x08U,0x3EU,0x08U,0x08U}; memcpy(columns,t,5U); } break;
        case '-': { const uint8_t t[5] = {0x08U,0x08U,0x08U,0x08U,0x08U}; memcpy(columns,t,5U); } break;
        case ' ': break;
        default:
            for (i = 0U; i < 5U; ++i) columns[i] = 0x49U;
            break;
    }
}

static void lcd_draw_text(uint16_t x, uint16_t y, const char *text, uint8_t scale,
                          uint16_t foreground, uint16_t background)
{
    uint8_t columns[5];
    uint8_t col;
    uint8_t row;

    if ((text == NULL) || (scale == 0U)) return;
    while ((*text != '\0') && (x < LCD_WIDTH))
    {
        glyph_columns(*text, columns);
        for (col = 0U; col < 5U; ++col)
        {
            for (row = 0U; row < 7U; ++row)
            {
                uint16_t color = ((columns[col] & (1U << row)) != 0U) ? foreground : background;
                lcd_fill_rect((uint16_t)(x + col * scale), (uint16_t)(y + row * scale),
                              scale, scale, color);
            }
        }
        x = (uint16_t)(x + 6U * scale);
        text++;
    }
}

static uint8_t digit_segments(uint8_t digit)
{
    static const uint8_t map[10] = {
        0x3FU, 0x06U, 0x5BU, 0x4FU, 0x66U,
        0x6DU, 0x7DU, 0x07U, 0x7FU, 0x6FU
    };
    return (digit < 10U) ? map[digit] : 0U;
}

static void lcd_draw_large_digit(uint16_t x, uint16_t y, uint8_t digit,
                                 uint16_t foreground, uint16_t background)
{
    uint8_t segments = digit_segments(digit);
    const uint16_t w = 48U;
    const uint16_t h = 74U;
    const uint16_t t = 6U;

    lcd_fill_rect(x, y, w, h, background);
    if ((segments & 0x01U) != 0U) lcd_fill_rect((uint16_t)(x + t), y, (uint16_t)(w - 2U * t), t, foreground);
    if ((segments & 0x02U) != 0U) lcd_fill_rect((uint16_t)(x + w - t), (uint16_t)(y + t), t, (uint16_t)(h / 2U - t), foreground);
    if ((segments & 0x04U) != 0U) lcd_fill_rect((uint16_t)(x + w - t), (uint16_t)(y + h / 2U), t, (uint16_t)(h / 2U - t), foreground);
    if ((segments & 0x08U) != 0U) lcd_fill_rect((uint16_t)(x + t), (uint16_t)(y + h - t), (uint16_t)(w - 2U * t), t, foreground);
    if ((segments & 0x10U) != 0U) lcd_fill_rect(x, (uint16_t)(y + h / 2U), t, (uint16_t)(h / 2U - t), foreground);
    if ((segments & 0x20U) != 0U) lcd_fill_rect(x, (uint16_t)(y + t), t, (uint16_t)(h / 2U - t), foreground);
    if ((segments & 0x40U) != 0U) lcd_fill_rect((uint16_t)(x + t), (uint16_t)(y + h / 2U - t / 2U), (uint16_t)(w - 2U * t), t, foreground);
}

static void lcd_draw_bpm(uint16_t bpm, uint8_t valid)
{
    uint16_t color = valid ? RGB565_CYAN : RGB565_DARK_GREY;

    /* Clear the entire digit/WAI T area first, so a new number never leaves
     * fragments of the previous WAIT text between the large digits. */
    lcd_fill_rect(36U, 73U, 168U, 78U, RGB565_BLACK);
    if (!valid || (bpm > 999U))
    {
        lcd_draw_text(74U, 102U, "WAIT", 4U, RGB565_ORANGE, RGB565_BLACK);
        return;
    }

    lcd_draw_large_digit(36U, 73U, (uint8_t)(bpm / 100U), color, RGB565_BLACK);
    lcd_draw_large_digit(96U, 73U, (uint8_t)((bpm / 10U) % 10U), color, RGB565_BLACK);
    lcd_draw_large_digit(156U, 73U, (uint8_t)(bpm % 10U), color, RGB565_BLACK);
}

static void lcd_draw_meter(uint16_t y, uint8_t value, uint16_t color)
{
    /* Leave a clear label column at the left; do not overwrite Q/P. */
    uint16_t filled = (uint16_t)((uint32_t)value * 170U / 100U);
    lcd_fill_rect(48U, y, 170U, 10U, RGB565_DARK_GREY);
    if (filled > 0U) lcd_fill_rect(48U, y, filled, 10U, color);
}

static void lcd_draw_wear_status(uint8_t state, uint8_t outlier)
{
    const char *label = "OPEN";
    uint16_t color = RGB565_RED;
    uint16_t x = 96U;

    (void)outlier;
    if (state == P4_WEAR_STABLE)
    {
        label = "READY";
        color = RGB565_GREEN;
        x = 90U;
    }
    else if (state == P4_WEAR_CALIBRATING)
    {
        label = "CAL";
        color = RGB565_BLUE;
        x = 102U;
    }
    else if (state == P4_WEAR_NEEDS_ZERO)
    {
        label = "ZERO";
        color = RGB565_ORANGE;
        x = 96U;
    }
    lcd_fill_rect(0U, 264U, LCD_WIDTH, 16U, RGB565_BLACK);
    lcd_draw_text(x, 266U, label, 2U, color, RGB565_BLACK);
}

static void lcd_draw_live_values(const P4_DisplayData *data)
{
    char value[9];
    uint8_t pressure = data->percent_valid ? data->pressure_percent : 0U;

    /* D is the filtered, zero-relative sensor signal in ADC carrier counts. */
    lcd_fill_rect(42U, 190U, 188U, 24U, RGB565_BLACK);
    (void)snprintf(value, sizeof(value), "%+d", (int)data->filtered_delta);
    lcd_draw_text(42U, 194U, value, 3U, RGB565_CYAN, RGB565_BLACK);

    lcd_draw_meter(220U, data->quality, RGB565_CYAN);
    lcd_fill_rect(190U, 216U, 42U, 18U, RGB565_BLACK);
    (void)snprintf(value, sizeof(value), "%u", data->quality);
    lcd_draw_text(190U, 218U, value, 2U, RGB565_WHITE, RGB565_BLACK);

    lcd_draw_meter(244U, pressure, RGB565_GREEN);
    lcd_fill_rect(190U, 240U, 42U, 18U, RGB565_BLACK);
    if (data->percent_valid)
    {
        (void)snprintf(value, sizeof(value), "%u", pressure);
        lcd_draw_text(190U, 242U, value, 2U, RGB565_WHITE, RGB565_BLACK);
    }
    else
    {
        lcd_draw_text(190U, 242U, "--", 2U, RGB565_DARK_GREY, RGB565_BLACK);
    }
}

static void lcd_draw_run_icon(uint8_t running)
{
    uint16_t color = (running != 0U) ? RGB565_GREEN : RGB565_DARK_GREY;
    lcd_fill_rect(10U, 10U, 28U, 18U, color);
    lcd_fill_rect(14U, 14U, 20U, 10U, RGB565_BLACK);
}

static void lcd_draw_button(uint16_t x, uint16_t y, uint16_t width,
                            uint16_t height, const char *label, uint16_t color)
{
    uint16_t label_width = (uint16_t)(strlen(label) * 18U);
    uint16_t label_x = (label_width < width) ?
                       (uint16_t)(x + (width - label_width) / 2U) : x;

    lcd_fill_rect(x, y, width, height, color);
    lcd_fill_rect((uint16_t)(x + 2U), (uint16_t)(y + 2U),
                  (uint16_t)(width - 4U), (uint16_t)(height - 4U), RGB565_BLACK);
    lcd_draw_text(label_x, (uint16_t)(y + (height - 21U) / 2U), label, 3U,
                  RGB565_WHITE, RGB565_BLACK);
}

static void lcd_draw_control_frame(void)
{
    lcd_fill_rect(0U, 0U, LCD_WIDTH, LCD_HEIGHT, RGB565_BLACK);
    lcd_fill_rect(0U, 0U, LCD_WIDTH, 38U, RGB565_NAVY);
    lcd_draw_text(91U, 9U, "CTL", 3U, RGB565_WHITE, RGB565_NAVY);
    lcd_draw_button(8U, 48U, 108U, 48U, "TEST", RGB565_CYAN);
    lcd_draw_button(124U, 48U, 108U, 48U, "ZERO", RGB565_GREEN);
    lcd_draw_button(8U, 112U, 108U, 48U, "FULL", RGB565_ORANGE);
    lcd_draw_button(124U, 112U, 108U, 48U, "CLEAR", RGB565_RED);
    lcd_draw_button(8U, 176U, 108U, 48U, "ALIGN", RGB565_BLUE);
    lcd_draw_button(124U, 176U, 108U, 48U, "HOME", RGB565_DARK_GREY);
    lcd_draw_text(32U, 246U, "TAP BUTTON", 2U, RGB565_WHITE, RGB565_BLACK);
}

static void lcd_draw_monitor_frame(void)
{
    lcd_fill_rect(0U, 0U, LCD_WIDTH, LCD_HEIGHT, RGB565_BLACK);
    lcd_fill_rect(0U, 0U, LCD_WIDTH, 38U, RGB565_NAVY);
    lcd_draw_run_icon(0U);
    lcd_draw_text(50U, 9U, "PULSE", 4U, RGB565_WHITE, RGB565_NAVY);
    lcd_draw_text(184U, 10U, "CTL", 2U, RGB565_WHITE, RGB565_NAVY);
    lcd_draw_text(95U, 165U, "BPM", 3U, RGB565_WHITE, RGB565_BLACK);
    /* D = zero-relative signal; Q = pulse quality; P = calibrated pressure. */
    lcd_draw_text(14U, 194U, "D", 2U, RGB565_WHITE, RGB565_BLACK);
    lcd_draw_text(20U, 218U, "Q", 2U, RGB565_WHITE, RGB565_BLACK);
    lcd_draw_text(20U, 242U, "P", 2U, RGB565_WHITE, RGB565_BLACK);
    lcd_draw_bpm(0U, 0U);
}

static void lcd_draw_alignment_page(uint16_t touch_x, uint16_t touch_y)
{
    uint16_t i;

    lcd_fill_rect(0U, 0U, LCD_WIDTH, LCD_HEIGHT, RGB565_BLACK);
    lcd_fill_rect(0U, 0U, LCD_WIDTH, 38U, RGB565_NAVY);
    lcd_draw_text(75U, 9U, "ALIGN", 3U, RGB565_WHITE, RGB565_NAVY);

    /* Outer safe-area frame. Its center is exactly x=120, y=140. */
    /* Symmetric around the physical display center: x=120, y=140. */
    lcd_fill_rect(8U, 40U, 224U, 2U, RGB565_WHITE);
    lcd_fill_rect(8U, 238U, 224U, 2U, RGB565_WHITE);
    lcd_fill_rect(8U, 40U, 2U, 200U, RGB565_WHITE);
    lcd_fill_rect(230U, 40U, 2U, 200U, RGB565_WHITE);

    for (i = 42U; i < 238U; i = (uint16_t)(i + 10U))
    {
        uint16_t tick = ((i == 140U) || ((i % 20U) == 0U)) ? 8U : 4U;
        lcd_fill_rect((uint16_t)(120U - tick / 2U), i, tick, 1U, RGB565_DARK_GREY);
    }
    for (i = 10U; i < 230U; i = (uint16_t)(i + 10U))
    {
        uint16_t tick = ((i == 120U) || ((i % 20U) == 0U)) ? 8U : 4U;
        lcd_fill_rect(i, (uint16_t)(140U - tick / 2U), 1U, tick, RGB565_DARK_GREY);
    }
    for (i = 44U; i < 238U; i = (uint16_t)(i + 8U))
    {
        lcd_fill_rect(119U, i, 2U, 4U, RGB565_CYAN);
    }
    for (i = 12U; i < 230U; i = (uint16_t)(i + 8U))
    {
        lcd_fill_rect(i, 139U, 4U, 2U, RGB565_CYAN);
    }
    lcd_fill_rect(108U, 139U, 24U, 2U, RGB565_RED);
    lcd_fill_rect(119U, 128U, 2U, 24U, RGB565_RED);
    lcd_draw_text(102U, 242U, "TAP", 2U, RGB565_WHITE, RGB565_BLACK);

    if ((touch_x < LCD_WIDTH) && (touch_y < LCD_HEIGHT))
    {
        lcd_fill_rect((touch_x > 4U) ? (uint16_t)(touch_x - 4U) : 0U, touch_y, 9U, 1U, RGB565_YELLOW);
        lcd_fill_rect(touch_x, (touch_y > 4U) ? (uint16_t)(touch_y - 4U) : 0U, 1U, 9U, RGB565_YELLOW);
    }
}

void P4_Display_Init(void)
{
    GPIO_InitTypeDef gpio = {0};
    /* The assembled panel is correctly oriented in its native mode. */
    static const uint8_t madctl = 0x00U;
    static const uint8_t pixel_format = 0x55U;
    static const uint8_t porch[] = {0x0CU, 0x0CU, 0x00U, 0x33U, 0x33U};
    static const uint8_t gate = 0x35U;
    static const uint8_t vcom = 0x32U;
    static const uint8_t lcm = 0x01U;
    static const uint8_t vdv = 0x15U;
    static const uint8_t vrhs = 0x20U;
    static const uint8_t frame_rate = 0x0FU;
    static const uint8_t power[] = {0xA4U, 0xA1U};
    static const uint8_t gamma_pos[] = {0xD0U,0x08U,0x0EU,0x09U,0x09U,0x05U,0x31U,0x33U,0x48U,0x17U,0x14U,0x15U,0x31U,0x34U};
    static const uint8_t gamma_neg[] = {0xD0U,0x08U,0x0EU,0x09U,0x09U,0x15U,0x31U,0x33U,0x48U,0x17U,0x14U,0x15U,0x31U,0x34U};

#if P4_LCD_BACKLIGHT_PROBE_ENABLE
    /* Isolate the physical LCD_BL net: no LCD reset, data, clock, or CS. */
    __HAL_RCC_GPIOD_CLK_ENABLE();
    HAL_GPIO_WritePin(LCD_BL_PORT, LCD_BL_PIN, GPIO_PIN_RESET);
    gpio.Pin = LCD_BL_PIN;
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(LCD_BL_PORT, &gpio);

    HAL_Delay(500U);
    HAL_GPIO_WritePin(LCD_BL_PORT, LCD_BL_PIN, GPIO_PIN_SET);
    g_backlight_probe_high = 1U;
    g_backlight_probe_last_ms = HAL_GetTick();
    g_ready = 1U;
    return;
#endif

    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOD_CLK_ENABLE();

    HAL_GPIO_WritePin(LCD_CS_PORT, LCD_CS_PIN, GPIO_PIN_SET);
    HAL_GPIO_WritePin(GPIOD, LCD_RST_PIN | LCD_DC_PIN | LCD_BL_PIN,
                      GPIO_PIN_RESET);

    gpio.Pin = LCD_CS_PIN;
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    HAL_GPIO_Init(LCD_CS_PORT, &gpio);

    /* PD3/PC1 remain in SPI2 alternate-function mode from P4_SPI2_Init(). */
    gpio.Pin = LCD_RST_PIN | LCD_DC_PIN | LCD_BL_PIN;
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    HAL_GPIO_Init(GPIOD, &gpio);

    HAL_GPIO_WritePin(LCD_CS_PORT, LCD_CS_PIN, GPIO_PIN_SET);
    HAL_GPIO_WritePin(LCD_DC_PORT, LCD_DC_PIN, GPIO_PIN_SET);
    HAL_Delay(10U);
    HAL_GPIO_WritePin(LCD_RST_PORT, LCD_RST_PIN, GPIO_PIN_RESET);
    HAL_Delay(20U);
    HAL_GPIO_WritePin(LCD_RST_PORT, LCD_RST_PIN, GPIO_PIN_SET);
    HAL_Delay(120U);

    lcd_command(0x11U);
    HAL_Delay(120U);
    lcd_command_data(0x36U, &madctl, 1U);
    lcd_command_data(0x3AU, &pixel_format, 1U);
    lcd_command_data(0xB2U, porch, sizeof(porch));
    lcd_command_data(0xB7U, &gate, 1U);
    lcd_command_data(0xBBU, &vcom, 1U);
    lcd_command_data(0xC2U, &lcm, 1U);
    lcd_command_data(0xC3U, &vdv, 1U);
    lcd_command_data(0xC4U, &vrhs, 1U);
    lcd_command_data(0xC6U, &frame_rate, 1U);
    lcd_command_data(0xD0U, power, sizeof(power));
    lcd_command_data(0xE0U, gamma_pos, sizeof(gamma_pos));
    lcd_command_data(0xE1U, gamma_neg, sizeof(gamma_neg));
    lcd_command(0x21U);
    lcd_command(0x29U);
    HAL_Delay(20U);
    /* PD13 is the LCD_BL net shown in the confirmed board schematic. */
    HAL_GPIO_WritePin(LCD_BL_PORT, LCD_BL_PIN, GPIO_PIN_SET);
    g_page = P4_PAGE_MONITOR;
    g_pending_action = P4_DISPLAY_ACTION_NONE;
    g_last_running = 0xFFU;
    lcd_draw_monitor_frame();
    g_ready = 1U;
}

static void lcd_queue_action(P4_DisplayAction action)
{
    if (g_pending_action == P4_DISPLAY_ACTION_NONE)
    {
        g_pending_action = action;
    }
}

void P4_Display_OnTouch(uint16_t x, uint16_t y)
{
    uint32_t now = HAL_GetTick();

    if (g_ready == 0U) return;
    if ((uint32_t)(now - g_last_touch_ms) < 250U) return;
    g_last_touch_ms = now;

    if (g_page == P4_PAGE_MONITOR)
    {
        if ((y < 40U) && (x < 48U))
        {
            lcd_queue_action(P4_DISPLAY_ACTION_TOGGLE_RUN);
        }
        else if ((y < 40U) && (x >= 170U))
        {
            g_page = P4_PAGE_CONTROL;
            lcd_draw_control_frame();
        }
        return;
    }

    if (g_page == P4_PAGE_CONTROL)
    {
        if (y < 40U)
        {
            g_page = P4_PAGE_MONITOR;
            g_last_bpm = 0xFFFFU;
            g_last_bpm_valid = 0xFFU;
            lcd_draw_monitor_frame();
        }
        else if ((y >= 48U) && (y < 96U))
        {
            lcd_queue_action((x < 120U) ? P4_DISPLAY_ACTION_SELFTEST :
                              P4_DISPLAY_ACTION_ZERO);
        }
        else if ((y >= 112U) && (y < 160U))
        {
            lcd_queue_action((x < 120U) ? P4_DISPLAY_ACTION_FULL :
                              P4_DISPLAY_ACTION_CLEAR_CAL);
        }
        else if ((y >= 176U) && (y < 224U))
        {
            if (x < 120U)
            {
                g_page = P4_PAGE_ALIGN;
                lcd_draw_alignment_page(0xFFFFU, 0xFFFFU);
            }
            else
            {
                g_page = P4_PAGE_MONITOR;
                g_last_bpm = 0xFFFFU;
                g_last_bpm_valid = 0xFFU;
                lcd_draw_monitor_frame();
            }
        }
        return;
    }

    if (y < 40U)
    {
        g_page = P4_PAGE_CONTROL;
        lcd_draw_control_frame();
    }
    else
    {
        lcd_draw_alignment_page(x, y);
    }
}

P4_DisplayAction P4_Display_TakeAction(void)
{
    P4_DisplayAction action = g_pending_action;
    g_pending_action = P4_DISPLAY_ACTION_NONE;
    return action;
}

void P4_Display_Update(const P4_DisplayData *data)
{
#if !P4_LCD_POWER_PROBE_ENABLE && !P4_LCD_BACKLIGHT_PROBE_ENABLE
    uint32_t now;
#endif

    if ((g_ready == 0U) || (data == NULL) || (g_page != P4_PAGE_MONITOR)) return;
#if P4_LCD_BACKLIGHT_PROBE_ENABLE
    (void)data;
    lcd_backlight_probe_task();
    return;
#elif P4_LCD_POWER_PROBE_ENABLE
    (void)data;
    lcd_power_probe_task();
    return;
#else
    now = HAL_GetTick();
    if ((uint32_t)(now - g_last_update_ms) < 200U) return;
    g_last_update_ms = now;

    if (data->running != g_last_running)
    {
        lcd_draw_run_icon(data->running);
        g_last_running = data->running;
    }

    if ((data->bpm != g_last_bpm) || (data->bpm_valid != g_last_bpm_valid))
    {
        lcd_draw_bpm(data->bpm, data->bpm_valid);
        g_last_bpm = data->bpm;
        g_last_bpm_valid = data->bpm_valid;
    }

    lcd_draw_live_values(data);
    lcd_draw_wear_status(data->wear_state, data->outlier);
#endif
}
