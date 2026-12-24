#include <unity.h>

#include "msp/BatteryEstimator.h"

using namespace msp;

namespace {

uint64_t feed(BatteryEstimator& b, uint32_t mv, uint64_t from, int seconds) {
    for (int i = 0; i < seconds; ++i) {
        b.addSample(mv, from);
        from += 1000;
    }
    return from;
}

void test_curve_end_points_and_clamping() {
    TEST_ASSERT_EQUAL_UINT8(0, BatteryEstimator::percentFromMillivolts(0));
    TEST_ASSERT_EQUAL_UINT8(0, BatteryEstimator::percentFromMillivolts(3300));
    TEST_ASSERT_EQUAL_UINT8(100, BatteryEstimator::percentFromMillivolts(4200));
    TEST_ASSERT_EQUAL_UINT8(100, BatteryEstimator::percentFromMillivolts(9999));
}

void test_curve_never_decreases() {
    uint8_t last = 0;
    for (uint32_t mv = 3200; mv <= 4300; ++mv) {
        const uint8_t p = BatteryEstimator::percentFromMillivolts(mv);
        TEST_ASSERT_TRUE(p >= last && p <= 100);
        last = p;
    }
}

void test_smoothing_hides_a_spike() {
    BatteryEstimator b;
    uint64_t t = feed(b, 3900, 0, 10);
    b.addSample(3500, t);  // e.g. a Wi-Fi peak
    TEST_ASSERT_UINT32_WITHIN(45, 3900, *b.millivolts());
}

void test_no_battery_is_unknown_and_never_critical() {
    for (const uint32_t mv : {0u, 1200u, 2499u, 4501u, 6000u}) {
        BatteryEstimator b;
        feed(b, mv, 0, 300);
        TEST_ASSERT_FALSE(b.percent().has_value());
        TEST_ASSERT_FALSE(b.isLow());
        TEST_ASSERT_FALSE(b.isCritical());
    }
}

void test_critical_needs_time() {
    BatteryEstimator b;
    uint64_t t = feed(b, 3700, 0, 5);
    t = feed(b, 3000, t, 5);
    TEST_ASSERT_FALSE(b.isCritical());
    t = feed(b, 3000, t, 30);
    TEST_ASSERT_TRUE(b.isCritical());
    feed(b, 3900, t, 30);
    TEST_ASSERT_FALSE(b.isCritical());
}

void test_suspicious_voltage_right_after_boot_gets_more_patience() {
    BatteryEstimator b;
    const uint64_t t = feed(b, 3000, 0, 50);
    TEST_ASSERT_FALSE(b.isCritical());
    feed(b, 3000, t, 20);
    TEST_ASSERT_TRUE(b.isCritical());
}

void test_charging_guess() {
    BatteryEstimator b;
    uint64_t t = 0;
    for (int i = 0; i < 180; ++i, t += 1000) {
        b.addSample(3700 + static_cast<uint32_t>(i), t);
    }
    TEST_ASSERT_TRUE(b.isProbablyCharging());
    for (int i = 0; i < 180; ++i, t += 1000) {
        b.addSample(3870 - static_cast<uint32_t>(i), t);
    }
    TEST_ASSERT_FALSE(b.isProbablyCharging());
}

void test_low() {
    BatteryEstimator b;
    feed(b, 3600, 0, 3);
    TEST_ASSERT_TRUE(b.isLow());
    TEST_ASSERT_FALSE(b.isCritical());
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_curve_end_points_and_clamping);
    RUN_TEST(test_curve_never_decreases);
    RUN_TEST(test_smoothing_hides_a_spike);
    RUN_TEST(test_no_battery_is_unknown_and_never_critical);
    RUN_TEST(test_critical_needs_time);
    RUN_TEST(test_suspicious_voltage_right_after_boot_gets_more_patience);
    RUN_TEST(test_charging_guess);
    RUN_TEST(test_low);
    return UNITY_END();
}
