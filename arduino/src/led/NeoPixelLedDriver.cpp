#include "NeoPixelLedDriver.h"
#include <Adafruit_NeoPixel.h>

struct NeoPixelLedDriver::Impl {
    Adafruit_NeoPixel strip;
    Impl(uint16_t n, uint8_t pin) : strip(n, pin, NEO_GRB + NEO_KHZ800) {}
};

NeoPixelLedDriver::NeoPixelLedDriver(uint16_t pixels, uint8_t pin)
    : p_(new Impl(pixels, pin)) {}

NeoPixelLedDriver::~NeoPixelLedDriver()
{
    delete p_;
}

void NeoPixelLedDriver::init()
{
    p_->strip.begin();
    p_->strip.setBrightness(255);
    p_->strip.clear();
    p_->strip.show();
}

void NeoPixelLedDriver::setColor(uint8_t r, uint8_t g, uint8_t b)
{
    p_->strip.setPixelColor(0, p_->strip.Color(r, g, b));
}

void NeoPixelLedDriver::setBrightness(uint8_t pct)
{
    p_->strip.setBrightness((uint8_t)(255u * pct / 100u));
}

void NeoPixelLedDriver::clear()
{
    p_->strip.clear();
}

void NeoPixelLedDriver::show()
{
    p_->strip.show();
}
