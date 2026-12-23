#ifndef RGB_EFFECT_H
#define RGB_EFFECT_H

/* Includes */
#include <stdint.h>

/* Definitions */
typedef enum
{
    RGB_EFFECT_RAINBOW = 0,
    RGB_EFFECT_REACTIVE,
    RGB_EFFECT_SINEWAVE,
    RGB_EFFECT_BREATHING,
    RGB_EFFECT_COLOR_CYCLE,
    RGB_EFFECT_RAINING,
    RGB_EFFECT_RIPPLE,
    RGB_EFFECT_TWINKLE,
    RGB_EFFECT_SNAKE,
    RGB_EFFECT_COUNT
} RGB_EFFECT_T;

#define RGB_EFFECT_COLOR_COUNT    8u

typedef struct
{
    RGB_EFFECT_T effect;
    uint8_t brightness;
    uint8_t speed_level;
    uint8_t speed_levels;
    uint8_t color;
    uint8_t led_count;
} RGB_EFFECT_STATUS_T;

/* Functions */
void RGB_EffectInit(void);
void RGB_EffectSelect(RGB_EFFECT_T effect, uint32_t now_ms);
uint8_t RGB_EffectTrigger(uint32_t now_ms);
void RGB_EffectAdjustBrightness(int8_t change);
void RGB_EffectAdjustSpeed(int8_t change, uint32_t now_ms);
void RGB_EffectNextColor(void);
uint8_t RGB_EffectSetLedCount(uint8_t count);
RGB_EFFECT_STATUS_T RGB_EffectGetStatus(void);
void RGB_EffectProcess(uint32_t now_ms);

#endif
