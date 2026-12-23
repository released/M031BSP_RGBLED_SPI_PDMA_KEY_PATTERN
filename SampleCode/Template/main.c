/******************************************************************************
 * @file     main.c
 * @brief    M032TD2AE UART key control for SPI0 and PDMA RGB LED patterns.
 ******************************************************************************/

/* Includes */
#include <stdarg.h>
#include <stdio.h>
#include "NuMicro.h"
#include "rgb_effect.h"
#include "rgb_led.h"

/* Declarations */
static volatile uint32_t s_u32NowMs;
static volatile uint8_t s_u8RxWrite;
static volatile uint8_t s_u8RxRead;
static volatile uint8_t s_u8RxLost;
static uint8_t s_u8CountEntry;
static uint8_t s_u8RequestedCount;
static uint8_t s_u8LogOffset;
static uint8_t s_u8ResetPending;
static uint32_t s_u32ResetTimeMs;

/* Definitions */
#define UART_RX_QUEUE_SIZE       64u
#define UART_RX_QUEUE_MASK       (UART_RX_QUEUE_SIZE - 1u)
#define UART_RX_PROCESS_LIMIT    16u
#define UART_LED_COUNT_INVALID   (RGB_MAX_LED_COUNT + 1u)
#define UART_LOG_SIZE            96u
#define UART_RESET_LOG_WAIT_MS   20u

static volatile uint8_t s_au8RxQueue[UART_RX_QUEUE_SIZE];
static char s_acLog[UART_LOG_SIZE];
static const char *const s_apcPatternNames[RGB_EFFECT_COUNT] =
{
    "Rainbow", "Reactive", "Sinewave", "Breathing", "Color Cycle",
    "Raining", "Ripple", "Twinkle", "Snake"
};
static const char *const s_apcColorNames[RGB_EFFECT_COLOR_COUNT] =
{
    "Red", "Orange", "Yellow", "Green", "Cyan", "Blue", "Purple", "Pink"
};

/* Functions */
static void SYS_Init(void)
{
    CLK_EnableXtalRC(CLK_PWRCTL_HIRCEN_Msk);
    CLK_WaitClockReady(CLK_STATUS_HIRCSTB_Msk);
    CLK_SetHCLK(CLK_CLKSEL0_HCLKSEL_HIRC, CLK_CLKDIV0_HCLK(1));

    CLK_EnableModuleClock(UART0_MODULE);
    CLK_EnableModuleClock(TMR0_MODULE);
    CLK_SetModuleClock(UART0_MODULE, CLK_CLKSEL1_UART0SEL_HIRC, CLK_CLKDIV0_UART0(1));
    CLK_SetModuleClock(TMR0_MODULE, CLK_CLKSEL1_TMR0SEL_PCLK0, MODULE_NoMsk);

    /* PB.12 = UART0_RXD and PB.13 = UART0_TXD. */
    SYS->GPB_MFPH = (SYS->GPB_MFPH & ~(SYS_GPB_MFPH_PB12MFP_Msk | SYS_GPB_MFPH_PB13MFP_Msk)) |
                    SYS_GPB_MFPH_PB12MFP_UART0_RXD | SYS_GPB_MFPH_PB13MFP_UART0_TXD;
    SystemCoreClockUpdate();
}

void TMR0_IRQHandler(void)
{
    TIMER_ClearIntFlag(TIMER0);
    s_u32NowMs++;
}

void PDMA_IRQHandler(void)
{
    RGB_LED_PdmaIrqHandler();
}

void UART02_IRQHandler(void)
{
    uint8_t key;
    uint8_t next;

    while (UART_GET_RX_EMPTY(UART0) == 0u)
    {
        key = (uint8_t)UART_READ(UART0);
        next = (uint8_t)((s_u8RxWrite + 1u) & UART_RX_QUEUE_MASK);
        if (next == s_u8RxRead)
        {
            s_u8RxLost = 1u;
            continue;
        }
        s_au8RxQueue[s_u8RxWrite] = key;
        s_u8RxWrite = next;
    }

    if ((UART0->FIFOSTS & (UART_FIFOSTS_BIF_Msk | UART_FIFOSTS_FEF_Msk |
                           UART_FIFOSTS_PEF_Msk | UART_FIFOSTS_RXOVIF_Msk)) != 0u)
    {
        UART_ClearIntFlag(UART0, UART_INTSTS_RLSINT_Msk | UART_INTSTS_BUFERRINT_Msk);
        s_u8RxLost = 1u;
    }
}

