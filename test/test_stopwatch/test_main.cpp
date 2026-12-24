#include <unity.h>

#include "msp/Stopwatch.h"

using namespace msp;

namespace {

void expectState(StopwatchState expected, const Stopwatch& sw) {
    TEST_ASSERT_EQUAL_INT(static_cast<int>(expected), static_cast<int>(sw.state()));
}

void test_happy_path() {
    Stopwatch sw;
    expectState(StopwatchState::Idle, sw);
    TEST_ASSERT_TRUE(sw.start(1000));
    TEST_ASSERT_EQUAL_UINT64(500, sw.elapsedMs(1500));
    TEST_ASSERT_TRUE(sw.pause(3000));
    TEST_ASSERT_TRUE(sw.resume(10000));
    TEST_ASSERT_TRUE(sw.finish(11000));
    expectState(StopwatchState::Finished, sw);
    TEST_ASSERT_EQUAL_UINT64(3000, sw.elapsedMs(99999));
    TEST_ASSERT_TRUE(sw.reset());
    expectState(StopwatchState::Idle, sw);
    TEST_ASSERT_EQUAL_UINT64(0, sw.elapsedMs(99999));
}

void test_pauses_do_not_count() {
    Stopwatch sw;
    sw.start(0);
    for (uint64_t t = 0; t < 100; ++t) {  // 100 x (10 ms running + 90 ms paused)
        TEST_ASSERT_TRUE(sw.pause(t * 100 + 10));
        TEST_ASSERT_EQUAL_UINT64((t + 1) * 10, sw.elapsedMs(t * 100 + 77));
        TEST_ASSERT_TRUE(sw.resume(t * 100 + 100));
    }
    sw.finish(10000);
    TEST_ASSERT_EQUAL_UINT64(1000, sw.elapsedMs(10000));
}

void test_finish_from_paused_ignores_the_last_pause() {
    Stopwatch sw;
    sw.start(0);
    sw.pause(5000);
    TEST_ASSERT_TRUE(sw.finish(60000));
    TEST_ASSERT_EQUAL_UINT64(5000, sw.elapsedMs(60000));
}

void test_illegal_transitions_change_nothing() {
    Stopwatch sw;
    TEST_ASSERT_FALSE(sw.pause(1));
    TEST_ASSERT_FALSE(sw.resume(1));
    TEST_ASSERT_FALSE(sw.finish(1));
    TEST_ASSERT_FALSE(sw.reset());
    TEST_ASSERT_FALSE(sw.cancelCountdown());
    expectState(StopwatchState::Idle, sw);

    sw.start(0);
    TEST_ASSERT_FALSE(sw.start(50));
    TEST_ASSERT_FALSE(sw.resume(50));
    TEST_ASSERT_FALSE(sw.reset());
    TEST_ASSERT_FALSE(sw.beginCountdown(50, 3000));
    TEST_ASSERT_FALSE(sw.restorePaused(1));
    TEST_ASSERT_EQUAL_UINT64(100, sw.elapsedMs(100));

    sw.pause(100);
    TEST_ASSERT_FALSE(sw.pause(200));
    TEST_ASSERT_FALSE(sw.start(200));
    TEST_ASSERT_EQUAL_UINT64(100, sw.elapsedMs(300));

    sw.finish(300);
    TEST_ASSERT_FALSE(sw.finish(400));
    TEST_ASSERT_FALSE(sw.start(400));
    TEST_ASSERT_FALSE(sw.pause(400));
    TEST_ASSERT_FALSE(sw.resume(400));
    TEST_ASSERT_EQUAL_UINT64(100, sw.elapsedMs(500));
}

void test_countdown() {
    Stopwatch sw;
    TEST_ASSERT_TRUE(sw.beginCountdown(1000, 3000));
    TEST_ASSERT_EQUAL_UINT64(3000, sw.countdownRemainingMs(1000));
    TEST_ASSERT_EQUAL_UINT64(1, sw.countdownRemainingMs(3999));
    TEST_ASSERT_FALSE(sw.countdownOver(3999));
    TEST_ASSERT_TRUE(sw.countdownOver(4000));
    TEST_ASSERT_EQUAL_UINT64(0, sw.elapsedMs(3999));
    TEST_ASSERT_TRUE(sw.start(sw.countdownEndMs()));
    TEST_ASSERT_EQUAL_UINT64(20, sw.elapsedMs(4020));
}

void test_countdown_can_be_cancelled() {
    Stopwatch sw;
    sw.beginCountdown(1000, 3000);
    TEST_ASSERT_TRUE(sw.cancelCountdown());
    expectState(StopwatchState::Idle, sw);
    TEST_ASSERT_FALSE(sw.countdownOver(9999));
}

void test_restore_after_reboot() {
    Stopwatch sw;
    TEST_ASSERT_TRUE(sw.restorePaused(90000));
    expectState(StopwatchState::Paused, sw);
    TEST_ASSERT_EQUAL_UINT64(90000, sw.elapsedMs(5));
    sw.resume(100);
    TEST_ASSERT_EQUAL_UINT64(90050, sw.elapsedMs(150));
}

void test_time_never_goes_negative() {
    Stopwatch sw;
    sw.start(1000);
    TEST_ASSERT_EQUAL_UINT64(0, sw.elapsedMs(999));
    sw.pause(999);
    TEST_ASSERT_EQUAL_UINT64(0, sw.elapsedMs(2000));
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_happy_path);
    RUN_TEST(test_pauses_do_not_count);
    RUN_TEST(test_finish_from_paused_ignores_the_last_pause);
    RUN_TEST(test_illegal_transitions_change_nothing);
    RUN_TEST(test_countdown);
    RUN_TEST(test_countdown_can_be_cancelled);
    RUN_TEST(test_restore_after_reboot);
    RUN_TEST(test_time_never_goes_negative);
    return UNITY_END();
}
