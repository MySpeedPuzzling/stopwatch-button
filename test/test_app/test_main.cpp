// The whole application, driven like the real device: raw button levels in, screens and LEDs out.
#include <unity.h>

#include <memory>
#include <set>

#include "../support/Fakes.h"
#include "msp/App.h"

using namespace msp;

namespace {

// One device with its flash. `reboot()` is a power cut: only the flash survives.
struct Device {
    MemoryStorage flash;
    FakeClock clock;
    FakeRandom random;
    FakeTransport transport;
    std::unique_ptr<App> app;
    std::vector<ButtonDetector> buttons;
    bool down[kButtonCount] = {};
    uint32_t batteryMv = 3900;
    uint64_t nextBattery = 0;

    Device() {
        transport.isConfigured = false;
        boot();
    }
    void boot() {
        app = std::make_unique<App>(
            clock, random, flash, transport,
            AppInfo{"0.1.0", "abc1234+", "msp-a1b2c3d4e5f6", "A very long Wi-Fi network name"});
        buttons = {ButtonDetector(ButtonId::Big, false), ButtonDetector(ButtonId::Up, true),
                   ButtonDetector(ButtonId::Down, true)};
        app->begin();
    }
    void reboot(uint64_t offMs = 5000) {
        clock.now = 300;  // the monotonic clock starts again
        if (clock.wallOffset) {
            *clock.wallOffset += static_cast<int64_t>(offMs);
        }
        nextBattery = 0;
        boot();
    }
    void run(uint64_t ms, uint64_t step = 10) {
        const uint64_t end = clock.now + ms;
        while (clock.now < end) {
            clock.now += std::min(step, end - clock.now);
            for (size_t i = 0; i < kButtonCount; ++i) {
                const bool level = down[i] ? !buttons[i].idleLevel() : buttons[i].idleLevel();
                buttons[i].update(level, clock.now, [this](const ButtonEvent& e) { app->onButton(e); });
            }
            if (clock.now >= nextBattery) {
                nextBattery = clock.now + 1000;
                app->onBatterySample(batteryMv);
            }
            app->tick();
            checkScreen();
        }
    }
    void press(ButtonId id, uint64_t holdMs = 100) {
        down[static_cast<size_t>(id)] = true;
        run(holdMs);
        down[static_cast<size_t>(id)] = false;
        run(100);
    }
    void click() { press(ButtonId::Big); }
    void hold() { press(ButtonId::Big, 1700); }
    void openMenuItem(RootItem item) {
        press(ButtonId::Down);
        for (size_t i = 0; i < static_cast<size_t>(item); ++i) {
            press(ButtonId::Down);
        }
        click();
    }

    // Every screen that any test ever produces must fit the display.
    void checkScreen() const {
        const ScreenModel s = app->screen();
        TEST_ASSERT_TRUE_MESSAGE(s.status.label.size() <= 11, s.status.label.c_str());
        TEST_ASSERT_TRUE_MESSAGE(s.line1.size() <= kMaxLineChars, s.line1.c_str());
        TEST_ASSERT_TRUE_MESSAGE(s.line2.size() <= kMaxLineChars, s.line2.c_str());
        TEST_ASSERT_TRUE(s.rows.size() <= kVisibleRows);
        for (const ListRow& row : s.rows) {
            const size_t gap = row.value.empty() ? 0 : 1;
            TEST_ASSERT_TRUE_MESSAGE(row.label.size() + gap + row.value.size() <= kMaxLineChars,
                                     row.label.c_str());
        }
        TEST_ASSERT_TRUE(!s.selected || *s.selected < s.rows.size());
    }