static void UARTx_Log(const char *format, ...)
{
    va_list args;

    va_start(args, format);
    (void)vsnprintf(s_acLog, sizeof(s_acLog), format, args);
    va_end(args);
}

static uint8_t UARTx_FlushLog(void)
{
    while (s_acLog[s_u8LogOffset] != '\0')
    {
        if (UART_IS_TX_FULL(UART0) != 0u)
        {
            return 0u;
        }
        UART_WRITE(UART0, (uint8_t)s_acLog[s_u8LogOffset]);
        s_u8LogOffset++;
    }
    s_u8LogOffset = 0u;
    s_acLog[0] = '\0';
    return 1u;
}

static void UARTx_LogPattern(void)
{
    RGB_EFFECT_STATUS_T status = RGB_EffectGetStatus();

    UARTx_Log("Pattern %u %s | Brightness %u/255 | Speed %u/%u | Color %s | LEDs %u\r\n",
             (unsigned int)status.effect + 1u, s_apcPatternNames[status.effect],
             (unsigned int)status.brightness, (unsigned int)status.speed_level,
             (unsigned int)status.speed_levels, s_apcColorNames[status.color],
             (unsigned int)status.led_count);
}

static void UARTx_LEDCountKey(uint8_t key)
{
    RGB_EFFECT_STATUS_T status;
    uint16_t value;

    if ((key == '\r') || (key == '\n'))
    {
        s_u8CountEntry = 0u;
        if (RGB_EffectSetLedCount(s_u8RequestedCount) != 0u)
        {
            UARTx_Log("LED count: %u\r\n", (unsigned int)s_u8RequestedCount);
        }
        else
        {
            status = RGB_EffectGetStatus();
            UARTx_Log("Invalid LED count (1-%u). Still %u.\r\n",
                     (unsigned int)RGB_MAX_LED_COUNT, (unsigned int)status.led_count);
        }
    }
    else if (key == 0x1Bu)
    {
        s_u8CountEntry = 0u;
        status = RGB_EffectGetStatus();
        UARTx_Log("LED count canceled. Still %u.\r\n", (unsigned int)status.led_count);
    }
    else if ((key >= '0') && (key <= '9'))
    {
        value = (uint16_t)(s_u8RequestedCount * 10u + (key - '0'));
        s_u8RequestedCount = (value <= RGB_MAX_LED_COUNT) ? (uint8_t)value : UART_LED_COUNT_INVALID;
    }
    else
    {
        s_u8RequestedCount = UART_LED_COUNT_INVALID;
    }
}

