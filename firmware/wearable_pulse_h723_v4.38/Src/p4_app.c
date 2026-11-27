#include "p4_app.h"
#include "p4_config.h"
#include "p4_ads8685.h"
#include "p4_excitation.h"
#include "p4_sensor.h"
#include "p4_pulse.h"
#include "p4_display.h"
#include "p4_touch.h"
#include "p4_peripherals.h"
#include "usb_device.h"
#include "usbd_cdc_if.h"
#include "usb_diag.h"
#include <stdio.h>
#include <string.h>

typedef enum
{
    P4_SELFTEST_IDLE = 0,
    P4_SELFTEST_OFF_SETTLE,
    P4_SELFTEST_OFF_MEASURE,
    P4_SELFTEST_ON_SETTLE,
    P4_SELFTEST_ON_MEASURE
} P4_SelfTestState;

static struct
{
    uint8_t running;
    uint8_t adc_ready;
    uint8_t adc_error;
    uint8_t boot_sent;
    uint8_t usb_tx_busy_seen;
    uint8_t stream_rate;
    uint8_t range_code;
    uint8_t auto_selftest_pending;
    uint8_t pulse_enabled_prev;
    int8_t pulse_polarity;
    uint16_t display_bpm;
    uint8_t display_bpm_valid;
    uint32_t display_bpm_ms;
    uint32_t last_sample_ms;
    uint32_t last_stream_ms;
    uint32_t last_ble_stream_ms;
    uint32_t last_status_ms;
    uint32_t samples_ok;
    uint32_t samples_failed;
    P4_AdsStats adc;
    P4_SensorProcessor sensor;
    P4_SensorResult sensor_result;
    P4_PulseProcessor pulse;
    P4_PulseResult pulse_result;

    P4_SelfTestState selftest_state;
    uint32_t selftest_deadline_ms;
    uint32_t selftest_sum;
    uint16_t selftest_count;
    uint16_t selftest_off_carrier;
} g_app;

static volatile uint8_t g_rx_ring[P4_USB_RX_RING_SIZE];
static volatile uint16_t g_rx_head = 0U;
static volatile uint16_t g_rx_tail = 0U;
static char g_command[P4_COMMAND_MAX];
static uint16_t g_command_len = 0U;
static uint32_t g_command_last_byte_ms = 0U;
static char g_tx[P4_TX_BUFFER_SIZE];

static uint8_t usb_configured(void)
{
    return (hUsbDeviceHS.dev_state == USBD_STATE_CONFIGURED) ? 1U : 0U;
}

static const char *polarity_text(void)
{
    return (g_app.pulse_polarity < 0) ? "DOWN" : "UP";
}

static uint8_t selftest_busy(void)
{
    return (g_app.selftest_state != P4_SELFTEST_IDLE) ? 1U : 0U;
}

static uint16_t status_flags(void)
{
    uint16_t flags = 0U;
    if (usb_configured()) flags |= P4_FLAG_USB_CONFIGURED;
    if (g_app.adc_ready) flags |= P4_FLAG_ADC_READY;
    if (P4_Excitation_IsRunning()) flags |= P4_FLAG_DDS_RUNNING;
    if (g_app.running) flags |= P4_FLAG_RUNNING;
    if (g_app.sensor_result.calibrating) flags |= P4_FLAG_CALIBRATING;
    if (g_app.pulse_result.bpm_valid) flags |= P4_FLAG_BPM_VALID;
    if (g_app.adc_error) flags |= P4_FLAG_ADC_ERROR;
    if (g_app.usb_tx_busy_seen) flags |= P4_FLAG_USB_TX_BUSY;
    if (g_app.sensor.sensor_present) flags |= P4_FLAG_SENSOR_PRESENT;
    if (g_app.sensor.zeroed) flags |= P4_FLAG_SENSOR_ZEROED;
    if (g_app.sensor.full_valid) flags |= P4_FLAG_FULL_CAL_VALID;
    if (selftest_busy()) flags |= P4_FLAG_SELFTEST_BUSY;
    if (g_app.sensor_result.percent_valid) flags |= P4_FLAG_PERCENT_VALID;
    if (g_app.adc.phase_bins >= P4_SYNC_MIN_VALID_BINS) flags |= P4_FLAG_SYNC_VALID;
    if (P4_Bluetooth_IsReady()) flags |= P4_FLAG_BLE_READY;
    return flags;
}

