#pragma once

#include <U8g2lib.h>

#include <array>

#include "msp/ScreenModel.h"

// The 2.42" SSD1309 OLED.
//
// The display never acknowledges anything (HARDWARE.md, "Display"), so this class cannot know whether it
// is there or shows the right thing. And software I2C is slow: a full frame takes a large fraction of a
// second. Hence flush() sends only the 8x8 tiles that changed, which for a ticking second is very little.
class OledDisplay {
public:
    // variant: 0 = SSD1309 NONAME0, 2 = SSD1309 NONAME2
    explicit OledDisplay(int variant);

    void begin();
    void show(const msp::ScreenModel& screen);
    void flush();  // sends the changed parts of the U8g2 buffer

    // Sends one of the eight rows again even if it did not change. Called regularly, this repairs a
    // picture that was damaged by interference, which we could not detect.
    void refreshNextRow();

    void sleep();
    U8G2& u8g2() { return u8g2_; }  // for the test patterns of the hardware test

private:
    static constexpr size_t kTilesPerRow = 16;
    static constexpr size_t kRows = 8;
    static constexpr size_t kRowBytes = kTilesPerRow * 8;

    void sendTiles(size_t row, size_t firstTile, size_t count);

    U8G2& u8g2_;
    std::array<uint8_t, kRows * kRowBytes> sent_{};  // what the display shows, as far as we know
    size_t nextRefreshRow_ = 0;
};
