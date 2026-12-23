/* Includes */
#include "rgb_effect.h"
#include "rgb_led.h"

/* Declarations */
typedef struct
{
    uint8_t brightness;
    uint8_t speed;
    uint8_t color;
} RGB_EFFECT_SETTINGS_T;

/* Definitions */
#define RGB_EFFECT_DEFAULT_LED_COUNT   8u
#define RGB_EFFECT_LED_ORDER           RGB_ORDER_GRB
#define RGB_EFFECT_STEPS_PER_CYCLE     64u
#define RGB_EFFECT_DEFAULT_BRIGHTNESS  3u
#define RGB_EFFECT_DEFAULT_SPEED       2u

static const uint8_t s_au8Brightness[] = {0u, 32u, 64u, 128u, 192u, 255u};
static const uint8_t s_au8StepMs[] = {40u, 32u, 24u, 16u, 10u};
static const uint8_t s_au8Palette[RGB_EFFECT_COLOR_COUNT][3] =
{
    {255u,   0u,   0u},
    {255u,  80u,   0u},
    {255u, 220u,   0u},
    {  0u, 255u,   0u},
    {  0u, 255u, 255u},
    {  0u,   0u, 255u},
    {128u,   0u, 255u},
    {255u,   0u, 160u}
};

/* One cycle of a raised cosine at 16 equally spaced points. */
static const uint8_t s_au8Wave[] =
{
    0u, 10u, 37u, 79u, 128u, 176u, 218u, 245u,
    255u, 245u, 218u, 176u, 128u, 79u, 37u, 10u, 0u
};

static RGB_EFFECT_SETTINGS_T s_asSettings[RGB_EFFECT_COUNT];
static RGB_EFFECT_T s_eEffect;
static uint8_t s_au8Pixels[RGB_MAX_LED_COUNT][3];
static uint8_t s_u8LedCount;
static uint8_t s_u8ShownCount;
static uint8_t s_u8FrameDue;
static uint32_t s_u32Step;
static uint32_t s_u32StepTimeMs;

/* Functions */
static uint8_t RGB_EffectScale(uint8_t value, uint8_t level)
{
    return (uint8_t)(((uint16_t)value * level + 127u) / 255u);
}

static uint8_t RGB_EffectWave(uint8_t phase)
{
    uint8_t index = (uint8_t)(phase >> 4);
    uint8_t fraction = (uint8_t)(phase & 15u);

    return (uint8_t)((s_au8Wave[index] * (16u - fraction) +
                      s_au8Wave[index + 1u] * fraction) / 16u);
}

static void RGB_EffectWheel(uint8_t phase, uint8_t *pixel)
{
    uint8_t index = (uint8_t)(phase >> 5);
    uint8_t next = (uint8_t)((index + 1u) % RGB_EFFECT_COLOR_COUNT);
    uint8_t fraction = (uint8_t)(phase & 31u);
    uint8_t channel;

    for (channel = 0u; channel < 3u; channel++)
    {
        pixel[channel] = (uint8_t)((s_au8Palette[index][channel] * (32u - fraction) +
                                   s_au8Palette[next][channel] * fraction) / 32u);
    }
}

static uint8_t RGB_EffectIsTriggered(void)
{
    return (uint8_t)((s_eEffect == RGB_EFFECT_REACTIVE) || (s_eEffect == RGB_EFFECT_RIPPLE));
}

static void RGB_EffectRestart(uint32_t now_ms)
{
    s_u32Step = 0u;
    s_u32StepTimeMs = now_ms;
    s_u8FrameDue = 1u;
}

static void RGB_EffectAdvance(uint32_t now_ms)
{
    uint32_t step_ms = s_au8StepMs[s_asSettings[s_eEffect].speed];
    uint32_t steps = (now_ms - s_u32StepTimeMs) / step_ms;

    if ((steps == 0u) || ((RGB_EffectIsTriggered() != 0u) && (s_u32Step == RGB_EFFECT_STEPS_PER_CYCLE)))
    {
        return;
    }

    if ((RGB_EffectIsTriggered() != 0u) && (steps >= RGB_EFFECT_STEPS_PER_CYCLE - s_u32Step))
    {
        s_u32Step = RGB_EFFECT_STEPS_PER_CYCLE;
    }
    else
    {
        s_u32Step += steps;
    }
    s_u32StepTimeMs += steps * step_ms;
    s_u8FrameDue = 1u;
}