static void usb_send(const char *text)
{
    uint16_t length;
    uint8_t result;

    if (text == NULL) return;
    length = (uint16_t)strlen(text);
    if (P4_Bluetooth_IsReady())
    {
        (void)P4_Bluetooth_Send((const uint8_t *)text, length);
    }
    if (!usb_configured()) return;
    result = CDC_Transmit_FS((uint8_t *)text, length);
    if (result == USBD_BUSY)
    {
        g_app.usb_tx_busy_seen = 1U;
        g_usb_diag.tx_busy_count++;
    }
    else if (result == USBD_OK)
    {
        g_usb_diag.tx_ok_count++;
    }
}

/* Telemetry uses a compact official-E104 packet over BLE, while USB retains
 * the long DATA frame expected by the existing PC upper computer. */
static void usb_only_send(const char *text)
{
    uint16_t length;
    uint8_t result;

    if ((text == NULL) || !usb_configured()) return;
    length = (uint16_t)strlen(text);
    result = CDC_Transmit_FS((uint8_t *)text, length);
    if (result == USBD_BUSY)
    {
        g_app.usb_tx_busy_seen = 1U;
        g_usb_diag.tx_busy_count++;
    }
    else if (result == USBD_OK)
    {
        g_usb_diag.tx_ok_count++;
    }
}

static void reset_pulse_detector(void)
{
    P4_Pulse_Reset(&g_app.pulse);
    P4_Pulse_SetPolarity(&g_app.pulse, g_app.pulse_polarity);
    memset(&g_app.pulse_result, 0, sizeof(g_app.pulse_result));
    g_app.display_bpm = 0U;
    g_app.display_bpm_valid = 0U;
    g_app.display_bpm_ms = 0U;
    g_app.pulse_enabled_prev = 0U;
}

static void start_selftest(uint32_t now)
{
    if (!g_app.adc_ready)
    {
        usb_send("ERR,SELFTEST,ADC_NOT_READY\r\n");
        return;
    }

    if (P4_Excitation_Mute() != HAL_OK)
    {
        g_app.adc_error = 1U;
        usb_send("ERR,SELFTEST,DDS_MUTE_FAIL\r\n");
        return;
    }
    g_app.selftest_state = P4_SELFTEST_OFF_SETTLE;
    g_app.selftest_deadline_ms = now + P4_SELFTEST_SETTLE_MS;
    g_app.selftest_sum = 0U;
    g_app.selftest_count = 0U;
    g_app.selftest_off_carrier = 0U;
    reset_pulse_detector();
    usb_send("OK,SELFTEST,PHASE=OFF_SETTLE\r\n");
}

static void send_selftest_result(void)
{
    (void)snprintf(g_tx, sizeof(g_tx),
        "SELFTEST,OFF=%u,ON=%u,DIFF=%d,TH=%u,RATIO=%u,PRESENT=%u\r\n",
        g_app.sensor.selftest_off_carrier,
        g_app.sensor.selftest_on_carrier,
        (int)((int32_t)g_app.sensor.selftest_on_carrier -
              (int32_t)g_app.sensor.selftest_off_carrier),
        g_app.sensor.selftest_threshold,
        g_app.sensor.selftest_ratio_permille,
        g_app.sensor.sensor_present);
    usb_send(g_tx);
}

static void send_status(void)
{
    P4_Ads8685_GetStats(&g_app.adc);
    (void)snprintf(g_tx, sizeof(g_tx),
        "STATUS,FW=%s,USB=%u,RUN=%u,ADC=%u,DDS=%u,RATE=%u,RANGE=%u,RB=%u,CARRIER=%u,RAW_RMS=%u,SYNCI=%ld,SYNCQ=%ld,BINS=%u,ZERO=%u,FULL=%u,PCT=%u,PCTV=%u,PRESENT=%u,ST=%u,OFF=%u,ON=%u,TH=%u,RATIO=%u,POL=%s,OK=%lu,FAIL=%lu,SPIERR=%lu,FLAGS=0x%04X\r\n",
        P4_FW_VERSION,
        usb_configured(), g_app.running, g_app.adc_ready,
        P4_Excitation_IsRunning(), g_app.stream_rate,
        g_app.range_code, (unsigned int)(g_app.adc.range_readback & 0x0FU),
        g_app.sensor_result.carrier,
        g_app.adc.rms_ac,
        (long)g_app.adc.sync_i,
        (long)g_app.adc.sync_q,
        g_app.adc.phase_bins,
        g_app.sensor.zero_carrier,
        g_app.sensor.full_carrier,
        g_app.sensor_result.pressure_percent,
        g_app.sensor_result.percent_valid,
        g_app.sensor.sensor_present,
        g_app.sensor.selftest_done,
        g_app.sensor.selftest_off_carrier,
        g_app.sensor.selftest_on_carrier,
        g_app.sensor.selftest_threshold,
        g_app.sensor.selftest_ratio_permille,
        polarity_text(),
        (unsigned long)g_app.samples_ok, (unsigned long)g_app.samples_failed,
        (unsigned long)g_app.adc.spi_errors, status_flags());
    usb_send(g_tx);
}

