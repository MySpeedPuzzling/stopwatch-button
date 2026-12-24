#pragma once

#include <string>

#include "msp/LedPatterns.h"
#include "msp/ScreenModel.h"

// The screen as text in a box.
std::string renderAscii(const msp::ScreenModel& screen);

// The screen exactly as the device draws it, pixel by pixel. Needs a terminal at least 130 columns wide.
std::string renderPixels(const msp::ScreenModel& screen);

// The ring as 16 coloured characters. The colours are brightened, the real ring is limited to 10 %.
std::string renderRing(const msp::LedFrame& frame);

// The frame buffer as a PBM image.
std::string renderPbm(const msp::ScreenModel& screen);
