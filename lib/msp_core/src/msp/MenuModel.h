#pragma once

#include <cstddef>
#include <cstdint>

namespace msp {

enum class MenuPage : uint8_t { Closed, Root, History, Battery, Wifi, Settings, HardwareTest, About };

enum class MenuAction : uint8_t {
    None,
    StartStopwatch,
    SyncNow,
    CycleBrightness,
    ToggleCountdown,
    ToggleTenths,
};

// Root menu, in display order.
enum class RootItem : uint8_t { Start, History, Battery, Wifi, Settings, HardwareTest, About };
constexpr size_t kRootItemCount = 7;

enum class SettingsItem : uint8_t { Brightness, Countdown, Tenths };
constexpr size_t kSettingsItemCount = 3;

// Where the user is in the menu. Knows positions only; texts are produced in ScreenModel.
class MenuModel {
public:
    void open();
    void close();
    void up();
    void down(size_t historyCount);
    MenuAction ok();  // short click on the big button
    void back();      // long press on the big button

    bool isOpen() const { return page_ != MenuPage::Closed; }
    MenuPage page() const { return page_; }
    size_t cursor() const { return page_ == MenuPage::Root ? rootCursor_ : cursor_; }

private:
    size_t& activeCursor() { return page_ == MenuPage::Root ? rootCursor_ : cursor_; }
    size_t itemCount(size_t historyCount) const;

    MenuPage page_ = MenuPage::Closed;
    size_t rootCursor_ = 0;  // remembered while a sub-page is open
    size_t cursor_ = 0;
};

}  // namespace msp
