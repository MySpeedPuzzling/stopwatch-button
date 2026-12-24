#include "msp_display/ScreenRenderer.h"

#include <algorithm>
#include <string>

namespace msp {
namespace {

constexpr int kWidth = 128;
constexpr int kStatusBaseline = 7;
constexpr int kStatusLineY = 8;
constexpr int kBigBaseline = 40;
constexpr int kLine1Baseline = 52;
constexpr int kLine2Baseline = 63;
constexpr int kRowTop = 9;
constexpr int kRowHeight = 11;
constexpr int kScrollbarX = 126;

const uint8_t* smallFont() {
    return u8g2_font_5x7_tf;
}

// 7x7 icons, one byte per row, leftmost pixel = lowest bit.
constexpr uint8_t kIconOk[7] = {0x00, 0x40, 0x20, 0x11, 0x0A, 0x04, 0x00};       // check mark
constexpr uint8_t kIconWaiting[7] = {0x08, 0x1C, 0x2A, 0x08, 0x08, 0x08, 0x00};  // arrow up
constexpr uint8_t kIconFailed[7] = {0x00, 0x22, 0x14, 0x08, 0x14, 0x22, 0x00};   // cross
constexpr uint8_t kIconActive[7] = {0x04, 0x0E, 0x15, 0x54, 0x38, 0x10, 0x00};   // up and down
constexpr uint8_t kIconOff[7] = {0x00, 0x00, 0x00, 0x3E, 0x00, 0x00, 0x00};      // dash

const uint8_t* iconFor(SyncIcon icon) {
    switch (icon) {
        case SyncIcon::Ok:
            return kIconOk;
        case SyncIcon::Waiting:
            return kIconWaiting;
        case SyncIcon::Active:
            return kIconActive;
        case SyncIcon::Failed:
            return kIconFailed;
        case SyncIcon::Off:
            break;
    }
    return kIconOff;
}

int textWidth(u8g2_t* d, const std::string& text) {
    return u8g2_GetStrWidth(d, text.c_str());
}

void drawCentered(u8g2_t* d, int baseline, const std::string& text) {
    u8g2_DrawStr(d, std::max(0, (kWidth - textWidth(d, text)) / 2), baseline, text.c_str());
}

void drawRight(u8g2_t* d, int right, int baseline, const std::string& text) {
    u8g2_DrawStr(d, std::max(0, right - textWidth(d, text)), baseline, text.c_str());
}

void drawStatus(u8g2_t* d, const StatusBar& status) {
    u8g2_SetFont(d, smallFont());
    u8g2_DrawStr(d, 0, kStatusBaseline, status.label.c_str());

    std::string battery = status.batteryPercent ? std::to_string(*status.batteryPercent) + "%" : "--%";
    if (status.charging) {
        battery.insert(0, "+");
    }
    drawRight(d, kWidth, kStatusBaseline, battery);

    constexpr int kIconX = 92;
    u8g2_DrawXBM(d, kIconX, 0, 7, 7, iconFor(status.sync));
    if (status.pending > 0) {
        drawRight(d, kIconX - 2, kStatusBaseline, std::to_string(status.pending));
    }
    u8g2_DrawHLine(d, 0, kStatusLineY, kWidth);
}

struct BigFonts {
    const uint8_t* digits;
    const uint8_t* tenths;
};

BigFonts fontsFor(BigSize size) {
    switch (size) {
        case BigSize::Large:
            return {u8g2_font_logisoso26_tn, u8g2_font_logisoso16_tn};
        case BigSize::Medium:
            return {u8g2_font_logisoso22_tn, u8g2_font_logisoso16_tn};
        case BigSize::Small:
            break;
    }
    return {u8g2_font_logisoso18_tn, u8g2_font_logisoso16_tn};
}

std::string tenthsText(const ScreenModel& s) {
    return s.tenths ? std::string(".") + s.tenths : std::string();
}

// The digits have slightly different widths. Measuring with 8s and drawing every glyph into a fixed cell
// keeps the time from wobbling as it counts.
std::string widest(std::string text) {
    for (char& c : text) {
        c = c >= '0' && c <= '9' ? '8' : c;
    }
    return text;
}

int cellWidth(u8g2_t* d, char c) {
    return u8g2_GetGlyphWidth(d, static_cast<uint16_t>(c >= '0' && c <= '9' ? '8' : c));
}

void drawBig(u8g2_t* d, const ScreenModel& s) {
    const BigFonts fonts = fontsFor(s.bigSize);
    int x = std::max(0, (kWidth - bigTextWidth(d, s)) / 2);
    u8g2_SetFont(d, fonts.digits);
    for (const char c : s.big) {
        u8g2_DrawGlyph(d, x, kBigBaseline, static_cast<uint16_t>(c));
        x += cellWidth(d, c);
    }
    if (s.tenths) {
        u8g2_SetFont(d, fonts.tenths);
        u8g2_DrawStr(d, x, kBigBaseline, tenthsText(s).c_str());
    }
}

void drawTime(u8g2_t* d, const ScreenModel& s) {
    drawStatus(d, s.status);
    drawBig(d, s);
    u8g2_SetFont(d, smallFont());
    drawCentered(d, kLine1Baseline, s.line1);
    drawCentered(d, kLine2Baseline, s.line2);
}

void drawList(u8g2_t* d, const ScreenModel& s) {
    drawStatus(d, s.status);
    const bool scrollable = s.scrollTotal > kVisibleRows;
    const int right = scrollable ? kScrollbarX - 2 : kWidth;
    for (size_t i = 0; i < s.rows.size(); ++i) {
        const int top = kRowTop + static_cast<int>(i) * kRowHeight;
        const bool selected = s.selected && *s.selected == i;
        if (selected) {
            u8g2_SetDrawColor(d, 1);
            u8g2_DrawBox(d, 0, top + 1, right, kRowHeight - 1);
            u8g2_SetDrawColor(d, 0);
        }
        u8g2_DrawStr(d, 2, top + 9, s.rows[i].label.c_str());
        drawRight(d, right - 1, top + 9, s.rows[i].value);
        u8g2_SetDrawColor(d, 1);
    }
    if (scrollable) {
        constexpr int kTrack = 54;
        const int height =
            std::max<int>(6, kTrack * static_cast<int>(kVisibleRows) / static_cast<int>(s.scrollTotal));
        const int maxFirst = static_cast<int>(s.scrollTotal - kVisibleRows);
        const int y = kRowTop + 1 + (kTrack - height) * static_cast<int>(s.scrollFirst) / maxFirst;
        u8g2_DrawBox(d, kScrollbarX, y, 2, height);
    }
}

void drawMessage(u8g2_t* d, const ScreenModel& s) {
    u8g2_SetFont(d, u8g2_font_helvB10_tr);
    drawCentered(d, 16, s.title);
    u8g2_SetFont(d, smallFont());
    int baseline = 30;
    for (const ListRow& row : s.rows) {
        drawCentered(d, baseline, row.label);
        baseline += 11;
    }
}

}  // namespace

int bigTextWidth(u8g2_t* d, const ScreenModel& s) {
    const BigFonts fonts = fontsFor(s.bigSize);
    u8g2_SetFont(d, fonts.digits);
    int width = 0;
    for (const char c : s.big) {
        width += cellWidth(d, c);
    }
    if (s.tenths) {
        u8g2_SetFont(d, fonts.tenths);
        width += textWidth(d, widest(tenthsText(s)));
    }
    return width;
}

void renderScreen(u8g2_t* d, const ScreenModel& s) {
    u8g2_ClearBuffer(d);
    u8g2_SetDrawColor(d, 1);
    u8g2_SetFontMode(d, 1);  // transparent background
    switch (s.kind) {
        case ScreenKind::Time:
            drawTime(d, s);
            break;
        case ScreenKind::List:
            drawList(d, s);
            break;
        case ScreenKind::Message:
            drawMessage(d, s);
            break;
    }
}

}  // namespace msp
