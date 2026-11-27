#include "p4_ads8685.h"
#include "p4_peripherals.h"
#include "p4_excitation.h"
#include "p4_config.h"
#include "main.h"
#include <string.h>

#define ADS_CMD_NOP                 0x00000000UL
#define ADS_CMD_READ_HWORD_BASE     (0x19UL << 27)
#define ADS_CMD_WRITE_BASE          (0x1AUL << 27)
#define ADS_REG_RANGE_SEL           0x14U
#define P4_SYNC_PHASES              16U
#define P4_REF_SCALE                1024L

/* Q10 sine/cosine references for the same 16 phases used by DDS_v. */
static const int16_t g_sin_q10[P4_SYNC_PHASES] = {
       0,  392,  724,  946,
    1024,  946,  724,  392,
       0, -392, -724, -946,
   -1024, -946, -724, -392
};

static const int16_t g_cos_q10[P4_SYNC_PHASES] = {
    1024,  946,  724,  392,
       0, -392, -724, -946,
   -1024, -946, -724, -392,
       0,  392,  724,  946
};

static P4_AdsStats g_stats;

static uint16_t integer_sqrt_u32(uint32_t value)
{
    uint32_t root = 0U;
    uint32_t bit = 1UL << 30;

    while (bit > value) bit >>= 2;
    while (bit != 0U)
    {
        if (value >= (root + bit))
        {
            value -= root + bit;
            root = (root >> 1) + bit;
        }
        else
        {
            root >>= 1;
        }
        bit >>= 2;
    }
    return (root > 65535U) ? 65535U : (uint16_t)root;
}

static uint32_t integer_sqrt_u64(uint64_t value)
{
    uint64_t root = 0ULL;
    uint64_t bit = 1ULL << 62;

    while (bit > value) bit >>= 2;
    while (bit != 0ULL)
    {
        if (value >= (root + bit))
        {
            value -= root + bit;
            root = (root >> 1) + bit;
        }
        else
        {
            root >>= 1;
        }
        bit >>= 2;
    }

    return (root > 0xFFFFFFFFULL) ? 0xFFFFFFFFUL : (uint32_t)root;
}

static uint32_t make_write(uint16_t address, uint16_t data)
{
    return ADS_CMD_WRITE_BASE | (((uint32_t)address & 0x01FFUL) << 16) | data;
}

static uint32_t make_read_hword(uint16_t address)
{
    return ADS_CMD_READ_HWORD_BASE | (((uint32_t)address & 0x01FFUL) << 16);
}

static HAL_StatusTypeDef transfer32_phase(uint32_t tx_word, uint32_t *rx_word,
                                           uint8_t *conversion_phase)
{
    uint8_t tx[4];
    uint8_t rx[4] = {0U, 0U, 0U, 0U};
    HAL_StatusTypeDef status;
    uint32_t primask;
    uint8_t phase;

    tx[0] = (uint8_t)(tx_word >> 24);
    tx[1] = (uint8_t)(tx_word >> 16);
    tx[2] = (uint8_t)(tx_word >> 8);
    tx[3] = (uint8_t)tx_word;

    HAL_GPIO_WritePin(ADS_CONVST_GPIO_Port, ADS_CONVST_Pin, GPIO_PIN_RESET);
    status = HAL_SPI_TransmitReceive(&hspi1, tx, rx, 4U, P4_ADC_SPI_TIMEOUT_MS);

    /*
     * The rising edge starts the next conversion. Capture the DDS phase and
     * generate that edge atomically so the returned sample can be correlated
     * with the exact phase that launched its conversion.
     */
    primask = __get_PRIMASK();
    __disable_irq();
    phase = P4_Excitation_GetPhaseIndex();
    HAL_GPIO_WritePin(ADS_CONVST_GPIO_Port, ADS_CONVST_Pin, GPIO_PIN_SET);
    if (primask == 0U) __enable_irq();

    P4_DelayUs(P4_ADC_CONVERSION_DELAY_US);

    g_stats.frames++;
    g_stats.last_status = status;
    if (status != HAL_OK)
    {
        g_stats.spi_errors++;
        return status;
    }

    if (conversion_phase != NULL)
    {
        *conversion_phase = phase;
    }

    if (rx_word != NULL)
    {
        *rx_word = ((uint32_t)rx[0] << 24) |
                   ((uint32_t)rx[1] << 16) |
                   ((uint32_t)rx[2] << 8) |
                   (uint32_t)rx[3];
    }
    return HAL_OK;
}

