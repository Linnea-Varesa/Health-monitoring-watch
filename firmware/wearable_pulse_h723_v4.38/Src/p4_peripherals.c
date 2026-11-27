#include "p4_peripherals.h"
#include "main.h"
#include "p4_config.h"

SPI_HandleTypeDef hspi1;
SPI_HandleTypeDef hspi2;
DAC_HandleTypeDef hdac1;
TIM_HandleTypeDef htim6;

/* The radio UART is deliberately independent from USB-CDC.  USB may be
 * unplugged or its endpoint may be busy without holding up sampling. */
static uint8_t g_ble_tx_ring[P4_BLUETOOTH_TX_RING_SIZE];
static volatile uint16_t g_ble_tx_head = 0U;
static volatile uint16_t g_ble_tx_tail = 0U;
static volatile uint8_t g_ble_rx_ring[P4_BLUETOOTH_RX_RING_SIZE];
static volatile uint16_t g_ble_rx_head = 0U;
static volatile uint16_t g_ble_rx_tail = 0U;
static uint8_t g_ble_ready = 0U;

static uint16_t ble_next(uint16_t index)
{
    return (uint16_t)((index + 1U) % P4_BLUETOOTH_TX_RING_SIZE);
}

static uint16_t ble_rx_next(uint16_t index)
{
    return (uint16_t)((index + 1U) % P4_BLUETOOTH_RX_RING_SIZE);
}

void P4_BoardGPIO_Init(void)
{
    GPIO_InitTypeDef gpio = {0};

    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOD_CLK_ENABLE();
    __HAL_RCC_GPIOE_CLK_ENABLE();

    HAL_GPIO_WritePin(ADS_CONVST_GPIO_Port, ADS_CONVST_Pin, GPIO_PIN_SET);
    HAL_GPIO_WritePin(ADS_RESET_GPIO_Port, ADS_RESET_Pin, GPIO_PIN_SET);

    gpio.Pin = ADS_CONVST_Pin;
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    HAL_GPIO_Init(ADS_CONVST_GPIO_Port, &gpio);

    gpio.Pin = ADS_RESET_Pin;
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(ADS_RESET_GPIO_Port, &gpio);

    /* E104-BT5005A control pins.  Keep reset released and disconnect low;
     * transparent/config mode is selected later in P4_Bluetooth_Init(). */
    HAL_GPIO_WritePin(BLU_RST_GPIO_Port, BLU_RST_Pin, GPIO_PIN_SET);       /* active low */
    HAL_GPIO_WritePin(BLU_DISC_GPIO_Port, BLU_DISC_Pin | BLU_WKP_Pin, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(BLU_MODE_GPIO_Port, BLU_MODE_Pin, GPIO_PIN_RESET);

    gpio.Pin = BLU_MODE_Pin | BLU_DISC_Pin | BLU_WKP_Pin;
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOE, &gpio);

    gpio.Pin = BLU_RST_Pin;
    HAL_GPIO_Init(GPIOD, &gpio);

    /* DATA is an E104 UART activity indication only, not a reliable
     * connection flag.  Keep it diagnostic-only. */
    gpio.Pin = BLU_DATA_Pin;
    gpio.Mode = GPIO_MODE_INPUT;
    gpio.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(BLU_DATA_GPIO_Port, &gpio);
}

