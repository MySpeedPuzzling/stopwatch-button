#include "msp/LedPatterns.h"

#include <algorithm>

#include "msp/Settings.h"

namespace msp {
namespace {

// Triangle wave 0..peak..0 over one period.
uint8_t pulse(uint64_t ms, uint32_t periodMs, uint8_t peak) {
    const uint32_t t = static_cast<uint32_t>(ms % periodMs);
    const uint32_t half = periodMs / 2;
    const uint32_t up = t < half ? t : periodMs - t;
    return static_cast<uint8_t>(up * peak / half);
}

uint8_t dimmed(uint8_t peak, uint8_t divisor) {
    return static_cast<uint8_t>(std::max(1, peak / divisor));
}

LedFrame filled(Rgb color) {
    LedFrame frame;
    frame.fill(color);
    return frame;
}

LedFrame running(uint64_t elapsedMs, uint8_t peak) {
    LedFrame frame = filled({0, dimmed(peak, 8), 0});
    const size_t head = static_cast<size_t>(elapsedMs % 60000 * kLedCount / 60000);
    frame[head] = {0, peak, 0};
    return frame;
}

LedFrame rotatingColors(uint64_t ms, uint8_t peak) {
    LedFrame frame;
    const size_t offset = static_cast<size_t>(ms / 250);
    for (size_t i = 0; i < kLedCount; ++i) {
        const size_t color = (i + offset) / 4 % 4;
        frame[i] = {static_cast<uint8_t>(color == 0 || color == 3 ? peak : 0),
                    static_cast<uint8_t>(color == 1 || color == 3 ? peak : 0),
                    static_cast<uint8_t>(color == 2 || color == 3 ? peak : 0)};
    }
    return frame;
}

LedFrame pattern(const LedInput& in, uint8_t peak) {
    switch (in.mode) {
        case LedMode::Off:
            break;
        case LedMode::Idle: {
            const uint8_t v = pulse(in.modeMs, 4000, dimmed(peak, 2));
            return filled({v, v, v});
        }
        case LedMode::Countdown: {
            const uint8_t v = in.modeMs % 1000 < 200 ? peak : 0;
            return filled({v, v, v});
        }
        case LedMode::Running:
            return running(in.elapsedMs, peak);
        case LedMode::Paused:
            return filled({peak, static_cast<uint8_t>(peak * 2 / 5), 0});
        case LedMode::Finished: {
            const bool on = in.modeMs < 3000 && in.modeMs % 500 < 250;
            return filled({0, 0, on ? peak : dimmed(peak, 5)});
        }
        case LedMode::LowBattery:
            return filled({pulse(in.modeMs, 2000, peak), 0, 0});
        case LedMode::Test:
            return rotatingColors(in.modeMs, peak);
    }
    return LedFrame{};
}

}  // namespace

LedFrame computeLeds(const LedInput& in) {
    if (in.level == 0) {
        return LedFrame{};
    }
    const uint8_t level = std::min(in.level, kMaxLedLevel);
    const uint8_t peak = static_cast<uint8_t>(kLedChannelCap * level / kMaxLedLevel);

    const bool active = in.mode == LedMode::Running || in.mode == LedMode::Paused;
    LedFrame frame = in.lowBattery && active && in.modeMs % 10000 >= 9000
                         ? filled({pulse(in.modeMs, 1000, peak), 0, 0})
                         : pattern(in, peak);
    for (Rgb& color : frame) {
        color = capBrightness(color);
    }
    return frame;
}

}  // namespace msp
