#include "p4_touch.h"
#include "p4_config.h"
#include "p4_peripherals.h"
#include "stm32h7xx_hal.h"

/* Confirmed by watch_down_cpt.ioc and P169H002-CTP touch documentation. */
#define TP_PORT                  GPIOB
#define TP_SCL_PIN               GPIO_PIN_10
#define TP_SDA_PIN               GPIO_PIN_11
#define TP_RST_PIN               GPIO_PIN_14
#define TP_IRQ_PIN               GPIO_PIN_15

#define CST816_ADDR_7BIT         0x15U
#define CST816_REG_GESTURE       0x01U
#define CST816_REG_CHIP_ID       0xA7U
#define CST816_REG_AUTOSLEEP     0xF9U
#define CST816_GESTURE_CLICK     0x05U
#define CST816_GESTURE_DBLCLICK  0x0BU

static uint8_t g_present = 0U;
static uint8_t g_contact = 0U;
static uint32_t g_last_poll_ms = 0U;

static uint16_t touch_map_axis(uint16_t raw, int32_t scale_q10,
                               int32_t offset, uint16_t maximum)
{
    int32_t value = ((int32_t)raw * scale_q10 + 512) / 1024 + offset;
    if (value < 0) return 0U;
    if (value > (int32_t)maximum) return maximum;
    return (uint16_t)value;
}

/*
 * The running project deliberately keeps the known-good 64-MHz clock setup.
 * Use a low-rate open-drain I2C implementation rather than importing an I2C
 * timing value generated for the original 550-MHz CubeMX clock tree.
 */
static void i2c_delay(void)
{
    P4_DelayUs(5U); /* about 100 kHz bus rate */
}

