#pragma once

#include <esp_timer.h>
#include <sys/time.h>

#include "msp/Ports.h"

class EspClock : public msp::IClock {
public:
    uint64_t monotonicMs() const override { return static_cast<uint64_t>(esp_timer_get_time()) / 1000; }

    std::optional<int64_t> wallClockMs() const override {
        timeval now{};
        gettimeofday(&now, nullptr);
        // Until NTP has answered, the clock counts from 1970.
        constexpr int64_t kEarliestPlausible = 1767225600;  // 2026-01-01
        if (now.tv_sec < kEarliestPlausible) {
            return std::nullopt;
        }
        return static_cast<int64_t>(now.tv_sec) * 1000 + now.tv_usec / 1000;
    }
};