static void send_sensor_status(void)
{
    (void)snprintf(g_tx, sizeof(g_tx),
        "SENSOR,PATH=DDS_v-SENSOR-INPUT_I-U24-ADS8685,MEAS=SYNC_IQ,CARRIER=%u,SYNCI=%ld,SYNCQ=%ld,BINS=%u,ZERO=%u,FULL=%u,DELTA=%d,FILT=%d,PCT=%u,PCTV=%u,PRESENT=%u,SELFTEST=%u,OFF=%u,ON=%u,TH=%u,RATIO=%u,CAL=%u,POL=%s\r\n",
        g_app.sensor_result.carrier,
        (long)g_app.adc.sync_i,
        (long)g_app.adc.sync_q,
        g_app.adc.phase_bins,
        g_app.sensor.zero_carrier,
        g_app.sensor.full_carrier,
        g_app.sensor_result.signed_delta,
        g_app.sensor_result.filtered_delta,
        g_app.sensor_result.pressure_percent,
        g_app.sensor_result.percent_valid,
        g_app.sensor.sensor_present,
        g_app.sensor.selftest_done,
        g_app.sensor.selftest_off_carrier,
        g_app.sensor.selftest_on_carrier,
        g_app.sensor.selftest_threshold,
        g_app.sensor.selftest_ratio_permille,
        (unsigned int)g_app.sensor.cal_state,
        polarity_text());
    usb_send(g_tx);
    (void)snprintf(g_tx, sizeof(g_tx),
        "WEAR,RAW=%u,ROBUST=%u,MOTION=%u,OUTLIER=%u,REJECT=%lu,STATE=%u,STABLE=%u\r\n",
        g_app.sensor_result.raw_carrier, g_app.sensor_result.carrier,
        g_app.sensor_result.motion, g_app.sensor_result.outlier,
        (unsigned long)g_app.sensor_result.rejected_samples,
        g_app.sensor_result.wear_state, g_app.sensor_result.stable);
    usb_send(g_tx);
}

static void send_help(void)
{
    usb_send("CMD: START | STOP | RESET | SELFTEST | ZERO | FULL | CLEARCAL | SENSOR? | STATUS? | ADCINIT | RATE=1..50 | RANGE=0..4/8..11 | DDS=0/1 | POL=UP/DOWN | HELP\r\n");
}

static uint8_t valid_range(uint32_t value)
{
    return ((value <= 4U) || ((value >= 8U) && (value <= 11U))) ? 1U : 0U;
}

static uint32_t parse_u32(const char *text, uint8_t *ok)
{
    uint32_t value = 0U;
    uint8_t any = 0U;
    while ((*text >= '0') && (*text <= '9'))
    {
        any = 1U;
        value = value * 10U + (uint32_t)(*text - '0');
        text++;
    }
    *ok = any;
    return value;
}

static void uppercase(char *text)
{
    while (*text != '\0')
    {
        if ((*text >= 'a') && (*text <= 'z')) *text = (char)(*text - 'a' + 'A');
        text++;
    }
}

static uint8_t start_measurement(uint32_t now, uint8_t run_selftest)
{
    if (!g_app.adc_ready)
    {
        usb_send("ERR,START,ADC_NOT_READY\r\n");
        return 0U;
    }
    if (!P4_Excitation_IsRunning() && (P4_Excitation_Start() != HAL_OK))
    {
        g_app.adc_error = 1U;
        usb_send("ERR,START,DDS_FAIL\r\n");
        return 0U;
    }

    g_app.running = 1U;
    if (run_selftest && !selftest_busy() &&
        ((!g_app.sensor.selftest_done) || (!g_app.sensor.sensor_present)))
    {
        start_selftest(now);
    }
    return 1U;
}

