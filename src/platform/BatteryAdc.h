#pragma once

#include <Arduino.h>

#include "Pins.h"

namespace battery_adc {

struct Reading {
    uint32_t pinMv;      // at GPIO2
    uint32_t batteryMv;  // before the 100k/100k divider
};

inline Reading read() {
    constexpr int kSamples = 16;
    uint32_t sum = 0;
    for (int i = 0; i < kSamples; ++i) {
        sum += analogReadMilliVolts(pins::kBatteryAdc);
    }
    const uint32_t pinMv = sum / kSamples;
    return {pinMv, pinMv * 2};
}

}  // namespace battery_adc