static void UARTx_Key(uint8_t key)
{
    RGB_EFFECT_STATUS_T status;
    uint32_t now_ms = s_u32NowMs;

    if ((key == 'N') || (key == 'n'))
    {
        s_u8CountEntry = 1u;
        s_u8RequestedCount = 0u;
        UARTx_Log("LED count (1-%u), Enter apply, Esc cancel.\r\n", (unsigned int)RGB_MAX_LED_COUNT);
    }
    else if (s_u8CountEntry != 0u)
    {
        UARTx_LEDCountKey(key);
    }
    else if ((key >= '1') && (key <= '9'))
    {
        RGB_EffectSelect((RGB_EFFECT_T)(key - '1'), now_ms);
        UARTx_LogPattern();
    }
    else
    {
        switch (key)
        {
            case '+':
            case '-':
                RGB_EffectAdjustBrightness((key == '+') ? 1 : -1);
                status = RGB_EffectGetStatus();
                UARTx_Log("Brightness: %u/255\r\n", (unsigned int)status.brightness);
                break;
            case 'F':
            case 'f':
            case 'S':
            case 's':
                RGB_EffectAdjustSpeed(((key == 'F') || (key == 'f')) ? 1 : -1, now_ms);
                status = RGB_EffectGetStatus();
                UARTx_Log("Speed: %u/%u\r\n", (unsigned int)status.speed_level,
                         (unsigned int)status.speed_levels);
                break;
            case 'C':
            case 'c':
                RGB_EffectNextColor();
                status = RGB_EffectGetStatus();
                UARTx_Log("Color: %s\r\n", s_apcColorNames[status.color]);
                break;
            case ' ':
                if (RGB_EffectTrigger(now_ms) != 0u)
                {
                    status = RGB_EffectGetStatus();
                    UARTx_Log("Triggered: %s\r\n", s_apcPatternNames[status.effect]);
                }
                else
                {
                    UARTx_Log("Space triggers Reactive (2) or Ripple (7).\r\n");
                }
                break;
            case 'Z':
            case 'z':
                UARTx_Log("Reset requested.\r\n");
                s_u32ResetTimeMs = now_ms;
                s_u8ResetPending = 1u;
                break;
            default:
                if ((key >= 0x21u) && (key <= 0x7Eu))
                {
                    UARTx_Log("Unknown key: %c\r\n", (int)key);
                }
                break;
        }
    }
}

static void UARTx_Process(void)
{
    uint8_t read;
    uint8_t key;
    uint8_t remaining = UART_RX_PROCESS_LIMIT;
    uint8_t log_sent = UARTx_FlushLog();
    uint32_t primask;

    if (s_u8ResetPending != 0u)
    {
        /* Give the terminal the reset acknowledgement before resetting the UART. */
        if (((log_sent != 0u) && (UART_IS_TX_EMPTY(UART0) != 0u)) ||
            ((s_u32NowMs - s_u32ResetTimeMs) >= UART_RESET_LOG_WAIT_MS))
        {
            s_u8ResetPending = 0u;
            SYS_UnlockReg();
            SYS_ResetChip();
        }
        return;
    }

    /* Leave the next key queued until its response can use the log buffer. */
    while ((s_acLog[0] == '\0') && (remaining != 0u) &&
           ((s_u8RxRead != s_u8RxWrite) || (s_u8RxLost != 0u)))
    {
        primask = __get_PRIMASK();
        __disable_irq();
        if (s_u8RxLost != 0u)
        {
            /* A truncated count entry must never be committed as another count. */
            s_u8RxRead = s_u8RxWrite;
            s_u8RxLost = 0u;
            s_u8CountEntry = 0u;
            __set_PRIMASK(primask);
            UARTx_Log("UART input lost. Pending keys cleared.\r\n");
            break;
        }
        read = s_u8RxRead;
        key = s_au8RxQueue[read];
        s_u8RxRead = (uint8_t)((read + 1u) & UART_RX_QUEUE_MASK);
        __set_PRIMASK(primask);
        UARTx_Key(key);
        remaining--;
    }
}

int32_t main(void)
{
    SYS_UnlockReg();
    SYS_Init();
    UART_Open(UART0, 115200u);
    RGB_LED_Init();
    RGB_EffectInit();

    TIMER_Open(TIMER0, TIMER_PERIODIC_MODE, 1000u);
    TIMER_EnableInt(TIMER0);
    NVIC_EnableIRQ(TMR0_IRQn);
    TIMER_Start(TIMER0);

    UART_EnableInt(UART0, UART_INTEN_RDAIEN_Msk);
    NVIC_EnableIRQ(UART02_IRQn);
    SYS_LockReg();

    printf("M032 RGB LED: 1-9 pattern, +/- brightness, F/S speed, C color\n"
           "Space trigger, N<1-%u> + Enter LED count, Z reset\n", (unsigned int)RGB_MAX_LED_COUNT);
    UARTx_LogPattern();
    while (1)
    {
        UARTx_Process();
        RGB_EffectProcess(s_u32NowMs);
    }
}