static void scl(uint8_t high)
{
    HAL_GPIO_WritePin(TP_PORT, TP_SCL_PIN, (high != 0U) ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

static void sda(uint8_t high)
{
    HAL_GPIO_WritePin(TP_PORT, TP_SDA_PIN, (high != 0U) ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

static uint8_t sda_read(void)
{
    return (HAL_GPIO_ReadPin(TP_PORT, TP_SDA_PIN) == GPIO_PIN_SET) ? 1U : 0U;
}

static void i2c_start(void)
{
    sda(1U);
    scl(1U);
    i2c_delay();
    sda(0U);
    i2c_delay();
    scl(0U);
}

static void i2c_stop(void)
{
    sda(0U);
    i2c_delay();
    scl(1U);
    i2c_delay();
    sda(1U);
    i2c_delay();
}

static uint8_t i2c_write_byte(uint8_t value)
{
    uint8_t bit;

    for (bit = 0U; bit < 8U; ++bit)
    {
        sda((value & 0x80U) != 0U);
        i2c_delay();
        scl(1U);
        i2c_delay();
        scl(0U);
        value <<= 1U;
    }

    sda(1U);
    i2c_delay();
    scl(1U);
    i2c_delay();
    bit = (sda_read() == 0U) ? 1U : 0U;
    scl(0U);
    return bit;
}

static uint8_t i2c_read_byte(uint8_t acknowledge)
{
    uint8_t bit;
    uint8_t value = 0U;

    sda(1U);
    for (bit = 0U; bit < 8U; ++bit)
    {
        value <<= 1U;
        scl(1U);
        i2c_delay();
        if (sda_read() != 0U) value |= 1U;
        scl(0U);
        i2c_delay();
    }

    sda((acknowledge != 0U) ? 0U : 1U);
    i2c_delay();
    scl(1U);
    i2c_delay();
    scl(0U);
    sda(1U);
    return value;
}

static uint8_t cst816_read(uint8_t reg, uint8_t *data, uint8_t length)
{
    uint8_t i;

    if ((data == NULL) || (length == 0U)) return 0U;
    i2c_start();
    if (i2c_write_byte((uint8_t)(CST816_ADDR_7BIT << 1U)) == 0U) { i2c_stop(); return 0U; }
    if (i2c_write_byte(reg) == 0U) { i2c_stop(); return 0U; }
    i2c_start();
    if (i2c_write_byte((uint8_t)((CST816_ADDR_7BIT << 1U) | 1U)) == 0U) { i2c_stop(); return 0U; }
    for (i = 0U; i < length; ++i)
    {
        data[i] = i2c_read_byte((i + 1U < length) ? 1U : 0U);
    }
    i2c_stop();
    return 1U;
}

static void cst816_write(uint8_t reg, uint8_t value)
{
    i2c_start();
    if (i2c_write_byte((uint8_t)(CST816_ADDR_7BIT << 1U)) != 0U)
    {
        if (i2c_write_byte(reg) != 0U) (void)i2c_write_byte(value);
    }
    i2c_stop();
}

void P4_Touch_Init(void)
{
    GPIO_InitTypeDef gpio = {0};
    uint8_t chip_id = 0U;

#if !P4_TOUCH_ENABLE
    return;
#endif

    __HAL_RCC_GPIOB_CLK_ENABLE();

    /* PB10/PB11 are I2C2 SCL/SDA in the supplied IOC. */
    gpio.Pin = TP_SCL_PIN | TP_SDA_PIN;
    gpio.Mode = GPIO_MODE_OUTPUT_OD;
    gpio.Pull = GPIO_PULLUP;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(TP_PORT, &gpio);
    scl(1U);
    sda(1U);

    gpio.Pin = TP_RST_PIN;
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(TP_PORT, &gpio);
    HAL_GPIO_WritePin(TP_PORT, TP_RST_PIN, GPIO_PIN_RESET);
    HAL_Delay(10U);
    HAL_GPIO_WritePin(TP_PORT, TP_RST_PIN, GPIO_PIN_SET);
    HAL_Delay(100U);

    gpio.Pin = TP_IRQ_PIN;
    gpio.Mode = GPIO_MODE_INPUT;
    gpio.Pull = GPIO_PULLUP;
    HAL_GPIO_Init(TP_PORT, &gpio);

    if (cst816_read(CST816_REG_CHIP_ID, &chip_id, 1U) != 0U)
    {
        g_present = 1U;
        cst816_write(CST816_REG_AUTOSLEEP, 5U);
    }
}

uint8_t P4_Touch_IsPresent(void)
{
    return g_present;
}

uint8_t P4_Touch_Task(P4_TouchEvent *event)
{
    uint8_t data[6];
    uint8_t fingers;
    uint8_t pressed;
    uint32_t now = HAL_GetTick();

    if ((event == NULL) || (g_present == 0U)) return 0U;
    if ((uint32_t)(now - g_last_poll_ms) < 20U) return 0U;
    g_last_poll_ms = now;

    /*
     * The supplied IOC configures TP_IRQ as a falling-edge pulse. Poll the
     * controller every 20 ms during bring-up so a short IRQ pulse cannot be
     * missed before the production EXTI handler is added.
     */
    if (cst816_read(CST816_REG_GESTURE, data, sizeof(data)) == 0U) return 0U;

    fingers = (uint8_t)(data[1] & 0x0FU);
    pressed = ((fingers != 0U) || (data[0] == CST816_GESTURE_CLICK) ||
               (data[0] == CST816_GESTURE_DBLCLICK)) ? 1U : 0U;
    if (pressed == 0U)
    {
        g_contact = 0U;
        return 0U;
    }
    if (g_contact != 0U) return 0U;
    g_contact = 1U;

    event->gesture = data[0];
    event->raw_x = (uint16_t)(((uint16_t)(data[2] & 0x0FU) << 8U) | data[3]);
    event->raw_y = (uint16_t)(((uint16_t)(data[4] & 0x0FU) << 8U) | data[5]);
    event->x = touch_map_axis(event->raw_x, P4_TOUCH_X_SCALE_Q10,
                              P4_TOUCH_X_OFFSET, 239U);
    event->y = touch_map_axis(event->raw_y, P4_TOUCH_Y_SCALE_Q10,
                              P4_TOUCH_Y_OFFSET, 279U);
    return 1U;
}