void P4_Bluetooth_Init(void)
{
#if P4_BLUETOOTH_ENABLE
    GPIO_InitTypeDef gpio = {0};
    RCC_PeriphCLKInitTypeDef pclk = {0};

    /* Task-book definition: IO1 high is transparent mode.  Do not send AT
     * commands and do not modify role/name/bonding/radio parameters here. */
    HAL_GPIO_WritePin(BLU_MODE_GPIO_Port, BLU_MODE_Pin, GPIO_PIN_SET);    /* IO1 */
    HAL_GPIO_WritePin(BLU_DISC_GPIO_Port, BLU_DISC_Pin, GPIO_PIN_RESET);  /* IO3 */
    HAL_GPIO_WritePin(BLU_RST_GPIO_Port, BLU_RST_Pin, GPIO_PIN_SET);      /* IO4 */

    /* IO0 wake sequence required by the supplied E104 task book. */
    HAL_GPIO_WritePin(BLU_WKP_GPIO_Port, BLU_WKP_Pin, GPIO_PIN_SET);
    HAL_Delay(2U);
    HAL_GPIO_WritePin(BLU_WKP_GPIO_Port, BLU_WKP_Pin, GPIO_PIN_RESET);
    HAL_Delay(200U);

    pclk.PeriphClockSelection = RCC_PERIPHCLK_USART2;
    pclk.Usart234578ClockSelection = RCC_USART234578CLKSOURCE_D2PCLK1;
    if (HAL_RCCEx_PeriphCLKConfig(&pclk) != HAL_OK)
    {
        return;
    }

    /* This project intentionally does not ship stm32h7xx_hal_uart.c.  Use
     * the USART2 peripheral directly so the Keil project stays self-contained. */
    __HAL_RCC_USART2_CLK_ENABLE();
    __HAL_RCC_GPIOA_CLK_ENABLE();
    gpio.Pin = GPIO_PIN_2 | GPIO_PIN_3;
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_PULLUP;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    gpio.Alternate = GPIO_AF7_USART2;
    HAL_GPIO_Init(GPIOA, &gpio);

    USART2->CR1 &= ~USART_CR1_UE;
    USART2->CR2 = 0U;
    USART2->CR3 = 0U;
    USART2->PRESC = 0U;
    USART2->BRR = HAL_RCC_GetPCLK1Freq() / P4_BLUETOOTH_BAUD;
    USART2->ICR = USART_ICR_ORECF | USART_ICR_NECF | USART_ICR_FECF;
    USART2->CR1 = USART_CR1_TE | USART_CR1_RE | USART_CR1_RXNEIE_RXFNEIE | USART_CR1_UE;

    HAL_NVIC_SetPriority(USART2_IRQn, 8U, 0U);
    HAL_NVIC_EnableIRQ(USART2_IRQn);
    g_ble_tx_head = 0U;
    g_ble_tx_tail = 0U;
    g_ble_rx_head = 0U;
    g_ble_rx_tail = 0U;
    g_ble_ready = 1U;

#endif
}

uint8_t P4_Bluetooth_IsReady(void)
{
    return g_ble_ready;
}

uint8_t P4_Bluetooth_Send(const uint8_t *data, uint16_t length)
{
#if P4_BLUETOOTH_ENABLE
    uint16_t i;
    uint16_t next;
    uint32_t primask;

    if ((!g_ble_ready) || (data == NULL) || (length == 0U)) return 0U;
    primask = __get_PRIMASK();
    __disable_irq();
    next = g_ble_tx_head;
    for (i = 0U; i < length; ++i)
    {
        next = ble_next(next);
        if (next == g_ble_tx_tail)
        {
            if (primask == 0U) __enable_irq();
            return 0U;
        }
    }
    for (i = 0U; i < length; ++i)
    {
        g_ble_tx_ring[g_ble_tx_head] = data[i];
        g_ble_tx_head = ble_next(g_ble_tx_head);
    }
    if (primask == 0U) __enable_irq();
    USART2->CR1 |= USART_CR1_TXEIE_TXFNFIE;
    return 1U;
#else
    (void)data; (void)length;
    return 0U;
#endif
}

void P4_Bluetooth_Task(void)
{
    /* TXE interrupt is armed by P4_Bluetooth_Send.  Kept as a task entry
     * point so main-loop ordering remains explicit and future DMA can slot in. */
}

uint16_t P4_Bluetooth_Read(uint8_t *data, uint16_t capacity)
{
#if P4_BLUETOOTH_ENABLE
    uint16_t count = 0U;
    if ((!g_ble_ready) || (data == NULL)) return 0U;
    while ((count < capacity) && (g_ble_rx_tail != g_ble_rx_head))
    {
        data[count++] = g_ble_rx_ring[g_ble_rx_tail];
        g_ble_rx_tail = ble_rx_next(g_ble_rx_tail);
    }
    USART2->ICR = USART_ICR_ORECF | USART_ICR_NECF | USART_ICR_FECF;
    return count;
#else
    (void)data; (void)capacity;
    return 0U;
#endif
}

void P4_Bluetooth_IRQHandler(void)
{
#if P4_BLUETOOTH_ENABLE
    if ((USART2->ISR & USART_ISR_RXNE_RXFNE) != 0U)
    {
        uint8_t byte = (uint8_t)(USART2->RDR & 0xFFU);
        uint16_t next = ble_rx_next(g_ble_rx_head);
        if (next != g_ble_rx_tail)
        {
            g_ble_rx_ring[g_ble_rx_head] = byte;
            g_ble_rx_head = next;
        }
    }
    if ((USART2->ISR & (USART_ISR_ORE | USART_ISR_NE | USART_ISR_FE)) != 0U)
    {
        USART2->ICR = USART_ICR_ORECF | USART_ICR_NECF | USART_ICR_FECF;
    }
    if (((USART2->ISR & USART_ISR_TXE_TXFNF) != 0U) &&
        ((USART2->CR1 & USART_CR1_TXEIE_TXFNFIE) != 0U))
    {
        if (g_ble_tx_tail != g_ble_tx_head)
        {
            USART2->TDR = g_ble_tx_ring[g_ble_tx_tail];
            g_ble_tx_tail = ble_next(g_ble_tx_tail);
        }
        else
        {
            USART2->CR1 &= ~USART_CR1_TXEIE_TXFNFIE;
        }
    }
#endif
}

