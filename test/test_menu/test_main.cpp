#include <unity.h>

#include "msp/MenuModel.h"
#include "msp/ScreenModel.h"

using namespace msp;

namespace {

void expectPage(MenuPage expected, const MenuModel& m) {
    TEST_ASSERT_EQUAL_INT(static_cast<int>(expected), static_cast<int>(m.page()));
}
void expectAction(MenuAction expected, MenuAction actual) {
    TEST_ASSERT_EQUAL_INT(static_cast<int>(expected), static_cast<int>(actual));
}

MenuModel openAt(RootItem item) {
    MenuModel m;
    m.open();
    for (size_t i = 0; i < static_cast<size_t>(item); ++i) {
        m.down(0);
    }
    return m;
}

void test_cursor_stops_at_both_ends() {
    MenuModel m;
    m.open();
    m.up();
    TEST_ASSERT_EQUAL_size_t(0, m.cursor());
    for (int i = 0; i < 50; ++i) {
        m.down(0);
    }
    TEST_ASSERT_EQUAL_size_t(kRootItemCount - 1, m.cursor());
}

void test_start_closes_the_menu() {
    MenuModel m = openAt(RootItem::Start);
    expectAction(MenuAction::StartStopwatch, m.ok());
    TEST_ASSERT_FALSE(m.isOpen());
}

void test_every_page_opens_and_back_returns_to_the_same_item() {
    const struct {
        RootItem item;
        MenuPage page;
    } cases[] = {
        {RootItem::History, MenuPage::History},
        {RootItem::Battery, MenuPage::Battery},
        {RootItem::Wifi, MenuPage::Wifi},
        {RootItem::Settings, MenuPage::Settings},
        {RootItem::HardwareTest, MenuPage::HardwareTest},
        {RootItem::About, MenuPage::About},
    };
    for (const auto& c : cases) {
        MenuModel m = openAt(c.item);
        expectAction(MenuAction::None, m.ok());
        expectPage(c.page, m);
        m.back();
        expectPage(MenuPage::Root, m);
        TEST_ASSERT_EQUAL_size_t(static_cast<size_t>(c.item), m.cursor());
        m.back();
        TEST_ASSERT_FALSE(m.isOpen());
    }
}

void test_settings_actions() {
    MenuModel m = openAt(RootItem::Settings);
    m.ok();
    expectAction(MenuAction::CycleBrightness, m.ok());
    m.down(0);
    expectAction(MenuAction::ToggleCountdown, m.ok());
    m.down(0);
    expectAction(MenuAction::ToggleTenths, m.ok());
    m.down(0);
    expectAction(MenuAction::ToggleTenths, m.ok());
    expectPage(MenuPage::Settings, m);
}

void test_history_scrolls_through_all_results() {
    MenuModel m = openAt(RootItem::History);
    m.ok();
    for (int i = 0; i < 100; ++i) {
        m.down(12);
    }
    TEST_ASSERT_EQUAL_size_t(11, m.cursor());
}

void test_empty_history() {
    MenuModel m = openAt(RootItem::History);
    m.ok();
    m.down(0);
    m.up();
    TEST_ASSERT_EQUAL_size_t(0, m.cursor());
}

void test_sync_page_ok_means_sync_now() {
    MenuModel m = openAt(RootItem::Wifi);
    m.ok();
    expectAction(MenuAction::SyncNow, m.ok());
}

void test_scroll_window_always_contains_the_cursor() {
    for (size_t total = 1; total < 20; ++total) {
        for (size_t cursor = 0; cursor < total; ++cursor) {
            const size_t first = scrollWindowStart(cursor, total);
            TEST_ASSERT_TRUE(first <= cursor && cursor < first + kVisibleRows);
            TEST_ASSERT_TRUE(total <= kVisibleRows ? first == 0 : first + kVisibleRows <= total);
        }
    }
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_cursor_stops_at_both_ends);
    RUN_TEST(test_start_closes_the_menu);
    RUN_TEST(test_every_page_opens_and_back_returns_to_the_same_item);
    RUN_TEST(test_settings_actions);
    RUN_TEST(test_history_scrolls_through_all_results);
    RUN_TEST(test_empty_history);
    RUN_TEST(test_sync_page_ok_means_sync_now);
    RUN_TEST(test_scroll_window_always_contains_the_cursor);
    return UNITY_END();
}
