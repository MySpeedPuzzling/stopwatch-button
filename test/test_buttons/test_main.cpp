#include <unity.h>

#include <string>
#include <vector>

#include "msp/Buttons.h"

using namespace msp;

namespace {

// Drives a detector and records its events as text: P(ress) R(elease) C(lick) L(ong) r(epeat).
struct Harness {
    explicit Harness(bool idle = true, ButtonTiming timing = {})
        : button(ButtonId::Big, idle, timing), idle(idle) {}

    void set(bool pressed, uint64_t at) {
        down = pressed;
        now = at;
        feed();
    }
    // Lets time pass in small steps, like the main loop does.
    void runUntil(uint64_t end, uint64_t step = 5) {
        while (now + step <= end) {
            now += step;
            feed();
        }
        now = end;
        feed();
    }
    void feed() {
        button.update(down ? !idle : idle, now, [this](const ButtonEvent& e) {
            log += "PRCLr"[static_cast<int>(e.type)];
            events.push_back(e);
        });
    }

    ButtonDetector button;
    bool idle;
    bool down = false;
    uint64_t now = 0;
    std::string log;
    std::vector<ButtonEvent> events;
};

ButtonTiming noRepeat() {
    ButtonTiming t;
    t.repeatIntervalMs = 0;
    return t;
}

void test_short_click() {
    Harness h;
    h.set(true, 100);
    h.runUntil(300);
    h.set(false, 300);
    h.runUntil(500);
    TEST_ASSERT_EQUAL_STRING("PRC", h.log.c_str());
}

void test_events_carry_the_real_time_not_the_debounced_one() {
    Harness h;
    h.set(true, 100);
    h.runUntil(300);
    h.set(false, 300);
    h.runUntil(500);
    TEST_ASSERT_EQUAL_UINT64(100, h.events[0].atMs);
    TEST_ASSERT_EQUAL_UINT64(300, h.events[1].atMs);
    TEST_ASSERT_EQUAL_UINT64(100, h.events[2].pressedAtMs);
}

void test_both_polarities_behave_the_same() {
    for (const bool idle : {true, false}) {
        Harness h(idle, noRepeat());
        h.runUntil(1000);
        TEST_ASSERT_EQUAL_STRING("", h.log.c_str());
        h.set(true, 1000);
        h.runUntil(1100);
        TEST_ASSERT_TRUE(h.button.isPressed());
        h.set(false, 1100);
        h.runUntil(1200);
        TEST_ASSERT_EQUAL_STRING("PRC", h.log.c_str());
    }
}

void test_bouncing_contact_is_one_click() {
    Harness h;
    for (uint64_t t = 100; t < 130; t += 3) {
        h.set((t / 3) % 2 == 0, t);
    }
    h.set(true, 130);
    h.runUntil(300);
    for (uint64_t t = 300; t < 330; t += 3) {
        h.set((t / 3) % 2 == 0, t);
    }
    h.set(false, 330);
    h.runUntil(500);
    TEST_ASSERT_EQUAL_STRING("PRC", h.log.c_str());
}

void test_glitch_shorter_than_debounce_is_ignored() {
    Harness h;
    h.set(true, 100);
    h.runUntil(139);
    h.set(false, 139);
    h.runUntil(500);
    TEST_ASSERT_EQUAL_STRING("", h.log.c_str());
}

void test_debounce_boundary() {
    Harness h;
    h.set(true, 100);
    h.set(false, 140);  // exactly 40 ms
    h.runUntil(500);
    TEST_ASSERT_EQUAL_STRING("PRC", h.log.c_str());
}

void test_long_press_fires_while_held_and_suppresses_the_click() {
    Harness h(true, noRepeat());
    h.set(true, 100);
    h.runUntil(1599);
    TEST_ASSERT_EQUAL_STRING("P", h.log.c_str());
    h.runUntil(1600);
    TEST_ASSERT_EQUAL_STRING("PL", h.log.c_str());
    h.runUntil(5000);
    h.set(false, 5000);
    h.runUntil(5100);
    TEST_ASSERT_EQUAL_STRING("PLR", h.log.c_str());
}

void test_release_just_before_long_press_is_a_click() {
    Harness h(true, noRepeat());
    h.set(true, 100);
    h.runUntil(1599);
    h.set(false, 1599);  // the release settles after the long-press limit, but happened before it
    h.runUntil(2000);
    TEST_ASSERT_EQUAL_STRING("PRC", h.log.c_str());
}

void test_glitch_during_hold_does_not_restart_the_long_press() {
    Harness h(true, noRepeat());
    h.set(true, 100);
    h.runUntil(1000);
    h.set(false, 1000);
    h.set(true, 1010);
    h.runUntil(1600);
    TEST_ASSERT_EQUAL_STRING("PL", h.log.c_str());
}

void test_auto_repeat() {
    Harness h;
    h.set(true, 0);
    h.runUntil(1000);
    // first repeat after 500 ms, then every 150 ms: 500, 650, 800, 950
    TEST_ASSERT_EQUAL_STRING("Prrrr", h.log.c_str());
}

// The main loop can be blocked for a while, e.g. by drawing. The sampler then delivers level changes late,
// but with correct timestamps.
void test_late_delivery_loses_nothing() {
    Harness h(true, noRepeat());
    h.set(true, 100);
    h.set(false, 200);
    h.set(true, 400);
    h.set(false, 500);
    h.runUntil(900, 400);
    TEST_ASSERT_EQUAL_STRING("PRCPRC", h.log.c_str());
}

void test_late_long_press() {
    Harness h(true, noRepeat());
    h.set(true, 100);
    h.set(false, 1700);
    h.runUntil(1800);
    TEST_ASSERT_EQUAL_STRING("PLR", h.log.c_str());
}

void test_stall_does_not_queue_repeats() {
    Harness h;
    h.set(true, 0);
    h.runUntil(1400, 1400);
    TEST_ASSERT_EQUAL_STRING("Pr", h.log.c_str());
}

void test_out_of_order_timestamps_are_tolerated() {
    Harness h;
    h.runUntil(1000);
    h.set(true, 990);
    h.set(true, 1100);
    TEST_ASSERT_EQUAL_STRING("P", h.log.c_str());
}

void test_idle_level_detection() {
    for (const bool level : {true, false}) {
        IdleLevelDetector d;
        for (int i = 0; i < 100; ++i) {
            d.addSample(level);
        }
        TEST_ASSERT_EQUAL(level, d.idleLevel());
        TEST_ASSERT_TRUE(d.isStable());
    }
}

void test_idle_level_detection_with_noise() {
    for (const bool level : {true, false}) {
        IdleLevelDetector d;
        for (int i = 0; i < 100; ++i) {
            d.addSample(i % 10 == 0 ? !level : level);
        }
        TEST_ASSERT_EQUAL(level, d.idleLevel());
        TEST_ASSERT_FALSE(d.isStable());
    }
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_short_click);
    RUN_TEST(test_events_carry_the_real_time_not_the_debounced_one);
    RUN_TEST(test_both_polarities_behave_the_same);
    RUN_TEST(test_bouncing_contact_is_one_click);
    RUN_TEST(test_glitch_shorter_than_debounce_is_ignored);
    RUN_TEST(test_debounce_boundary);
    RUN_TEST(test_long_press_fires_while_held_and_suppresses_the_click);
    RUN_TEST(test_release_just_before_long_press_is_a_click);
    RUN_TEST(test_glitch_during_hold_does_not_restart_the_long_press);
    RUN_TEST(test_auto_repeat);
    RUN_TEST(test_late_delivery_loses_nothing);
    RUN_TEST(test_late_long_press);
    RUN_TEST(test_stall_does_not_queue_repeats);
    RUN_TEST(test_out_of_order_timestamps_are_tolerated);
    RUN_TEST(test_idle_level_detection);
    RUN_TEST(test_idle_level_detection_with_noise);
    return UNITY_END();
}
