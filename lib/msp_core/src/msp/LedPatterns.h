// What the LED ring shows. A pure function of time, so every frame can be tested.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace msp {

constexpr size_t kLedCount = 16;

// HARD LIMIT, do not raise: 25/255 is about 10 %. The ring is fed from the board's 3.3 V regulator, which
// also has to survive the Wi-Fi current peaks. See HARDWARE.md, "Power".
constexpr uint8_t kLedChannelCap = 25;

struct Rgb {
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;
    bool operator==(const Rgb& o) const { return r == o.r && g == o.g && b == o.b; }
};

using LedFrame = std::array<Rgb, kLedCount>;

// The one and only place that enforces the cap. The patterns, the hardware test and the ring driver all
// go through it.
constexpr Rgb capBrightness(Rgb c) {
    return {c.r > kLedChannelCap ? kLedChannelCap : c.r, c.g > kLedChannelCap ? kLedChannelCap : c.g,
            c.b > kLedChannelCap ? kLedChannelCap : c.b};
}

enum class LedMode : uint8_t {
    Off,
    Idle,        // dim breathing white
    Countdown,   // white, one flash per second
    Running,     // green; the bright LED goes around once per minute, like a second hand
    Paused,      // steady amber
    Finished,    // blue flashes, then steady dim blue
    LowBattery,  // red pulse
    Test,        // slowly rotating colours
};

struct LedInput {
    LedMode mode = LedMode::Off;
    uint8_t level = 0;        // brightness setting, 0..kMaxLedLevel
    bool lowBattery = false;  // while running or paused: one red pulse every ten seconds
    uint64_t modeMs = 0;      // time since the mode was entered
    uint64_t elapsedMs = 0;   // stopwatch reading
};

LedFrame computeLeds(const LedInput& input);

}  // namespace msp
