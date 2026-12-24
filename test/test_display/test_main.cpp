// Draws with the real fonts into a real U8g2 frame buffer and looks at the pixels.
#include <unity.h>

#include <string>

#include "msp_display/ScreenRenderer.h"

using namespace msp;

namespace {

uint8_t noHardware(u8x8_t*, uint8_t, uint8_t, void*) {
    return 1;
}

struct Display {
    u8g2_t u8g2;
    Display() { u8g2_Setup_ssd1309_i2c_128x64_noname0_f(&u8g2, U8G2_R0, noHardware, noHardware); }

    bool pixel(int x, int y) { return (u8g2_GetBufferPtr(&u8g2)[y / 8 * 128 + x] >> (y % 8)) & 1; }
    bool anyPixel(int x0, int y0, int x1, int y1) {
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                if (pixel(x, y)) {
                    return true;
                }
            }
        }
        return false;
    }
};

ScreenModel timeScreen(const std::string& big, bool tenths) {
    ScreenModel s;
    s.status.label = "RUNNING";
    s.status.batteryPercent = 100;
    s.big = big;
    s.tenths = tenths ? '8' : 0;
    s.bigSize = bigSizeFor(big.size(), tenths);
    s.line1 = "Power was lost. Paused.";
    s.line2 = "Press=resume Hold=finish";
    return s;
}

void test_the_time_always_fits_the_display() {
    Display d;
    for (const char* big : {"00:00:00", "88:88:88", "99:59:59", "888:88:88", "999:59:59", "3"}) {
        for (const bool tenths : {false, true}) {
            const int width = bigTextWidth(&d.u8g2, timeScreen(big, tenths));
            TEST_ASSERT_TRUE_MESSAGE(width > 0 && width <= 128, big);
        }
    }
}

void test_the_time_is_large() {
    Display d;
    TEST_ASSERT_TRUE(bigTextWidth(&d.u8g2, timeScreen("88:88:88", false)) >= 115);
}

void test_digits_do_not_move_while_counting() {
    Display d;
    const int width = bigTextWidth(&d.u8g2, timeScreen("00:00:00", true));
    TEST_ASSERT_EQUAL_INT(width, bigTextWidth(&d.u8g2, timeScreen("11:11:11", true)));
}

void test_the_areas_do_not_overlap() {
    Display d;
    ScreenModel s = timeScreen("88:88:88", false);
    renderScreen(&d.u8g2, s);
    TEST_ASSERT_TRUE(d.anyPixel(0, 0, 60, 7));      // state
    TEST_ASSERT_TRUE(d.anyPixel(105, 0, 127, 7));   // battery
    TEST_ASSERT_FALSE(d.anyPixel(0, 9, 127, 12));   // gap above the digits
    TEST_ASSERT_TRUE(d.anyPixel(0, 14, 127, 40));   // digits
    TEST_ASSERT_FALSE(d.anyPixel(0, 41, 127, 44));  // gap below the digits
    TEST_ASSERT_TRUE(d.anyPixel(0, 45, 127, 53));
    TEST_ASSERT_TRUE(d.anyPixel(0, 56, 127, 63));
}

void test_full_status_bar_does_not_collide() {
    Display d;
    ScreenModel s;
    s.status.label = "WWWWWWWWWWW";  // 11 characters, the maximum
    s.status.batteryPercent = 100;
    s.status.charging = true;
    s.status.pending = 999;
    s.status.sync = SyncIcon::Failed;
    renderScreen(&d.u8g2, s);
    TEST_ASSERT_FALSE(d.anyPixel(55, 0, 74, 7));
    TEST_ASSERT_FALSE(d.anyPixel(99, 0, 102, 7));
}

void test_widest_lines_fit() {
    Display d;
    u8g2_SetFont(&d.u8g2, u8g2_font_5x7_tf);
    TEST_ASSERT_TRUE(u8g2_GetStrWidth(&d.u8g2, std::string(kMaxLineChars, 'W').c_str()) <= 126);
}

void test_selected_row_is_inverted() {
    Display d;
    ScreenModel s;
    s.kind = ScreenKind::List;
    s.rows = {{"One", ""}, {"Two", "on"}};
    s.selected = 1;
    renderScreen(&d.u8g2, s);
    TEST_ASSERT_FALSE(d.pixel(60, 14));
    TEST_ASSERT_TRUE(d.pixel(60, 25));
}

void test_scrollbar_moves_to_the_end() {
    Display d;
    ScreenModel s;
    s.kind = ScreenKind::List;
    s.rows.assign(kVisibleRows, {"Row", ""});
    s.scrollTotal = 51;
    renderScreen(&d.u8g2, s);
    TEST_ASSERT_TRUE(d.pixel(127, 10));
    TEST_ASSERT_FALSE(d.pixel(127, 62));
    s.scrollFirst = 46;
    renderScreen(&d.u8g2, s);
    TEST_ASSERT_FALSE(d.pixel(127, 10));
    TEST_ASSERT_TRUE(d.pixel(127, 62));
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_the_time_always_fits_the_display);
    RUN_TEST(test_the_time_is_large);
    RUN_TEST(test_digits_do_not_move_while_counting);
    RUN_TEST(test_the_areas_do_not_overlap);
    RUN_TEST(test_full_status_bar_does_not_collide);
    RUN_TEST(test_widest_lines_fit);
    RUN_TEST(test_selected_row_is_inverted);
    RUN_TEST(test_scrollbar_moves_to_the_end);
    return UNITY_END();
}