    void expectState(StopwatchState expected) const {
        TEST_ASSERT_EQUAL_INT(static_cast<int>(expected), static_cast<int>(app->state()));
    }
    void expectLabel(const char* expected) const {
        TEST_ASSERT_EQUAL_STRING(expected, app->screen().status.label.c_str());
    }
    const Result& lastResult() const { return app->journal().history().back().result; }
};

void test_start_pause_resume_finish_ok() {
    Device d;
    d.expectLabel("READY");
    d.click();
    d.expectLabel("RUNNING");
    d.run(9900);  // 10 s after the press
    TEST_ASSERT_EQUAL_STRING("00:00:10", d.app->screen().big.c_str());
    d.click();
    d.expectLabel("PAUSED");
    d.run(60000);
    d.click();
    d.expectLabel("RUNNING");
    d.run(4800);
    d.hold();
    d.expectLabel("FINISHED");
    d.click();
    d.expectLabel("READY");
    TEST_ASSERT_EQUAL_STRING("Last 00:00:15", d.app->screen().line1.c_str());
    TEST_ASSERT_EQUAL_size_t(1, d.app->journal().pendingCount());
    d.expectState(StopwatchState::Idle);
}

// Debouncing, recognising a click and holding for "finish" must not cost or gain a single millisecond
// (10 ms here is the sampling step of this test).
void test_time_is_measured_from_press_to_press() {
    Device d;
    d.click();    // pressed at T
    d.run(9800);  // T + 10000
    d.click();    // pause at T + 10000
    d.run(800);   // T + 11000
    d.click();    // resume, counted from the press
    d.run(4800);  // T + 16000
    d.hold();     // finish, counted from the press although held for 1.5 s
    d.expectState(StopwatchState::Finished);
    TEST_ASSERT_UINT64_WITHIN(20, 15000, d.lastResult().durationMs);
    TEST_ASSERT_EQUAL_UINT32(1, d.lastResult().pauseCount);
    TEST_ASSERT_UINT64_WITHIN(20, 1000, *d.lastResult().pauses[0].durationMs);
}

void test_long_press_finishes_from_running_and_from_paused() {
    Device d;
    d.click();
    d.run(5000);
    d.hold();
    d.expectState(StopwatchState::Finished);
    d.click();
    d.click();
    d.run(5000);
    d.click();
    d.run(1000);
    d.hold();
    d.expectState(StopwatchState::Finished);
    TEST_ASSERT_EQUAL_size_t(2, d.app->journal().history().size());
    TEST_ASSERT_EQUAL_UINT32(0, d.lastResult().pauseCount);  // nothing was resumed after that pause
}

void test_one_press_never_does_two_things() {
    Device d;
    d.press(ButtonId::Big, 5000);  // starts, but holding on must not finish
    d.expectState(StopwatchState::Running);
    d.press(ButtonId::Big, 8000);  // finishes, but must not also go back to idle
    d.expectState(StopwatchState::Finished);
    d.press(ButtonId::Big, 5000);  // back to idle, but must not start again
    d.expectState(StopwatchState::Idle);
    TEST_ASSERT_EQUAL_size_t(1, d.app->journal().history().size());
}

void test_arrows_do_nothing_during_a_session() {
    Device d;
    d.click();
    d.press(ButtonId::Up, 3000);
    d.press(ButtonId::Down, 3000);
    d.expectLabel("RUNNING");
    d.click();
    d.press(ButtonId::Down);
    d.expectLabel("PAUSED");
}

void test_power_loss_restores_the_last_checkpoint_as_paused() {
    Device d;
    d.click();
    d.run(100000);  // checkpoints at 30, 60 and 90 s
    d.reboot();
    d.expectState(StopwatchState::Paused);
    d.expectLabel("RECOVERED");
    TEST_ASSERT_EQUAL_STRING("00:01:30", d.app->screen().big.c_str());
    TEST_ASSERT_EQUAL_STRING("Power was lost. Paused.", d.app->screen().line1.c_str());

    d.reboot();  // and once more, before the user did anything
    TEST_ASSERT_EQUAL_STRING("00:01:30", d.app->screen().big.c_str());

    d.click();
    d.expectLabel("RUNNING");
    d.run(9800);
    d.hold();
    TEST_ASSERT_UINT64_WITHIN(50, 100000, d.lastResult().durationMs);
    TEST_ASSERT_EQUAL_UINT32(1, d.lastResult().pauseCount);
    TEST_ASSERT_FALSE(d.lastResult().pauses[0].durationMs.has_value());  // nobody knows how long it was off
}

void test_recovered_session_can_be_finished_directly() {
    Device d;
    d.click();
    d.run(45000);
    d.reboot();
    d.hold();
    d.expectState(StopwatchState::Finished);
    TEST_ASSERT_UINT64_WITHIN(20, 30000, d.lastResult().durationMs);
}

void test_results_survive_a_reboot() {
    Device d;
    d.click();
    d.run(5000);
    d.hold();
    const std::string id = d.lastResult().id;
    d.reboot();
    d.expectLabel("READY");
    TEST_ASSERT_EQUAL_STRING(id.c_str(), d.lastResult().id.c_str());
    TEST_ASSERT_EQUAL_size_t(1, d.app->journal().pendingCount());
}

void test_wall_clock_is_metadata_only() {
    Device d;
    d.click();
    d.run(10000);
    d.clock.wallOffset = 1798135200000;  // NTP answers in the middle of the session...
    d.run(10000);
    *d.clock.wallOffset += 3600000;  // ...and later corrects itself by an hour
    d.run(9800);
    d.hold();
    TEST_ASSERT_UINT64_WITHIN(200, 30000, d.lastResult().durationMs);
    TEST_ASSERT_TRUE(d.lastResult().startedAtMs.has_value());
    TEST_ASSERT_INT64_WITHIN(200, 30000, *d.lastResult().finishedAtMs - *d.lastResult().startedAtMs);
}

void test_pause_across_a_reboot_is_measured_when_the_time_is_known() {
    Device d;
    d.clock.wallOffset = 1798135200000;
    d.click();
    d.run(10000);
    d.click();
    const uint64_t uptime = d.clock.now;
    *d.clock.wallOffset += static_cast<int64_t>(uptime);
    d.reboot(600000);
    d.run(1000);
    d.click();
    d.hold();
    TEST_ASSERT_UINT64_WITHIN(3000, 601000, *d.lastResult().pauses[0].durationMs);
}

void test_countdown() {
    Device d;
    d.openMenuItem(RootItem::Settings);
    d.press(ButtonId::Down);
    d.click();
    TEST_ASSERT_TRUE(d.app->settings().countdown);
    d.hold();
    d.hold();
    d.expectLabel("READY");

    d.click();
    d.expectLabel("GET READY");
    TEST_ASSERT_EQUAL_STRING("3", d.app->screen().big.c_str());
    d.run(2000);
    TEST_ASSERT_EQUAL_STRING("1", d.app->screen().big.c_str());
    d.click();  // cancel
    d.expectLabel("READY");
    TEST_ASSERT_FALSE(d.app->journal().openSession().has_value());

    d.click();
    d.run(4000);
    d.expectLabel("RUNNING");
    TEST_ASSERT_UINT64_WITHIN(150, 1100, d.app->elapsedMs());
}

void test_settings_survive_a_reboot() {
    Device d;
    d.openMenuItem(RootItem::Settings);
    d.click();
    d.press(ButtonId::Down);
    d.press(ButtonId::Down);
    d.click();
    TEST_ASSERT_EQUAL_UINT8(4, d.app->settings().ledLevel);
    TEST_ASSERT_TRUE(d.app->settings().tenths);
    const Settings before = d.app->settings();
    d.reboot();
    TEST_ASSERT_TRUE(before == d.app->settings());
    TEST_ASSERT_TRUE(d.app->screen().tenths != 0);
    TEST_ASSERT_TRUE(d.app->screen().bigSize == BigSize::Medium);
}

void test_every_menu_page() {
    const struct {
        RootItem item;
        const char* title;
    } pages[] = {
        {RootItem::History, "RESULTS"},   {RootItem::Battery, "BATTERY"},      {RootItem::Wifi, "SYNC"},
        {RootItem::Settings, "SETTINGS"}, {RootItem::HardwareTest, "HW TEST"}, {RootItem::About, "ABOUT"}};
    for (const bool configured : {false, true}) {
        for (const auto& page : pages) {
            Device d;
            d.transport.isConfigured = configured;
            d.press(ButtonId::Up);
            d.expectLabel("MENU");
            d.press(ButtonId::Big, 1700);
            d.openMenuItem(page.item);
            d.expectLabel(page.title);
            d.run(2000);
            d.hold();
            d.expectLabel("MENU");
            d.hold();
            d.expectLabel("READY");
        }
    }
}

void test_history_shows_the_newest_first() {
    Device d;
    for (int i = 1; i <= 7; ++i) {
        d.click();
        d.run(static_cast<uint64_t>(i) * 1000 - 200);
        d.hold();
        d.click();
    }
    d.openMenuItem(RootItem::History);
    TEST_ASSERT_EQUAL_STRING("00:00:07", d.app->screen().rows[0].label.c_str());
    TEST_ASSERT_EQUAL_STRING("no date*", d.app->screen().rows[0].value.c_str());
    for (int i = 0; i < 10; ++i) {
        d.press(ButtonId::Down);
    }
    TEST_ASSERT_EQUAL_STRING("00:00:01", d.app->screen().rows[*d.app->screen().selected].label.c_str());
}

void test_start_from_the_menu() {
    Device d;
    d.openMenuItem(RootItem::Start);
    d.expectLabel("RUNNING");
}

void test_sync_after_finish_and_not_while_running() {
    Device d;
    d.transport.isConfigured = true;
    d.clock.wallOffset = 1798135200000;
    d.click();
    d.run(60000);
    TEST_ASSERT_EQUAL_size_t(0, d.transport.batches.size());
    d.hold();
    d.run(100);
    TEST_ASSERT_EQUAL_size_t(1, d.transport.batches.size());
    TEST_ASSERT_TRUE(d.app->screen().status.sync == SyncIcon::Active);
    TEST_ASSERT_EQUAL_size_t(1, d.app->screen().status.pending);
    d.transport.acknowledgeAll();
    d.run(100);
    TEST_ASSERT_EQUAL_size_t(0, d.app->screen().status.pending);
    TEST_ASSERT_TRUE(d.app->screen().status.sync == SyncIcon::Ok);
}

void test_a_hanging_sync_does_not_disturb_the_stopwatch() {
    Device d;
    d.transport.isConfigured = true;
    d.run(1000);  // connects to get the time, and never comes back
    TEST_ASSERT_EQUAL_size_t(1, d.transport.batches.size());
    d.click();
    d.run(9800);
    d.hold();
    TEST_ASSERT_UINT64_WITHIN(20, 10000, d.lastResult().durationMs);
}

void test_empty_battery_saves_and_asks_for_shutdown() {
    Device d;
    d.click();
    d.run(10000);
    d.batteryMv = 3200;
    d.run(60000);
    TEST_ASSERT_TRUE(d.app->shutdownRequested());
    TEST_ASSERT_EQUAL_STRING("BATTERY EMPTY", d.app->screen().title.c_str());
    TEST_ASSERT_TRUE(d.app->leds() == LedFrame{});
    const uint64_t elapsed = d.app->elapsedMs();
    d.click();  // buttons are dead now
    d.batteryMv = 3900;
    d.reboot();
    d.expectState(StopwatchState::Paused);
    TEST_ASSERT_EQUAL_UINT64(elapsed, d.app->elapsedMs());
}

void test_empty_battery_cancels_a_countdown() {
    Device d;
    d.openMenuItem(RootItem::Settings);
    d.press(ButtonId::Down);
    d.click();
    d.hold();
    d.hold();
    d.batteryMv = 3200;
    while (!d.app->shutdownRequested()) {
        d.expectState(StopwatchState::Idle);
        d.click();  // start the countdown...
        d.run(500);
        if (!d.app->shutdownRequested()) {
            d.click();  // ...and cancel it
        }
    }
    d.run(5000);
    d.expectState(StopwatchState::Idle);
    TEST_ASSERT_FALSE(d.app->journal().openSession().has_value());
}

void test_usb_without_battery_never_shuts_down() {
    Device d;
    d.batteryMv = 300;
    d.run(600000, 100);
    TEST_ASSERT_FALSE(d.app->shutdownRequested());
    TEST_ASSERT_FALSE(d.app->screen().status.batteryPercent.has_value());
}

void test_marathon_of_100_hours() {
    Device d;
    d.click();
    d.run(100ULL * 3600 * 1000, 1000);
    TEST_ASSERT_EQUAL_STRING("100:00:00", d.app->screen().big.c_str());
    TEST_ASSERT_TRUE(d.app->screen().bigSize == BigSize::Medium);
    TEST_ASSERT_TRUE(d.flash.files[Journal::kFile].size() < 2 * Journal::kCompactBusyBytes);
    d.reboot();
    TEST_ASSERT_UINT64_WITHIN(31000, 100ULL * 3600 * 1000, d.app->elapsedMs());
}

void test_storage_failure_is_visible() {
    Device d;
    d.flash.failWrites = true;
    d.click();
    d.run(1000);
    TEST_ASSERT_EQUAL_STRING("! STORAGE ERROR", d.app->screen().line1.c_str());
    d.flash.failWrites = false;
    d.run(10000);
    TEST_ASSERT_EQUAL_STRING("", d.app->screen().line1.c_str());
}

void test_result_ids_are_unique() {
    Device d;
    std::set<std::string> ids;
    for (int i = 0; i < 20; ++i) {
        d.click();
        d.hold();
        d.click();
        ids.insert(d.lastResult().id);
    }
    TEST_ASSERT_EQUAL_size_t(20, ids.size());
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_start_pause_resume_finish_ok);
    RUN_TEST(test_time_is_measured_from_press_to_press);
    RUN_TEST(test_long_press_finishes_from_running_and_from_paused);
    RUN_TEST(test_one_press_never_does_two_things);
    RUN_TEST(test_arrows_do_nothing_during_a_session);
    RUN_TEST(test_power_loss_restores_the_last_checkpoint_as_paused);
    RUN_TEST(test_recovered_session_can_be_finished_directly);
    RUN_TEST(test_results_survive_a_reboot);
    RUN_TEST(test_wall_clock_is_metadata_only);
    RUN_TEST(test_pause_across_a_reboot_is_measured_when_the_time_is_known);
    RUN_TEST(test_countdown);
    RUN_TEST(test_settings_survive_a_reboot);
    RUN_TEST(test_every_menu_page);
    RUN_TEST(test_history_shows_the_newest_first);
    RUN_TEST(test_start_from_the_menu);
    RUN_TEST(test_sync_after_finish_and_not_while_running);
    RUN_TEST(test_a_hanging_sync_does_not_disturb_the_stopwatch);
    RUN_TEST(test_empty_battery_saves_and_asks_for_shutdown);
    RUN_TEST(test_empty_battery_cancels_a_countdown);
    RUN_TEST(test_usb_without_battery_never_shuts_down);
    RUN_TEST(test_marathon_of_100_hours);
    RUN_TEST(test_storage_failure_is_visible);
    RUN_TEST(test_result_ids_are_unique);
    return UNITY_END();
}
