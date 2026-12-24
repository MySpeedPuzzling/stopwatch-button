#include "TerminalRenderer.h"

#include <algorithm>
#include <cstdio>

#include "msp_display/ScreenRenderer.h"

namespace {

constexpr size_t kInner = 34;

std::string pad(const std::string& left, const std::string& right = "") {
    const size_t used = left.size() + right.size();
    return left + std::string(used < kInner ? kInner - used : 0, ' ') + right;
}

std::string center(const std::string& text) {
    return std::string(text.size() < kInner ? (kInner - text.size()) / 2 : 0, ' ') + text;
}

const char* syncText(msp::SyncIcon icon) {
    switch (icon) {
        case msp::SyncIcon::Off:
            return "sync:off";
        case msp::SyncIcon::Ok:
            return "sync:ok";
        case msp::SyncIcon::Waiting:
            return "sync:wait";
        case msp::SyncIcon::Active:
            return "sync:...";
        case msp::SyncIcon::Failed:
            return "sync:FAIL";
    }
    return "";
}

uint8_t noHardware(u8x8_t*, uint8_t, uint8_t, void*) {
    return 1;
}

// Draws with the same code as the device and returns the pixels.
class Pixels {
public:
    explicit Pixels(const msp::ScreenModel& screen) {
        u8g2_Setup_ssd1309_i2c_128x64_noname0_f(&u8g2_, U8G2_R0, noHardware, noHardware);
        msp::renderScreen(&u8g2_, screen);
    }
    bool at(int x, int y) { return (u8g2_GetBufferPtr(&u8g2_)[y / 8 * 128 + x] >> (y % 8)) & 1; }

private:
    u8g2_t u8g2_{};
};

}  // namespace

std::string renderAscii(const msp::ScreenModel& s) {
    const std::string border = "+" + std::string(kInner + 2, '-') + "+\n";
    std::string out = border;
    const auto line = [&out](const std::string& text) { out += "| " + pad(text) + " |\n"; };

    if (s.kind != msp::ScreenKind::Message) {
        std::string right = s.status.pending > 0 ? std::to_string(s.status.pending) + " unsynced " : "";
        right += syncText(s.status.sync);
        right += s.status.batteryPercent ? " " + std::to_string(*s.status.batteryPercent) + "%" : " --%";
        out += "| " + pad(s.status.label, right) + " |\n" + border;
    }
    switch (s.kind) {
        case msp::ScreenKind::Time: {
            std::string big;
            for (const char c : s.big) {
                big += c;
                big += ' ';
            }
            if (s.tenths) {
                big += std::string(". ") + s.tenths;
            }
            line("");
            line(center(big));
            line("");
            line(center(s.line1));
            line(center(s.line2));
            break;
        }
        case msp::ScreenKind::List:
            for (size_t i = 0; i < msp::kVisibleRows; ++i) {
                if (i >= s.rows.size()) {
                    line("");
                    continue;
                }
                const bool selected = s.selected && *s.selected == i;
                line(pad((selected ? "> " : "  ") + s.rows[i].label, s.rows[i].value));
            }
            break;
        case msp::ScreenKind::Message:
            line("");
            line(center(s.title));
            for (size_t i = 0; i < msp::kVisibleRows; ++i) {
                line(i < s.rows.size() ? center(s.rows[i].label) : "");
            }
            break;
    }
    return out + border;
}

std::string renderPixels(const msp::ScreenModel& screen) {
    Pixels pixels(screen);
    std::string out;
    for (int y = 0; y < 64; y += 2) {
        for (int x = 0; x < 128; ++x) {
            const bool top = pixels.at(x, y);
            const bool bottom = pixels.at(x, y + 1);
            out += top ? (bottom ? "\u2588" : "\u2580") : (bottom ? "\u2584" : " ");
        }
        out += "|\n";
    }
    return out;
}

std::string renderRing(const msp::LedFrame& frame) {
    std::string out;
    for (const msp::Rgb& c : frame) {
        const auto bright = [](uint8_t v) { return std::min(255, v * 255 / msp::kLedChannelCap); };
        char cell[48];
        snprintf(cell, sizeof(cell), "\x1b[38;2;%d;%d;%dm%s\x1b[0m ", bright(c.r), bright(c.g), bright(c.b),
                 c == msp::Rgb{} ? "." : "o");
        out += cell;
    }
    return out;
}

std::string renderPbm(const msp::ScreenModel& screen) {
    Pixels pixels(screen);
    std::string out = "P1\n128 64\n";
    for (int y = 0; y < 64; ++y) {
        for (int x = 0; x < 128; ++x) {
            out += pixels.at(x, y) ? "1 " : "0 ";
        }
        out += "\n";
    }
    return out;
}