static HAL_StatusTypeDef transfer32(uint32_t tx_word, uint32_t *rx_word)
{
    return transfer32_phase(tx_word, rx_word, NULL);
}

static HAL_StatusTypeDef write_register(uint16_t address, uint16_t value)
{
    uint32_t response;
    return transfer32(make_write(address, value), &response);
}

HAL_StatusTypeDef P4_Ads8685_ReadRegister(uint16_t address, uint16_t *value)
{
    uint32_t response;
    HAL_StatusTypeDef status;

    if (value == NULL) return HAL_ERROR;

    status = transfer32(make_read_hword(address), &response);
    if (status != HAL_OK) return status;

    status = transfer32(ADS_CMD_NOP, &response);
    if (status != HAL_OK) return status;

    *value = (uint16_t)(response >> 16);
    return HAL_OK;
}

HAL_StatusTypeDef P4_Ads8685_SetRange(P4_AdsRange range)
{
    HAL_StatusTypeDef status;
    uint16_t readback = 0xFFFFU;

    status = write_register(ADS_REG_RANGE_SEL, (uint16_t)range & 0x000FU);
    if (status != HAL_OK) return status;

    status = P4_Ads8685_ReadRegister(ADS_REG_RANGE_SEL, &readback);
    if (status != HAL_OK) return status;

    g_stats.range_code = (uint8_t)range;
    g_stats.range_readback = readback;

    return (((uint8_t)readback & 0x0FU) == ((uint8_t)range & 0x0FU)) ? HAL_OK : HAL_ERROR;
}

HAL_StatusTypeDef P4_Ads8685_Init(P4_AdsRange range)
{
    uint32_t response;
    HAL_StatusTypeDef status;

    memset(&g_stats, 0, sizeof(g_stats));
    g_stats.init_attempts = 1U;
    g_stats.range_code = (uint8_t)range;

    HAL_GPIO_WritePin(ADS_CONVST_GPIO_Port, ADS_CONVST_Pin, GPIO_PIN_SET);
    HAL_GPIO_WritePin(ADS_RESET_GPIO_Port, ADS_RESET_Pin, GPIO_PIN_RESET);
    P4_DelayUs(10U);
    HAL_GPIO_WritePin(ADS_RESET_GPIO_Port, ADS_RESET_Pin, GPIO_PIN_SET);
    HAL_Delay(25U);

    status = transfer32(ADS_CMD_NOP, &response);
    if (status != HAL_OK) return status;
    status = transfer32(ADS_CMD_NOP, &response);
    if (status != HAL_OK) return status;

    status = P4_Ads8685_SetRange(range);
    g_stats.last_status = status;
    return status;
}