static uint8_t RGB_EffectAdjustLevel(uint8_t level, uint8_t limit, int8_t change)
{
    int16_t adjusted = (int16_t)level + change;

    if (adjusted < 0)
    {
        return 0u;
    }
    return (adjusted > limit) ? limit : (uint8_t)adjusted;
}

static uint8_t RGB_EffectDistance(uint8_t a, uint8_t b)
{
    return (a > b) ? (uint8_t)(a - b) : (uint8_t)(b - a);
}

static uint8_t RGB_EffectRainDrop(uint8_t index, uint8_t phase)
{
    static const uint8_t levels[] = {255u, 144u, 56u};
    int16_t trail = (int16_t)(((s_u8LedCount + 3u) * phase) / 256u) - index;

    return ((trail >= 0) && (trail < 3)) ? levels[trail] : 0u;
}

static uint8_t RGB_EffectStarIndex(uint32_t event)
{
    /* Seed each spark by its event number so skipped frames preserve its position. */
    return (uint8_t)(((event * 2654435761u) >> 16) % s_u8LedCount);
}

static uint8_t RGB_EffectLevel(uint8_t index, uint8_t phase)
{
    uint8_t distance;
    uint8_t position;
    uint8_t level;
    uint8_t other;
    uint32_t event;

    switch (s_eEffect)
    {
        case RGB_EFFECT_REACTIVE:
            return (s_u32Step < RGB_EFFECT_STEPS_PER_CYCLE) ? (uint8_t)(255u - phase) : 0u;

        case RGB_EFFECT_SINEWAVE:
            position = (uint8_t)((uint16_t)index * 256u / s_u8LedCount);
            return RGB_EffectWave((uint8_t)(position - phase));

        case RGB_EFFECT_BREATHING:
            return RGB_EffectWave(phase);

        case RGB_EFFECT_RAINING:
            level = RGB_EffectRainDrop(index, phase);
            other = RGB_EffectRainDrop(index, (uint8_t)(phase + 112u));
            return (level > other) ? level : other;

        case RGB_EFFECT_RIPPLE:
            if (s_u32Step == RGB_EFFECT_STEPS_PER_CYCLE)
            {
                return 0u;
            }
            distance = RGB_EffectDistance((uint8_t)(2u * index + 1u), s_u8LedCount);
            position = (uint8_t)(((s_u8LedCount + 3u) * phase) / 256u);
            distance = RGB_EffectDistance(distance, position);
            return (distance < 3u) ? (uint8_t)(255u - 85u * distance) : 0u;

        case RGB_EFFECT_TWINKLE:
            event = s_u32Step / 8u;
            level = (uint8_t)(255u - (phase & 31u) * 6u);
            if (index == RGB_EffectStarIndex(event))
            {
                return level;
            }
            if ((event != 0u) && (index == RGB_EffectStarIndex(event - 1u)))
            {
                return (uint8_t)((31u - (phase & 31u)) * 3u);
            }
            return 0u;

        case RGB_EFFECT_SNAKE:
            position = (uint8_t)(((uint16_t)phase * s_u8LedCount) / 256u);
            distance = (uint8_t)((position + s_u8LedCount - index) % s_u8LedCount);
            return (distance < 3u) ? (uint8_t)(255u - 88u * distance) : 0u;

        default:
            return 255u;
    }
}

static void RGB_EffectRender(uint8_t count)
{
    uint8_t phase = (uint8_t)(s_u32Step * (256u / RGB_EFFECT_STEPS_PER_CYCLE));
    uint8_t color = s_asSettings[s_eEffect].color;
    uint8_t index;
    uint8_t channel;
    uint8_t level;
    uint8_t hue;

    for (index = 0u; index < s_u8LedCount; index++)
    {
        if ((s_eEffect == RGB_EFFECT_RAINBOW) || (s_eEffect == RGB_EFFECT_COLOR_CYCLE))
        {
            hue = (uint8_t)(phase + color * (256u / RGB_EFFECT_COLOR_COUNT));
            if (s_eEffect == RGB_EFFECT_RAINBOW)
            {
                hue = (uint8_t)(hue - (uint16_t)index * 256u / s_u8LedCount);
            }
            RGB_EffectWheel(hue, s_au8Pixels[index]);
        }
        else
        {
            level = RGB_EffectLevel(index, phase);
            for (channel = 0u; channel < 3u; channel++)
            {
                s_au8Pixels[index][channel] = RGB_EffectScale(s_au8Palette[color][channel], level);
            }
        }
    }

    /* Cascaded LEDs beyond the new count keep their last color until cleared. */
    for (; index < count; index++)
    {
        s_au8Pixels[index][0] = 0u;
        s_au8Pixels[index][1] = 0u;
        s_au8Pixels[index][2] = 0u;
    }
}

