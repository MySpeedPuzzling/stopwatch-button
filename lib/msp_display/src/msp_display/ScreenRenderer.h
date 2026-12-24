#pragma once

#include <clib/u8g2.h>

#include "msp/ScreenModel.h"

namespace msp {

// Clears the frame buffer and draws the model into it. Does not send anything to the display.
void renderScreen(u8g2_t* display, const ScreenModel& screen);

// Total width in pixels of the big digits including tenths. Exposed so that tests can check it fits.
int bigTextWidth(u8g2_t* display, const ScreenModel& screen);

}  // namespace msp
