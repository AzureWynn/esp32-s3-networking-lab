#include "LedState.h"
#include <math.h>
#include "../core/app_config.h"

LedContext::LedContext(ILedDriver& d)
    : driver(d), bright(100), speed(3), hue(0), step(0), r(255), g(0), b(0) {}

void hsv2rgb(uint32_t h, uint32_t s, uint32_t v, uint8_t* r, uint8_t* g, uint8_t* b)
{
    h %= 360;
    uint32_t rgb_max = v * 2.55f;
    uint32_t rgb_min = rgb_max * (100 - s) / 100.0f;
    uint32_t i = h / 60;
    uint32_t diff = h % 60;
    uint32_t adj = (rgb_max - rgb_min) * diff / 60;
    switch (i) {
    case 0: *r = rgb_max; *g = rgb_min + adj; *b = rgb_min; break;
    case 1: *r = rgb_max - adj; *g = rgb_max; *b = rgb_min; break;
    case 2: *r = rgb_min; *g = rgb_max; *b = rgb_min + adj; break;
    case 3: *r = rgb_min; *g = rgb_max - adj; *b = rgb_max; break;
    case 4: *r = rgb_min + adj; *g = rgb_min; *b = rgb_max; break;
    default: *r = rgb_max; *g = rgb_min; *b = rgb_max - adj; break;
    }
}

const char* BreathState::name() const { return "breath"; }

void BreathState::update(LedContext& ctx)
{
    float breath = (1.0f + sinf(ctx.step * APP_BREATH_FACTOR)) / 2.0f;
    uint32_t v = 5 + (uint32_t)(breath * 95.0f * ctx.bright / 100.0f);
    uint8_t r, g, b;
    hsv2rgb(ctx.hue, 100, v, &r, &g, &b);
    ctx.driver.setColor(r, g, b);
    ctx.driver.show();
    ctx.step++;
    if (ctx.step % 2 == 0) ctx.hue = (ctx.hue + ctx.speed) % 360;
}

const char* SolidState::name() const { return "solid"; }

void SolidState::update(LedContext& ctx)
{
    uint8_t r = ctx.r * ctx.bright / 100;
    uint8_t g = ctx.g * ctx.bright / 100;
    uint8_t b = ctx.b * ctx.bright / 100;
    ctx.driver.setColor(r, g, b);
    ctx.driver.show();
}

const char* OffState::name() const { return "off"; }

void OffState::update(LedContext& ctx)
{
    ctx.driver.clear();
    ctx.driver.show();
}
