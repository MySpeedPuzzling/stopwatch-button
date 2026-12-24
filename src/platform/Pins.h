// Wiring of the prototype. Source of truth: HARDWARE.md.
#pragma once

#include <cstdint>

namespace pins {

constexpr uint8_t kDisplayScl = 19;
constexpr uint8_t kDisplaySda = 18;
constexpr uint8_t kBigButton = 4;
constexpr uint8_t kUpButton = 5;
constexpr uint8_t kDownButton = 6;
constexpr uint8_t kLedRing = 7;
constexpr uint8_t kBatteryAdc = 2;  // strapping pin: ADC input only
constexpr uint8_t kMaybeLed = 3;    // unverified green LED, used by the hardware test only

}  // namespace pins
