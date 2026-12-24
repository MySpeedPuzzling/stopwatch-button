#pragma once

#include <cstdint>

#include "msp/Ports.h"

namespace msp {

constexpr uint8_t kMaxLedLevel = 5;

struct Settings {
    uint8_t ledLevel = 3;  // 0 = ring off, 5 = the hard brightness cap (see LedPatterns.h)
    bool countdown = false;
    bool tenths = false;

    bool operator==(const Settings& o) const {
        return ledLevel == o.ledLevel && countdown == o.countdown && tenths == o.tenths;
    }
};

constexpr const char* kSettingsFile = "settings.cfg";

// Missing or damaged settings silently fall back to the defaults.
Settings loadSettings(IStorage& storage);
bool saveSettings(IStorage& storage, const Settings& settings);

}  // namespace msp