void P4_SPI1_Init(void)
{
    RCC_PeriphCLKInitTypeDef pclk = {0};

    /* Run SPI1 from CKPER, and CKPER from the already-running 64-MHz HSI. */
    pclk.PeriphClockSelection = RCC_PERIPHCLK_CKPER | RCC_PERIPHCLK_SPI1;
    pclk.CkperClockSelection = RCC_CLKPSOURCE_HSI;
    pclk.Spi123ClockSelection = RCC_SPI123CLKSOURCE_CLKP;
    if (HAL_RCCEx_PeriphCLKConfig(&pclk) != HAL_OK)
    {
        Error_Handler();
    }

    hspi1.Instance = SPI1;
    hspi1.Init.Mode = SPI_MODE_MASTER;
    hspi1.Init.Direction = SPI_DIRECTION_2LINES;
    hspi1.Init.DataSize = SPI_DATASIZE_8BIT;
    hspi1.Init.CLKPolarity = SPI_POLARITY_LOW;
    hspi1.Init.CLKPhase = SPI_PHASE_1EDGE;
    hspi1.Init.NSS = SPI_NSS_SOFT;
    hspi1.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_8; /* 8 MHz */
    hspi1.Init.FirstBit = SPI_FIRSTBIT_MSB;
    hspi1.Init.TIMode = SPI_TIMODE_DISABLE;
    hspi1.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
    hspi1.Init.CRCPolynomial = 0U;
    hspi1.Init.NSSPMode = SPI_NSS_PULSE_DISABLE;
    hspi1.Init.NSSPolarity = SPI_NSS_POLARITY_LOW;
    hspi1.Init.FifoThreshold = SPI_FIFO_THRESHOLD_01DATA;
    hspi1.Init.TxCRCInitializationPattern = SPI_CRC_INITIALIZATION_ALL_ZERO_PATTERN;
    hspi1.Init.RxCRCInitializationPattern = SPI_CRC_INITIALIZATION_ALL_ZERO_PATTERN;
    hspi1.Init.MasterSSIdleness = SPI_MASTER_SS_IDLENESS_00CYCLE;
    hspi1.Init.MasterInterDataIdleness = SPI_MASTER_INTERDATA_IDLENESS_00CYCLE;
    hspi1.Init.MasterReceiverAutoSusp = SPI_MASTER_RX_AUTOSUSP_DISABLE;
    hspi1.Init.MasterKeepIOState = SPI_MASTER_KEEP_IO_STATE_DISABLE;
    hspi1.Init.IOSwap = SPI_IO_SWAP_DISABLE;

    if (HAL_SPI_Init(&hspi1) != HAL_OK)
    {
        Error_Handler();
    }
}

void P4_SPI2_Init(void)
{
    /* SPI1 and SPI2 share the CKPER/HSI kernel-clock selection made above. */
    hspi2.Instance = SPI2;
    hspi2.Init.Mode = SPI_MODE_MASTER;
    hspi2.Init.Direction = SPI_DIRECTION_2LINES_TXONLY;
    hspi2.Init.DataSize = SPI_DATASIZE_8BIT;
    hspi2.Init.CLKPolarity = SPI_POLARITY_LOW;
    hspi2.Init.CLKPhase = SPI_PHASE_1EDGE;
    hspi2.Init.NSS = SPI_NSS_SOFT;
    hspi2.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_8; /* 8 MHz from HSI/CKPER. */
    hspi2.Init.FirstBit = SPI_FIRSTBIT_MSB;
    hspi2.Init.TIMode = SPI_TIMODE_DISABLE;
    hspi2.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
    hspi2.Init.CRCPolynomial = 0U;
    hspi2.Init.NSSPMode = SPI_NSS_PULSE_DISABLE;
    hspi2.Init.NSSPolarity = SPI_NSS_POLARITY_LOW;
    hspi2.Init.FifoThreshold = SPI_FIFO_THRESHOLD_01DATA;
    hspi2.Init.TxCRCInitializationPattern = SPI_CRC_INITIALIZATION_ALL_ZERO_PATTERN;
    hspi2.Init.RxCRCInitializationPattern = SPI_CRC_INITIALIZATION_ALL_ZERO_PATTERN;
    hspi2.Init.MasterSSIdleness = SPI_MASTER_SS_IDLENESS_00CYCLE;
    hspi2.Init.MasterInterDataIdleness = SPI_MASTER_INTERDATA_IDLENESS_00CYCLE;
    hspi2.Init.MasterReceiverAutoSusp = SPI_MASTER_RX_AUTOSUSP_DISABLE;
    hspi2.Init.MasterKeepIOState = SPI_MASTER_KEEP_IO_STATE_DISABLE;
    hspi2.Init.IOSwap = SPI_IO_SWAP_DISABLE;

    if (HAL_SPI_Init(&hspi2) != HAL_OK)
    {
        Error_Handler();
    }
}

