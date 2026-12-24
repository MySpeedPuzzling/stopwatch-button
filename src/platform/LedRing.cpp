#include "LedRing.h"

#include "Pins.h"

LedRing::LedRing() : pixels_(msp::kLedCount, pins::kLedRing, NEO_GRB + NEO_KHZ800) {}

void LedRing::begin() {
    pixels_.begin();
    pixels_.clear();
    pixels_.show();
}

void LedRing::show(const msp::LedFrame& frame) {
    if (frame == shown_) {
        return;
    }
    for (size_t i = 0; i < frame.size(); ++i) {
        const msp::Rgb c = msp::capBrightness(frame[i]);
        pixels_.setPixelColor(i, c.r, c.g, c.b);
    }
    pixels_.show();
    shown_ = frame;
}
