#include "msp/MenuModel.h"

namespace msp {

void MenuModel::open() {
    page_ = MenuPage::Root;
    rootCursor_ = 0;
}

void MenuModel::close() {
    page_ = MenuPage::Closed;
}

size_t MenuModel::itemCount(size_t historyCount) const {
    switch (page_) {
        case MenuPage::Root:
            return kRootItemCount;
        case MenuPage::Settings:
            return kSettingsItemCount;
        case MenuPage::History:
            return historyCount;
        default:
            return 1;
    }
}

void MenuModel::up() {
    size_t& cursor = activeCursor();
    if (cursor > 0) {
        --cursor;
    }
}

void MenuModel::down(size_t historyCount) {
    size_t& cursor = activeCursor();
    if (cursor + 1 < itemCount(historyCount)) {
        ++cursor;
    }
}

MenuAction MenuModel::ok() {
    if (page_ == MenuPage::Wifi) {
        return MenuAction::SyncNow;
    }
    if (page_ == MenuPage::Settings) {
        switch (static_cast<SettingsItem>(cursor_)) {
            case SettingsItem::Brightness:
                return MenuAction::CycleBrightness;
            case SettingsItem::Countdown:
                return MenuAction::ToggleCountdown;
            case SettingsItem::Tenths:
                return MenuAction::ToggleTenths;
        }
    }
    if (page_ != MenuPage::Root) {
        return MenuAction::None;
    }
    cursor_ = 0;
    switch (static_cast<RootItem>(rootCursor_)) {
        case RootItem::Start:
            close();
            return MenuAction::StartStopwatch;
        case RootItem::History:
            page_ = MenuPage::History;
            break;
        case RootItem::Battery:
            page_ = MenuPage::Battery;
            break;
        case RootItem::Wifi:
            page_ = MenuPage::Wifi;
            break;
        case RootItem::Settings:
            page_ = MenuPage::Settings;
            break;
        case RootItem::HardwareTest:
            page_ = MenuPage::HardwareTest;
            break;
        case RootItem::About:
            page_ = MenuPage::About;
            break;
    }
    return MenuAction::None;
}

void MenuModel::back() {
    page_ = page_ == MenuPage::Root ? MenuPage::Closed : MenuPage::Root;
}

}  // namespace msp