static void stop_measurement(void)
{
    g_app.running = 0U;
    reset_pulse_detector();
    P4_Excitation_Stop();
}

static void handle_display_action(P4_DisplayAction action, uint32_t now)
{
    if (action == P4_DISPLAY_ACTION_NONE) return;

    if (action == P4_DISPLAY_ACTION_TOGGLE_RUN)
    {
        if (g_app.running)
        {
            stop_measurement();
            usb_send("OK,STOP,UI\r\n");
        }
        else if (start_measurement(now, 1U))
        {
            usb_send("OK,START,UI\r\n");
        }
        return;
    }

    if (action == P4_DISPLAY_ACTION_SELFTEST)
    {
        if (selftest_busy()) usb_send("ERR,SELFTEST,BUSY\r\n");
        else if (start_measurement(now, 0U))
        {
            start_selftest(now);
            usb_send("OK,SELFTEST,UI\r\n");
        }
        return;
    }

    if (action == P4_DISPLAY_ACTION_ZERO)
    {
        if (!g_app.sensor.sensor_present) usb_send("ERR,ZERO,SENSOR_NOT_PRESENT\r\n");
        else if (start_measurement(now, 0U))
        {
            P4_Sensor_StartZero(&g_app.sensor);
            reset_pulse_detector();
            usb_send("OK,ZERO,UI_KEEP_UNLOADED\r\n");
        }
        return;
    }

    if (action == P4_DISPLAY_ACTION_FULL)
    {
        if (!g_app.sensor.zeroed) usb_send("ERR,FULL,ZERO_REQUIRED\r\n");
        else if (!g_app.sensor.sensor_present) usb_send("ERR,FULL,SENSOR_NOT_PRESENT\r\n");
        else if (start_measurement(now, 0U))
        {
            P4_Sensor_StartFull(&g_app.sensor);
            reset_pulse_detector();
            usb_send("OK,FULL,UI_HOLD_REFERENCE\r\n");
        }
        return;
    }

    P4_Sensor_ClearCalibration(&g_app.sensor);
    memset(&g_app.sensor_result, 0, sizeof(g_app.sensor_result));
    reset_pulse_detector();
    usb_send("OK,CLEARCAL,UI\r\n");
}