void RGB_EffectInit(void)
{
    uint8_t index;

    for (index = 0u; index < RGB_EFFECT_COUNT; index++)
    {
        s_asSettings[index].brightness = RGB_EFFECT_DEFAULT_BRIGHTNESS;
        s_asSettings[index].speed = RGB_EFFECT_DEFAULT_SPEED;
        s_asSettings[index].color = 0u;
    }
    s_eEffect = RGB_EFFECT_RAINBOW;
    s_u8LedCount = RGB_EFFECT_DEFAULT_LED_COUNT;
    /* Clear any LEDs still lit through an MCU-only reset. */
    s_u8ShownCount = RGB_MAX_LED_COUNT;
    RGB_EffectRestart(0u);
}

void RGB_EffectSelect(RGB_EFFECT_T effect, uint32_t now_ms)
{
    if ((unsigned int)effect < RGB_EFFECT_COUNT)
    {
        s_eEffect = effect;
        RGB_EffectRestart(now_ms);
    }
}

uint8_t RGB_EffectTrigger(uint32_t now_ms)
{
    if (RGB_EffectIsTriggered() != 0u)
    {
        RGB_EffectRestart(now_ms);
        return 1u;
    }
    return 0u;
}

void RGB_EffectAdjustBrightness(int8_t change)
{
    RGB_EFFECT_SETTINGS_T *settings = &s_asSettings[s_eEffect];

    settings->brightness = RGB_EffectAdjustLevel(settings->brightness, sizeof(s_au8Brightness) - 1u, change);
    s_u8FrameDue = 1u;
}

void RGB_EffectAdjustSpeed(int8_t change, uint32_t now_ms)
{
    RGB_EFFECT_SETTINGS_T *settings = &s_asSettings[s_eEffect];
    uint8_t speed = RGB_EffectAdjustLevel(settings->speed, sizeof(s_au8StepMs) - 1u, change);

    if (speed != settings->speed)
    {
        RGB_EffectAdvance(now_ms);
        settings->speed = speed;
        s_u32StepTimeMs = now_ms;
    }
}

void RGB_EffectNextColor(void)
{
    RGB_EFFECT_SETTINGS_T *settings = &s_asSettings[s_eEffect];

    settings->color = (uint8_t)((settings->color + 1u) % RGB_EFFECT_COLOR_COUNT);
    s_u8FrameDue = 1u;
}

uint8_t RGB_EffectSetLedCount(uint8_t count)
{
    if ((count < 1u) || (count > RGB_MAX_LED_COUNT))
    {
        return 0u;
    }
    s_u8LedCount = count;
    s_u8FrameDue = 1u;
    return 1u;
}

RGB_EFFECT_STATUS_T RGB_EffectGetStatus(void)
{
    const RGB_EFFECT_SETTINGS_T *settings = &s_asSettings[s_eEffect];
    RGB_EFFECT_STATUS_T status;

    status.effect = s_eEffect;
    status.brightness = s_au8Brightness[settings->brightness];
    status.speed_level = (uint8_t)(settings->speed + 1u);
    status.speed_levels = (uint8_t)sizeof(s_au8StepMs);
    status.color = settings->color;
    status.led_count = s_u8LedCount;
    return status;
}

void RGB_EffectProcess(uint32_t now_ms)
{
    uint8_t count;

    RGB_EffectAdvance(now_ms);
    if ((s_u8FrameDue == 0u) || (RGB_LED_IsBusy() != 0u))
    {
        return;
    }

    count = (s_u8LedCount > s_u8ShownCount) ? s_u8LedCount : s_u8ShownCount;
    RGB_EffectRender(count);
    if (RGB_LED_Show(s_au8Pixels, count, RGB_EFFECT_LED_ORDER,
                     s_au8Brightness[s_asSettings[s_eEffect].brightness]) != 0u)
    {
        s_u8ShownCount = s_u8LedCount;
        s_u8FrameDue = 0u;
    }
}
