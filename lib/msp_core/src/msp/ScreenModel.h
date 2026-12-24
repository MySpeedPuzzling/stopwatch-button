// What is on the display, as data. The core decides the content and layout class; a renderer (U8g2 on the
// device, ASCII in the simulator) only draws it.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace msp {

enum class SyncIcon : uint8_t { Off, Ok, Waiting, Active, Failed };

struct StatusBar {
    std::string label;  // state or page title, at most 11 characters
    std::optional<uint8_t> batteryPercent;
    bool charging = false;
    SyncIcon sync = SyncIcon::Off;
    size_t pending = 0;

    bool operator==(const StatusBar& o) const {
        return label == o.label && batteryPercent == o.batteryPercent && charging == o.charging &&
               sync == o.sync && pending == o.pending;
    }
};

struct ListRow {
    std::string label;
    std::string value;
    bool operator==(const ListRow& o) const { return label == o.label && value == o.value; }
};

enum class ScreenKind : uint8_t {
    Time,     // status bar, big digits, two small lines
    List,     // status bar, up to kVisibleRows rows
    Message,  // full-screen message: title and up to four lines
};

// Size of the big digits, chosen so that they always fit 128 px (checked in test_display).
enum class BigSize : uint8_t {
    Large,   // HH:MM:SS
    Medium,  // HHH:MM:SS, or HH:MM:SS with tenths
    Small,   // HHH:MM:SS with tenths
};
BigSize bigSizeFor(size_t characters, bool withTenths);

constexpr size_t kVisibleRows = 5;
constexpr size_t kMaxLineChars = 25;  // small font, 128 px

struct ScreenModel {
    ScreenKind kind = ScreenKind::Time;
    StatusBar status;

    std::string big;  // Time: "HH:MM:SS"
    BigSize bigSize = BigSize::Large;
    char tenths = 0;  // Time: '0'..'9', or 0 when hidden
    std::string line1;
    std::string line2;

    std::string title;               // Message
    std::vector<ListRow> rows;       // List and Message; only the visible ones
    std::optional<size_t> selected;  // List: index into rows
    size_t scrollFirst = 0;          // List: index of rows[0] in the complete list
    size_t scrollTotal = 0;          // List: length of the complete list

    bool operator==(const ScreenModel& o) const {
        return kind == o.kind && status == o.status && big == o.big && bigSize == o.bigSize &&
               tenths == o.tenths && line1 == o.line1 && line2 == o.line2 && title == o.title &&
               rows == o.rows && selected == o.selected && scrollFirst == o.scrollFirst &&
               scrollTotal == o.scrollTotal;
    }
    bool operator!=(const ScreenModel& o) const { return !(*this == o); }
};

// First visible index so that `cursor` stays roughly centred in a window of kVisibleRows.
size_t scrollWindowStart(size_t cursor, size_t total);

}  // namespace msp