static void process_command(char *command)
{
    uint8_t ok;
    uint32_t value;
    uint32_t now = HAL_GetTick();

    uppercase(command);

    if (strcmp(command, "START") == 0)
    {
        if (start_measurement(now, 1U)) usb_send("OK,START\r\n");
    }
    else if (strcmp(command, "STOP") == 0)
    {
        stop_measurement();
        usb_send("OK,STOP\r\n");
    }
    else if ((strcmp(command, "RESET") == 0) ||
             (strcmp(command, "RESETMEAS") == 0))
    {
        P4_Sensor_Init(&g_app.sensor);
        memset(&g_app.sensor_result, 0, sizeof(g_app.sensor_result));
        reset_pulse_detector();
        if (selftest_busy()) g_app.selftest_state = P4_SELFTEST_IDLE;
        if (start_measurement(now, 0U))
        {
            start_selftest(now);
            usb_send("OK,RESET,SELFTEST_STARTED\r\n");
        }
    }
    else if (strcmp(command, "SELFTEST") == 0)
    {
        if (selftest_busy()) usb_send("ERR,SELFTEST,BUSY\r\n");
        else if (start_measurement(now, 0U)) start_selftest(now);
    }
    else if ((strcmp(command, "ZERO") == 0) ||
             (strcmp(command, "CAL") == 0) ||
             (strcmp(command, "CALIBRATE") == 0))
    {
        if (selftest_busy()) usb_send("ERR,ZERO,SELFTEST_BUSY\r\n");
        else if (!g_app.sensor.sensor_present) usb_send("ERR,ZERO,SENSOR_NOT_PRESENT\r\n");
        else if (start_measurement(now, 0U))
        {
            P4_Sensor_StartZero(&g_app.sensor);
            reset_pulse_detector();
            usb_send("OK,ZERO,KEEP_SENSOR_UNLOADED_FOR_5S\r\n");
        }
    }
    else if (strcmp(command, "FULL") == 0)
    {
        if (!g_app.sensor.zeroed) usb_send("ERR,FULL,ZERO_REQUIRED\r\n");
        else if (!g_app.sensor.sensor_present) usb_send("ERR,FULL,SENSOR_NOT_PRESENT\r\n");
        else if (start_measurement(now, 0U))
        {
            P4_Sensor_StartFull(&g_app.sensor);
            reset_pulse_detector();
            usb_send("OK,FULL,HOLD_REFERENCE_PRESSURE_FOR_1P5S\r\n");
        }
    }
    else if (strcmp(command, "CLEARCAL") == 0)
    {
        P4_Sensor_ClearCalibration(&g_app.sensor);
        memset(&g_app.sensor_result, 0, sizeof(g_app.sensor_result));
        reset_pulse_detector();
        usb_send("OK,CLEARCAL\r\n");
    }
    else if ((strcmp(command, "STATUS?") == 0) || (strcmp(command, "STATUS") == 0))
    {
        send_status();
    }
    else if ((strcmp(command, "SENSOR?") == 0) || (strcmp(command, "SENSOR") == 0))
    {
        send_sensor_status();
    }
    else if (strcmp(command, "HELP") == 0)
    {
        send_help();
    }
    else if (strcmp(command, "ADCINIT") == 0)
    {
        HAL_StatusTypeDef status = P4_Ads8685_Init((P4_AdsRange)g_app.range_code);
        g_app.adc_ready = (status == HAL_OK) ? 1U : 0U;
        g_app.adc_error = (status == HAL_OK) ? 0U : 1U;
        if (status == HAL_OK)
        {
            P4_Sensor_ClearCalibration(&g_app.sensor);
            if (start_measurement(now, 0U)) start_selftest(now);
        }
        else usb_send("ERR,ADCINIT\r\n");
    }
    else if (strncmp(command, "RATE=", 5U) == 0)
    {
        value = parse_u32(command + 5, &ok);
        if (ok && (value >= 1U) && (value <= P4_SAMPLE_RATE_HZ))
        {
            g_app.stream_rate = (uint8_t)value;
            usb_send("OK,RATE\r\n");
        }
        else usb_send("ERR,RATE\r\n");
    }
    else if (strncmp(command, "RANGE=", 6U) == 0)
    {
        value = parse_u32(command + 6, &ok);
        if (ok && valid_range(value))
        {
            HAL_StatusTypeDef status = P4_Ads8685_SetRange((P4_AdsRange)value);
            if (status == HAL_OK)
            {
                g_app.range_code = (uint8_t)value;
                P4_Sensor_ClearCalibration(&g_app.sensor);
                if (start_measurement(now, 0U)) start_selftest(now);
            }
            else usb_send("ERR,RANGE,WRITE_FAIL\r\n");
        }
        else usb_send("ERR,RANGE\r\n");
    }
    else if (strncmp(command, "DDS=", 4U) == 0)
    {
        value = parse_u32(command + 4, &ok);
        if (ok && (value <= 1U))
        {
            if (value == 0U)
            {
                stop_measurement();
            }
            else if (!start_measurement(now, 0U))
            {
                return;
            }
            P4_Sensor_ClearCalibration(&g_app.sensor);
            reset_pulse_detector();
            usb_send("OK,DDS,CALIBRATION_CLEARED\r\n");
        }
        else usb_send("ERR,DDS\r\n");
    }
    else if (strcmp(command, "POL=UP") == 0)
    {
        g_app.pulse_polarity = 1;
        reset_pulse_detector();
        usb_send("OK,POL=UP\r\n");
    }
    else if (strcmp(command, "POL=DOWN") == 0)
    {
        g_app.pulse_polarity = -1;
        reset_pulse_detector();
        usb_send("OK,POL=DOWN\r\n");
    }
    else
    {
        usb_send("ERR,UNKNOWN,SEND_HELP\r\n");
    }
}

static void process_rx(void)
{
    while (g_rx_tail != g_rx_head)
    {
        uint8_t byte = g_rx_ring[g_rx_tail];
        g_rx_tail = (uint16_t)((g_rx_tail + 1U) % P4_USB_RX_RING_SIZE);

        if ((byte == '\r') || (byte == '\n'))
        {
            if (g_command_len > 0U)
            {
                g_command[g_command_len] = '\0';
                process_command(g_command);
                g_command_len = 0U;
            }
        }
        else if (g_command_len < (P4_COMMAND_MAX - 1U))
        {
            g_command[g_command_len++] = (char)byte;
            g_command_last_byte_ms = HAL_GetTick();
        }
        else
        {
            g_command_len = 0U;
        }
    }

    /* The E104 FFF2 Write characteristic commonly delivers a text packet
     * without CR/LF.  Treat an 80-ms idle gap as the end of that command. */
    if ((g_command_len > 0U) &&
        ((uint32_t)(HAL_GetTick() - g_command_last_byte_ms) >= 80U))
    {
        g_command[g_command_len] = '\0';
        process_command(g_command);
        g_command_len = 0U;
    }
}

