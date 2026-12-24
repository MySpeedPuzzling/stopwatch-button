#pragma once

#include <array>

#include "msp/Ports.h"

// Random numbers for result ids. The hardware generator is only truly random while the radio is on, and
// ours is mostly off. So begin() collects real entropy once at boot (from ADC noise), and next() mixes it
// into every value.
class EspRandom : public msp::IRandom {
public:
    void begin();  // call before the ADC or Wi-Fi is used
    uint32_t next() override;

private:
    std::array<uint32_t, 4> state_{1, 2, 3, 4};
};
