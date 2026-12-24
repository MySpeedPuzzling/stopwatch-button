#pragma once

#include <Adafruit_NeoPixel.h>

#include "msp/LedPatterns.h"

// The WS2812B ring. This is the only class that talks to it, and it applies the brightness cap once more,
// so no code path can exceed it.
class LedRing {
public:
    LedRing();
    void begin();  // also switches all LEDs off
    void show(const msp::LedFrame& frame);

private:
    Adafruit_NeoPixel pixels_;
    msp::LedFrame shown_{};
};
