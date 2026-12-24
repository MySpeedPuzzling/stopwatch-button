#include <unity.h>

#include "msp/LedPatterns.h"
#include "msp/Settings.h"

using namespace msp;

namespace {

constexpr LedMode kModes[] = {LedMode::Off,    LedMode::Idle,     LedMode::Countdown,  LedMode::Running,
                              LedMode::Paused, LedMode::Finished, LedMode::LowBattery, LedMode::Test};

LedInput input(LedMode mode, uint64_t ms, uint8_t level = kMaxLedLevel) {
    LedInput in;
    in.mode = mode;
    in.level = level;
    in.modeMs = ms;
    in.elapsedMs = ms;
    return in;
}

size_t brightestGreen(const LedFrame& frame) {
    size_t best = 0;
    for (size_t i = 1; i < frame.size(); ++i) {
        best = frame[i].g > frame[best].g ? i : best;
    }
    return best;
}

// The safety property: whatever the mode, time, setting or battery, no channel exceeds the cap.
void test_brightness_cap_holds_for_every_frame() {
    for (const LedMode mode : kModes) {
        for (int level = 0; level <= 255; level += level < 8 ? 1 : 60) {
            for (uint64_t ms = 0; ms < 130000; ms += 37) {
                for (const bool low : {false, true}) {
                    LedInput in = input(mode, ms, static_cast<uint8_t>(level));
                    in.lowBattery = low;
                    for (const Rgb& c : computeLeds(in)) {
                        if (c.r > kLedChannelCap || c.g > kLedChannelCap || c.b > kLedChannelCap) {
                            TEST_FAIL_MESSAGE("brightness cap exceeded");
                        }
                    }
                }
            }
        }
    }
    TEST_ASSERT_TRUE_MESSAGE(kLedChannelCap <= 25, "the cap protects the 3.3 V regulator, see HARDWARE.md");
}

void test_cap_function() {
    TEST_ASSERT_TRUE((capBrightness({255, 26, 25}) == Rgb{25, 25, 25}));
    TEST_ASSERT_TRUE((capBrightness({0, 1, 2}) == Rgb{0, 1, 2}));
}

void test_deterministic() {
    for (const LedMode mode : kModes) {
        for (uint64_t ms = 0; ms < 20000; ms += 111) {
            TEST_ASSERT_TRUE(computeLeds(input(mode, ms)) == computeLeds(input(mode, ms)));
        }
    }
}

void test_level_zero_is_dark() {
    for (const LedMode mode : kModes) {
        TEST_ASSERT_TRUE(computeLeds(input(mode, 1000, 0)) == LedFrame{});
    }
}

void test_running_goes_around_once_per_minute() {
    TEST_ASSERT_EQUAL_size_t(0, brightestGreen(computeLeds(input(LedMode::Running, 0))));
    TEST_ASSERT_EQUAL_size_t(8, brightestGreen(computeLeds(input(LedMode::Running, 30000))));
    TEST_ASSERT_EQUAL_size_t(15, brightestGreen(computeLeds(input(LedMode::Running, 59999))));
    TEST_ASSERT_EQUAL_size_t(0, brightestGreen(computeLeds(input(LedMode::Running, 60000))));
}

void test_running_is_visible_at_every_level() {
    for (uint8_t level = 1; level <= kMaxLedLevel; ++level) {
        const LedFrame f = computeLeds(input(LedMode::Running, 0, level));
        TEST_ASSERT_TRUE(f[0].g > f[1].g);
        TEST_ASSERT_TRUE(f[1].g > 0);
    }
}

void test_colours() {
    const Rgb paused = computeLeds(input(LedMode::Paused, 0))[3];
    TEST_ASSERT_TRUE(paused.r > paused.g && paused.g > 0 && paused.b == 0);
    const Rgb finished = computeLeds(input(LedMode::Finished, 0))[3];
    TEST_ASSERT_TRUE(finished.b > 0 && finished.r == 0 && finished.g == 0);
    const Rgb low = computeLeds(input(LedMode::LowBattery, 1000))[3];
    TEST_ASSERT_TRUE(low.r > 0 && low.g == 0 && low.b == 0);
}

void test_low_battery_warning_while_running() {
    LedInput in = input(LedMode::Running, 9500);
    in.lowBattery = true;
    TEST_ASSERT_TRUE(computeLeds(in)[5].r > 0);
    in.modeMs = 5000;
    TEST_ASSERT_TRUE(computeLeds(in)[5].r == 0);
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_brightness_cap_holds_for_every_frame);
    RUN_TEST(test_cap_function);
    RUN_TEST(test_deterministic);
    RUN_TEST(test_level_zero_is_dark);
    RUN_TEST(test_running_goes_around_once_per_minute);
    RUN_TEST(test_running_is_visible_at_every_level);
    RUN_TEST(test_colours);
    RUN_TEST(test_low_battery_warning_while_running);
    return UNITY_END();
}