HAL_StatusTypeDef P4_Ads8685_ReadBurst(uint16_t count, P4_AdsStats *result)
{
    uint32_t response;
    uint32_t sum = 0U;
    uint64_t sum_square = 0ULL;
    uint32_t phase_sum[P4_SYNC_PHASES] = {0U};
    uint16_t phase_count[P4_SYNC_PHASES] = {0U};
    uint16_t phase_average[P4_SYNC_PHASES] = {0U};
    uint16_t minimum = 0xFFFFU;
    uint16_t maximum = 0U;
    uint16_t latest = 0U;
    uint16_t mean;
    uint32_t variance;
    uint8_t phase_for_result = 0U;
    uint8_t next_phase = 0U;
    uint8_t valid_bins = 0U;
    uint32_t phase_mean_sum = 0U;
    int64_t sync_i = 0LL;
    int64_t sync_q = 0LL;
    uint32_t sync_magnitude = 0U;
    HAL_StatusTypeDef status;

    if ((count == 0U) || (result == NULL)) return HAL_ERROR;

    /* Prime the ADS8685 pipeline and remember the phase of this conversion. */
    status = transfer32_phase(ADS_CMD_NOP, &response, &phase_for_result);
    if (status != HAL_OK) return status;

    for (uint16_t i = 0U; i < count; ++i)
    {
        status = transfer32_phase(ADS_CMD_NOP, &response, &next_phase);
        if (status != HAL_OK) return status;

        latest = (uint16_t)(response >> 16);
        if (latest < minimum) minimum = latest;
        if (latest > maximum) maximum = latest;
        sum += latest;
        sum_square += (uint64_t)latest * (uint64_t)latest;

        phase_for_result &= 0x0FU;
        phase_sum[phase_for_result] += latest;
        phase_count[phase_for_result]++;
        phase_for_result = next_phase;
    }

    mean = (uint16_t)(sum / count);
    {
        uint64_t mean_square = (uint64_t)mean * (uint64_t)mean;
        uint64_t average_square = sum_square / count;
        variance = (average_square > mean_square) ?
                   (uint32_t)(average_square - mean_square) : 0U;
    }

    /*
     * Phase-bin averaging prevents uneven SPI sampling density from biasing the
     * correlation. Removing the average across phase bins rejects ADC DC offset.
     */
    for (uint8_t phase = 0U; phase < P4_SYNC_PHASES; ++phase)
    {
        if (phase_count[phase] != 0U)
        {
            phase_average[phase] = (uint16_t)(phase_sum[phase] / phase_count[phase]);
            phase_mean_sum += phase_average[phase];
            valid_bins++;
        }
    }

    if (valid_bins >= P4_SYNC_MIN_VALID_BINS)
    {
        int32_t phase_mean = (int32_t)(phase_mean_sum / valid_bins);

        for (uint8_t phase = 0U; phase < P4_SYNC_PHASES; ++phase)
        {
            if (phase_count[phase] != 0U)
            {
                int32_t centered = (int32_t)phase_average[phase] - phase_mean;
                sync_i += (int64_t)centered * g_cos_q10[phase];
                sync_q += (int64_t)centered * g_sin_q10[phase];
            }
        }

        {
            uint64_t power = (uint64_t)(sync_i * sync_i) +
                             (uint64_t)(sync_q * sync_q);
            uint32_t vector_magnitude = integer_sqrt_u64(power);
            uint32_t denominator = (uint32_t)valid_bins * (uint32_t)P4_REF_SCALE;
            sync_magnitude = (denominator != 0U) ?
                             ((2U * vector_magnitude) / denominator) : 0U;
        }
    }

    g_stats.latest = latest;
    g_stats.minimum = minimum;
    g_stats.maximum = maximum;
    g_stats.mean = mean;
    g_stats.amplitude = (uint16_t)(maximum - minimum);
    g_stats.rms_ac = integer_sqrt_u32(variance);
    g_stats.sync_magnitude = (sync_magnitude > 65535U) ? 65535U : (uint16_t)sync_magnitude;
    g_stats.sync_i = (sync_i > 2147483647LL) ? 2147483647L :
                     ((sync_i < -2147483647LL) ? -2147483647L : (int32_t)sync_i);
    g_stats.sync_q = (sync_q > 2147483647LL) ? 2147483647L :
                     ((sync_q < -2147483647LL) ? -2147483647L : (int32_t)sync_q);
    g_stats.phase_bins = valid_bins;
    g_stats.last_status = HAL_OK;

    *result = g_stats;
    return HAL_OK;
}

void P4_Ads8685_GetStats(P4_AdsStats *stats)
{
    if (stats != NULL)
    {
        *stats = g_stats;
    }
}