static uint16_t current_carrier(void)
{
    /* Coherent 1-kHz I/Q magnitude extracted against the live DDS phase. */
    return g_app.adc.sync_magnitude;
}

static uint8_t read_measurement(void)
{
    if (P4_Ads8685_ReadBurst(P4_ADC_BURST_SAMPLES, &g_app.adc) == HAL_OK)
    {
        g_app.samples_ok++;
        g_app.adc_error = 0U;
        return 1U;
    }

    g_app.samples_failed++;
    g_app.adc_error = 1U;
    return 0U;
}

static void selftest_task(uint32_t now)
{
    if ((g_app.selftest_state == P4_SELFTEST_OFF_SETTLE) &&
        ((int32_t)(now - g_app.selftest_deadline_ms) >= 0))
    {
        g_app.selftest_state = P4_SELFTEST_OFF_MEASURE;
        g_app.selftest_sum = 0U;
        g_app.selftest_count = 0U;
    }

    if ((g_app.selftest_state == P4_SELFTEST_ON_SETTLE) &&
        ((int32_t)(now - g_app.selftest_deadline_ms) >= 0))
    {
        g_app.selftest_state = P4_SELFTEST_ON_MEASURE;
        g_app.selftest_sum = 0U;
        g_app.selftest_count = 0U;
    }

    if ((g_app.selftest_state == P4_SELFTEST_OFF_MEASURE) ||
        (g_app.selftest_state == P4_SELFTEST_ON_MEASURE))
    {
        if ((uint32_t)(now - g_app.last_sample_ms) < (1000U / P4_SAMPLE_RATE_HZ)) return;
        g_app.last_sample_ms = now;
        if (!read_measurement()) return;

        g_app.selftest_sum += current_carrier();
        g_app.selftest_count++;
        if (g_app.selftest_count < P4_SELFTEST_SAMPLES) return;

        if (g_app.selftest_state == P4_SELFTEST_OFF_MEASURE)
        {
            g_app.selftest_off_carrier = (uint16_t)(g_app.selftest_sum / g_app.selftest_count);
            if (P4_Excitation_Start() != HAL_OK)
            {
                g_app.adc_error = 1U;
                g_app.selftest_state = P4_SELFTEST_IDLE;
                usb_send("ERR,SELFTEST,DDS_START_FAIL\r\n");
                return;
            }
            g_app.selftest_state = P4_SELFTEST_ON_SETTLE;
            g_app.selftest_deadline_ms = now + P4_SELFTEST_SETTLE_MS;
        }
        else
        {
            uint16_t on_carrier = (uint16_t)(g_app.selftest_sum / g_app.selftest_count);
            P4_Sensor_SetSelfTest(&g_app.sensor, g_app.selftest_off_carrier, on_carrier);
            g_app.selftest_state = P4_SELFTEST_IDLE;
            send_selftest_result();
            if (g_app.sensor.sensor_present)
            {
                P4_Sensor_StartZero(&g_app.sensor);
                usb_send("OK,ZERO,AUTO_AFTER_SELFTEST,KEEP_UNLOADED_FOR_5S\r\n");
            }
            else
            {
                usb_send("WARN,SELFTEST,SENSOR_NOT_PRESENT,CHECK_DDS_v_AND_Input_v\r\n");
            }
        }
    }
}