void P4_DAC1_Init(void)
{
    DAC_ChannelConfTypeDef config = {0};

    hdac1.Instance = DAC1;
    if (HAL_DAC_Init(&hdac1) != HAL_OK)
    {
        Error_Handler();
    }

    config.DAC_SampleAndHold = DAC_SAMPLEANDHOLD_DISABLE;
    config.DAC_Trigger = DAC_TRIGGER_NONE;
    config.DAC_OutputBuffer = DAC_OUTPUTBUFFER_ENABLE;
    config.DAC_ConnectOnChipPeripheral = DAC_CHIPCONNECT_EXTERNAL;
    config.DAC_UserTrimming = DAC_TRIMMING_FACTORY;

    if (HAL_DAC_ConfigChannel(&hdac1, &config, DAC_CHANNEL_1) != HAL_OK)
    {
        Error_Handler();
    }
}

void P4_TIM6_Init(void)
{
    TIM_MasterConfigTypeDef master = {0};

    htim6.Instance = TIM6;
    htim6.Init.Prescaler = 0U;
    htim6.Init.CounterMode = TIM_COUNTERMODE_UP;
    /* 64 MHz / 4000 = 16 kHz, 16 LUT points => 1-kHz excitation. */
    htim6.Init.Period = 3999U;
    htim6.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
    if (HAL_TIM_Base_Init(&htim6) != HAL_OK)
    {
        Error_Handler();
    }

    master.MasterOutputTrigger = TIM_TRGO_RESET;
    master.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
    if (HAL_TIMEx_MasterConfigSynchronization(&htim6, &master) != HAL_OK)
    {
        Error_Handler();
    }
}

void P4_DelayUs_Init(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0U;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

void P4_DelayUs(uint32_t us)
{
    uint32_t ticks_per_us = HAL_RCC_GetHCLKFreq() / 1000000U;
    uint32_t start = DWT->CYCCNT;
    uint32_t ticks = us * ticks_per_us;
    while ((uint32_t)(DWT->CYCCNT - start) < ticks) { }
}

void HAL_SPI_MspInit(SPI_HandleTypeDef *handle)
{
    GPIO_InitTypeDef gpio = {0};

    if (handle->Instance == SPI1)
    {
        __HAL_RCC_SPI1_CLK_ENABLE();
        __HAL_RCC_GPIOA_CLK_ENABLE();

        gpio.Pin = GPIO_PIN_5 | GPIO_PIN_6 | GPIO_PIN_7;
        gpio.Mode = GPIO_MODE_AF_PP;
        gpio.Pull = GPIO_NOPULL;
        gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
        gpio.Alternate = GPIO_AF5_SPI1;
        HAL_GPIO_Init(GPIOA, &gpio);
        return;
    }

    if (handle->Instance == SPI2)
    {
        /* Exact SPI2 pair recorded by watch_down_cpt.ioc. */
        __HAL_RCC_SPI2_CLK_ENABLE();
        __HAL_RCC_GPIOC_CLK_ENABLE();
        __HAL_RCC_GPIOD_CLK_ENABLE();

        gpio.Pin = GPIO_PIN_1;
        gpio.Mode = GPIO_MODE_AF_PP;
        gpio.Pull = GPIO_NOPULL;
        gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
        gpio.Alternate = GPIO_AF5_SPI2;
        HAL_GPIO_Init(GPIOC, &gpio);

        gpio.Pin = GPIO_PIN_3;
        HAL_GPIO_Init(GPIOD, &gpio);
    }
}

void HAL_DAC_MspInit(DAC_HandleTypeDef *handle)
{
    GPIO_InitTypeDef gpio = {0};

    if (handle->Instance != DAC1)
    {
        return;
    }

    __HAL_RCC_DAC12_CLK_ENABLE();
    __HAL_RCC_GPIOA_CLK_ENABLE();

    gpio.Pin = GPIO_PIN_4;
    gpio.Mode = GPIO_MODE_ANALOG;
    gpio.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(GPIOA, &gpio);
}

void HAL_TIM_Base_MspInit(TIM_HandleTypeDef *handle)
{
    if (handle->Instance != TIM6)
    {
        return;
    }

    __HAL_RCC_TIM6_CLK_ENABLE();
    HAL_NVIC_SetPriority(TIM6_DAC_IRQn, 7U, 0U);
    HAL_NVIC_EnableIRQ(TIM6_DAC_IRQn);
}
