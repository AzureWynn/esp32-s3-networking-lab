#include "LedController.h"
#include <Arduino.h>
#include "../core/app_config.h"
#include "../core/ConsoleUtil.h"

static const uint32_t kPalette[] = {
    0xFF0000, 0x00FF00, 0x0000FF, 0x00FFFF, 0xFF00FF, 0xFFFF00, 0xFFFFFF
};
static const int kPaletteCount = sizeof(kPalette) / sizeof(kPalette[0]);

LedController::LedController(ILedDriver* driver, IConsole* console)
    : ctx_(*driver), console_(console), state_(&breath_), lastActive_(&breath_),
      enabled_(true), cycling_(false), paletteIndex_(0), lastUpdate_(0)
{
    EventBus::instance().subscribe(this);
}

void LedController::init()
{
    ctx_.driver.init();
    ctx_.driver.setBrightness(ctx_.bright);
}

void LedController::setState(LedState* s)
{
    if (s) state_ = s;
}

void LedController::cycle()
{
    if (state_ == &breath_) {
        paletteIndex_++;
        uint32_t c = kPalette[paletteIndex_ % kPaletteCount];
        ctx_.r = (c >> 16) & 0xff;
        ctx_.g = (c >> 8) & 0xff;
        ctx_.b = c & 0xff;
        cycling_ = true;
        setState(&solid_);
        if (console_) console_->println("Touch: solid (cycle)");
    } else {
        setState(&breath_);
        cycling_ = false;
        if (console_) console_->println("Touch: breath");
    }
}

void LedController::update()
{
    std::lock_guard<std::recursive_mutex> lk(mux_);
    unsigned long now = millis();
    if (now - lastUpdate_ < APP_LED_UPDATE_MS) return;
    lastUpdate_ = now;
    if (state_) state_->update(ctx_);
}

void LedController::onLedEvent(const LedEvent& e)
{
    std::lock_guard<std::recursive_mutex> lk(mux_);
    switch (e.sub) {
    case LedEvent::On:
        enabled_ = true;
        if (state_ == &off_) setState(lastActive_);
        break;
    case LedEvent::Off:
        enabled_ = false;
        if (state_ != &off_) {
            lastActive_ = state_;
            setState(&off_);
        }
        break;
    case LedEvent::BreathOn:
        enabled_ = true;
        setState(&breath_);
        break;
    case LedEvent::BreathOff:
        enabled_ = true;
        setState(&solid_);
        break;
    case LedEvent::Color:
        ctx_.r = (e.value >> 16) & 0xff;
        ctx_.g = (e.value >> 8) & 0xff;
        ctx_.b = e.value & 0xff;
        enabled_ = true;
        cycling_ = false;
        setState(&solid_);
        if (console_) console_->println("Color set");
        break;
    case LedEvent::Bright:
        if (e.value <= 100) {
            ctx_.bright = e.value;
            ctx_.driver.setBrightness(ctx_.bright);
        }
        break;
    case LedEvent::Speed:
        if (e.value >= 1 && e.value <= 10) ctx_.speed = e.value;
        break;
    case LedEvent::Touch:
        cycle();
        break;
    case LedEvent::Query:
        if (console_) {
            consolePrintf(*console_, "LED: %s, mode=%s, bright=%u%%, speed=%u\n",
                          enabled_ ? "on" : "off", stateName(),
                          (unsigned int)ctx_.bright, (unsigned int)ctx_.speed);
        }
        break;
    }
}

const char* LedController::stateName() const
{
    std::lock_guard<std::recursive_mutex> lk(mux_);
    return state_ ? state_->name() : "none";
}

bool LedController::enabled() const
{
    std::lock_guard<std::recursive_mutex> lk(mux_);
    return enabled_;
}

const char* LedController::mode() const
{
    std::lock_guard<std::recursive_mutex> lk(mux_);
    return enabled_ ? stateName() : "off";
}

uint32_t LedController::color() const
{
    std::lock_guard<std::recursive_mutex> lk(mux_);
    return ((uint32_t)ctx_.r << 16) | ((uint32_t)ctx_.g << 8) | ctx_.b;
}

uint8_t LedController::bright() const
{
    std::lock_guard<std::recursive_mutex> lk(mux_);
    return ctx_.bright;
}

uint8_t LedController::speed() const
{
    std::lock_guard<std::recursive_mutex> lk(mux_);
    return ctx_.speed;
}