static void normal_measurement_task(uint32_t now)
{
    P4_SensorCalState old_cal_state;
    uint8_t pulse_enabled;

    if ((uint32_t)(now - g_app.last_sample_ms) < (1000U / P4_SAMPLE_RATE_HZ)) return;
    g_app.last_sample_ms = now;
    if (!read_measurement()) return;

    old_cal_state = g_app.sensor.cal_state;
    P4_Sensor_Process(&g_app.sensor, current_carrier(), &g_app.sensor_result);

    if ((old_cal_state != P4_SENSOR_CAL_IDLE) &&
        (g_app.sensor.cal_state == P4_SENSOR_CAL_IDLE))
    {
        if (old_cal_state == P4_SENSOR_CAL_ZERO)
        {
            (void)snprintf(g_tx, sizeof(g_tx), "CALDONE,ZERO=%u\r\n",
                           g_app.sensor.zero_carrier);
            usb_send(g_tx);
        }
        else
        {
            (void)snprintf(g_tx, sizeof(g_tx), "CALDONE,FULL=%u,VALID=%u\r\n",
                           g_app.sensor.full_carrier, g_app.sensor.full_valid);
            usb_send(g_tx);
        }
    }

    pulse_enabled = (g_app.sensor.sensor_present && g_app.sensor.zeroed &&
                     !g_app.sensor_result.calibrating) ? 1U : 0U;

    if (pulse_enabled)
    {
        if (!g_app.pulse_enabled_prev) reset_pulse_detector();
        g_app.pulse_enabled_prev = 1U;
        P4_Pulse_Process(&g_app.pulse, g_app.sensor_result.filtered_delta,
                         now, &g_app.pulse_result);
    }
    else
    {
        if (g_app.pulse_enabled_prev) reset_pulse_detector();
        memset(&g_app.pulse_result, 0, sizeof(g_app.pulse_result));
        g_app.pulse_enabled_prev = 0U;
    }
}

static void display_task(void)
{
#if P4_DISPLAY_ENABLE
    P4_DisplayData data;
    uint32_t now = HAL_GetTick();

    /* Retain a recently confirmed BPM briefly through a weak/noisy beat.
     * Explicit STOP, calibration, and detector reset still clear it at once. */
    if (g_app.pulse_result.bpm_valid)
    {
        g_app.display_bpm = g_app.pulse_result.bpm;
        g_app.display_bpm_valid = 1U;
        g_app.display_bpm_ms = now;
    }
    else if (g_app.display_bpm_valid &&
             ((uint32_t)(now - g_app.display_bpm_ms) > P4_DISPLAY_BPM_HOLD_MS))
    {
        g_app.display_bpm_valid = 0U;
    }

    data.bpm = g_app.display_bpm;
    data.bpm_valid = g_app.display_bpm_valid;
    data.quality = g_app.pulse_result.quality;
    data.sensor_present = g_app.sensor.sensor_present;
    data.zeroed = g_app.sensor.zeroed;
    data.calibrating = g_app.sensor_result.calibrating;
    data.pressure_percent = g_app.sensor_result.pressure_percent;
    data.percent_valid = g_app.sensor_result.percent_valid;
    data.running = g_app.running;
    data.wear_state = g_app.sensor_result.wear_state;
    data.stable = g_app.sensor_result.stable;
    data.outlier = g_app.sensor_result.outlier;
    data.filtered_delta = g_app.sensor_result.filtered_delta;
    P4_Display_Update(&data);
#endif
}

static void send_telemetry(uint32_t now)
{
    /*
     * Keep the V3 DATA column count for backward compatibility. The CARRIER
     * field is now the synchronous I/Q magnitude; ADC_RMS remains a broadband
     * diagnostic only.
     */
    (void)snprintf(g_tx, sizeof(g_tx),
        "DATA,%lu,%u,%u,%u,%u,%u,%u,%u,%d,%d,%u,%u,%d,%u,%u,%u,%u,%u,0x%04X\r\n",
        (unsigned long)now,
        g_app.adc.latest,
        g_app.adc.mean,
        g_app.adc.amplitude,
        g_app.adc.rms_ac,
        g_app.sensor_result.carrier,
        g_app.sensor.zero_carrier,
        g_app.sensor.full_carrier,
        g_app.sensor_result.signed_delta,
        g_app.sensor_result.filtered_delta,
        g_app.sensor_result.pressure_percent,
        g_app.sensor_result.percent_valid,
        g_app.pulse_result.filtered,
        g_app.pulse_result.threshold,
        g_app.pulse_result.bpm,
        g_app.pulse_result.bpm_valid,
        g_app.pulse_result.quality,
        g_app.sensor.sensor_present,
        status_flags());
    usb_only_send(g_tx);

    if (P4_Bluetooth_IsReady() &&
        ((uint32_t)(now - g_app.last_ble_stream_ms) >=
         (1000U / P4_BLUETOOTH_STREAM_RATE_HZ)))
    {
        g_app.last_ble_stream_ms = now;
        (void)snprintf(g_tx, sizeof(g_tx),
            "P,%u,%u,%u,%d,%u,0x%04X\r\n",
            g_app.pulse_result.bpm,
            g_app.pulse_result.bpm_valid,
            (unsigned int)(g_app.sensor_result.pressure_percent * 100U),
            g_app.pulse_result.filtered,
            g_app.pulse_result.quality,
            status_flags());
        (void)P4_Bluetooth_Send((const uint8_t *)g_tx, (uint16_t)strlen(g_tx));
    }
}

