#include "OledDisplay.h"

#include <algorithm>
#include <cstring>

#include "Pins.h"
#include "msp_display/ScreenRenderer.h"

namespace {

#if MSP_OLED_HW_I2C
U8G2_SSD1309_128X64_NONAME0_F_HW_I2C noname0(U8G2_R0, U8X8_PIN_NONE, pins::kDisplayScl, pins::kDisplaySda);
U8G2_SSD1309_128X64_NONAME2_F_HW_I2C noname2(U8G2_R0, U8X8_PIN_NONE, pins::kDisplayScl, pins::kDisplaySda);
#else
U8G2_SSD1309_128X64_NONAME0_F_SW_I2C noname0(U8G2_R0, pins::kDisplayScl, pins::kDisplaySda, U8X8_PIN_NONE);
U8G2_SSD1309_128X64_NONAME2_F_SW_I2C noname2(U8G2_R0, pins::kDisplayScl, pins::kDisplaySda, U8X8_PIN_NONE);
#endif

U8G2& select(int variant) {
    if (variant == 2) {
        return noname2;
    }
    return noname0;
}

}  // namespace

OledDisplay::OledDisplay(int variant) : u8g2_(select(variant)) {}

void OledDisplay::begin() {
    u8g2_.setI2CAddress(0x3C << 1);
    u8g2_.begin();  // initialises, clears and switches the display on
    sent_.fill(0);
}

void OledDisplay::show(const msp::ScreenModel& screen) {
    msp::renderScreen(u8g2_.getU8g2(), screen);
    flush();
}

void OledDisplay::flush() {
    const uint8_t* buffer = u8g2_.getBufferPtr();
    for (size_t row = 0; row < kRows; ++row) {
        size_t first = kTilesPerRow;
        size_t last = 0;
        for (size_t tile = 0; tile < kTilesPerRow; ++tile) {
            const size_t offset = row * kRowBytes + tile * 8;
            if (memcmp(buffer + offset, sent_.data() + offset, 8) != 0) {
                first = std::min(first, tile);
                last = tile;
            }
        }
        if (first < kTilesPerRow) {
            sendTiles(row, first, last - first + 1);
        }
    }
}

void OledDisplay::refreshNextRow() {
    sendTiles(nextRefreshRow_, 0, kTilesPerRow);
    nextRefreshRow_ = (nextRefreshRow_ + 1) % kRows;
}

void OledDisplay::sendTiles(size_t row, size_t firstTile, size_t count) {
    u8g2_.updateDisplayArea(firstTile, row, count, 1);
    const size_t offset = row * kRowBytes + firstTile * 8;
    memcpy(sent_.data() + offset, u8g2_.getBufferPtr() + offset, count * 8);
}

void OledDisplay::sleep() {
    u8g2_.setPowerSave(1);
}
