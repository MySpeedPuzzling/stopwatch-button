#include <unity.h>

#include "msp/TimeFormat.h"

using namespace msp;

namespace {

constexpr uint64_t hms(uint64_t h, uint64_t m, uint64_t s) {
    return ((h * 60 + m) * 60 + s) * 1000;
}

void expectHms(const char* expected, uint64_t ms) {
    TEST_ASSERT_EQUAL_STRING(expected, formatHms(ms).c_str());
}

void test_common_durations() {
    expectHms("00:00:00", 0);
    expectHms("00:59:59", hms(0, 59, 59));
    expectHms("01:00:00", hms(1, 0, 0));
}

void test_sessions_longer_than_a_day() {
    expectHms("23:59:59", hms(23, 59, 59));
    expectHms("24:00:00", hms(24, 0, 0));
    expectHms("99:59:59", hms(99, 59, 59));
}

void test_beyond_100_hours_grows_and_then_stops() {
    expectHms("100:00:00", hms(100, 0, 0));
    expectHms("999:59:59", hms(999, 59, 59));
    expectHms("999:59:59", hms(1000, 0, 0));
    expectHms("999:59:59", UINT64_MAX);
}

void test_rounds_down() {
    expectHms("00:00:00", 999);
    expectHms("00:00:01", 1000);
    expectHms("00:59:59", hms(1, 0, 0) - 1);
}

void test_tenths() {
    TEST_ASSERT_EQUAL_CHAR('0', tenthsDigit(99));
    TEST_ASSERT_EQUAL_CHAR('1', tenthsDigit(100));
    TEST_ASSERT_EQUAL_CHAR('9', tenthsDigit(12999));
    TEST_ASSERT_EQUAL_CHAR('9', tenthsDigit(UINT64_MAX));
}

void test_wall_clock() {
    TEST_ASSERT_EQUAL_STRING("1970-01-01T00:00:00.000Z", formatRfc3339(0).c_str());
    TEST_ASSERT_EQUAL_STRING("2026-12-24T18:05:09.123Z", formatRfc3339(1798135509123LL).c_str());
    TEST_ASSERT_EQUAL_STRING("2028-02-29T00:00:00.000Z", formatRfc3339(1835395200000LL).c_str());
    TEST_ASSERT_EQUAL_STRING("2026-12-24 18:05", formatUtcMinute(1798135509123LL).c_str());
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_common_durations);
    RUN_TEST(test_sessions_longer_than_a_day);
    RUN_TEST(test_beyond_100_hours_grows_and_then_stops);
    RUN_TEST(test_rounds_down);
    RUN_TEST(test_tenths);
    RUN_TEST(test_wall_clock);
    return UNITY_END();
}