void P4_App_Init(void)
{
    HAL_StatusTypeDef adc_status;
    HAL_StatusTypeDef dds_status;

    memset(&g_app, 0, sizeof(g_app));
    g_app.running = 1U;
    g_app.stream_rate = P4_STREAM_RATE_HZ;
    g_app.range_code = P4_ADC_RANGE_DEFAULT;
    g_app.pulse_polarity = 1;
    g_app.auto_selftest_pending = 1U;

    P4_Sensor_Init(&g_app.sensor);
    P4_Pulse_Init(&g_app.pulse);
    P4_Pulse_SetPolarity(&g_app.pulse, g_app.pulse_polarity);

    dds_status = P4_Excitation_Start();
    adc_status = P4_Ads8685_Init((P4_AdsRange)g_app.range_code);

    g_app.adc_ready = (adc_status == HAL_OK) ? 1U : 0U;
    g_app.adc_error = ((adc_status == HAL_OK) && (dds_status == HAL_OK)) ? 0U : 1U;
}

void P4_App_Task(void)
{
    uint32_t now = HAL_GetTick();
    uint32_t stream_interval;
#if P4_TOUCH_ENABLE
    P4_TouchEvent touch_event;
#endif

    process_rx();

#if P4_TOUCH_ENABLE
    if (P4_Touch_Task(&touch_event) != 0U)
    {
        P4_Display_OnTouch(touch_event.x, touch_event.y);
#if P4_TOUCH_DEBUG_STREAM
        if (usb_configured())
        {
            (void)snprintf(g_tx, sizeof(g_tx),
                "TP,RAWX=%u,RAWY=%u,MAPX=%u,MAPY=%u\r\n",
                touch_event.raw_x, touch_event.raw_y,
                touch_event.x, touch_event.y);
            usb_send(g_tx);
        }
#endif
    }
#endif

    handle_display_action(P4_Display_TakeAction(), now);

    if (usb_configured() && !g_app.boot_sent)
    {
        g_app.boot_sent = 1U;
        usb_send("P4_BOOT,FW=" P4_FW_VERSION ",FRONTEND=TIA_453K_20PF,MEAS=SYNC_IQ_1KHZ\r\n");
        g_app.last_status_ms = now;
    }
    else if (!usb_configured())
    {
        g_app.boot_sent = 0U;
    }

    if (g_app.boot_sent && ((uint32_t)(now - g_app.last_status_ms) >= 300U) &&
        (g_app.last_status_ms != 0U))
    {
        send_status();
        g_app.last_status_ms = 0U;
    }

    if (g_app.auto_selftest_pending && g_app.running && g_app.adc_ready &&
        ((uint32_t)now >= 600U) && !selftest_busy())
    {
        g_app.auto_selftest_pending = 0U;
        start_selftest(now);
    }

    if (g_app.running && g_app.adc_ready)
    {
        if (selftest_busy()) selftest_task(now);
        else normal_measurement_task(now);
    }

    display_task();

    stream_interval = 1000U / g_app.stream_rate;
    if (stream_interval == 0U) stream_interval = 1U;
    if (g_app.running && (usb_configured() || P4_Bluetooth_IsReady()) &&
        ((uint32_t)(now - g_app.last_stream_ms) >= stream_interval))
    {
        g_app.last_stream_ms = now;
        send_telemetry(now);
    }
}

void P4_App_OnUsbRx(const uint8_t *data, uint32_t length)
{
    uint32_t i;

    if (data == NULL) return;

    for (i = 0U; i < length; ++i)
    {
        uint16_t next = (uint16_t)((g_rx_head + 1U) % P4_USB_RX_RING_SIZE);
        if (next == g_rx_tail) break;
        g_rx_ring[g_rx_head] = data[i];
        g_rx_head = next;
        g_command_last_byte_ms = HAL_GetTick();
    }
}

uint8_t P4_App_HasHardwareError(void)
{
    /* Stopped measurement is a valid user state, not a hardware fault. */
    return g_app.adc_error ? 1U : 0U;
}
