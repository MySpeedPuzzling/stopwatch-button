// Hardware test: checks one part of the device after the other. Flash this first (`make flash-hwtest`).
//
// Nothing here may depend on a part that has not been tested yet. So every step is described on the serial
// console as well as on the display, and everything can be controlled from the keyboard.
#include <Arduino.h>
#include <WiFi.h>
#include <Wire.h>
#include <esp_system.h>

#include <algorithm>
#include <string>

#include "../common/BuildInfo.h"
#include "../platform/BatteryAdc.h"
#include "../platform/ButtonInputs.h"
#include "../platform/DeviceConfig.h"
#include "../platform/LedRing.h"
#include "../platform/OledDisplay.h"
#include "../platform/Pins.h"
#include "msp/BatteryEstimator.h"

namespace {

using msp::ButtonId;

OledDisplay display0(0);
OledDisplay display2(2);
OledDisplay* display = MSP_OLED_VARIANT == 2 ? &display2 : &display0;
int displayVariant = MSP_OLED_VARIANT;
LedRing ring;
ButtonInputs buttons;

constexpr const char* kButtonNames[msp::kButtonCount] = {"BIG", "UP", "DOWN"};

// ---------------------------------------------------------------------------------------------- helpers

const char* resetReasonName(esp_reset_reason_t reason) {
    switch (reason) {
        case ESP_RST_POWERON:
            return "power on (normal)";
        case ESP_RST_EXT:
            return "reset pin";
        case ESP_RST_SW:
            return "software restart";
        case ESP_RST_PANIC:
            return "CRASH - please report this";
        case ESP_RST_BROWNOUT:
            return "BROWNOUT - the supply voltage dropped, see docs/FIRST-FLASH.md";
        case ESP_RST_INT_WDT:
        case ESP_RST_TASK_WDT:
        case ESP_RST_WDT:
            return "WATCHDOG - please report this";
        default:
            return "other";
    }
}

void showLines(const std::string& title, std::initializer_list<std::string> lines) {
    msp::ScreenModel screen;
    screen.kind = msp::ScreenKind::Message;
    screen.title = title;
    for (const std::string& line : lines) {
        screen.rows.push_back({line, ""});
    }
    display->show(screen);
}

msp::LedFrame filled(msp::Rgb color) {
    msp::LedFrame frame;
    frame.fill(color);
    return frame;
}

constexpr uint8_t kOn = msp::kLedChannelCap;

// ------------------------------------------------------------------------------------------------- steps
// `enter` runs once when the step begins, `tick` all the time with the milliseconds since then.

void enterBanner() {
    Serial.printf("  Firmware      %s (%s)\n", kFirmwareVersion, kGitHash);
    Serial.printf("  Device id     %s\n", deviceId().c_str());
    Serial.printf("  Chip          %s, revision %d, %d MHz\n", ESP.getChipModel(),
                  static_cast<int>(ESP.getChipRevision()), static_cast<int>(ESP.getCpuFreqMHz()));
    Serial.printf("  Flash         %u MB (expected: 4)\n",
                  static_cast<unsigned>(ESP.getFlashChipSize() / 1048576));
    Serial.printf("  Free memory   %u KB\n", static_cast<unsigned>(ESP.getFreeHeap() / 1024));
    Serial.printf("  Last restart  %s\n", resetReasonName(esp_reset_reason()));
    showLines("Hardware test", {std::string("Version ") + kFirmwareVersion, deviceId(), "Press big button or",
                                "Enter for next step"});
}

void enterI2cScan() {
    Wire.begin(pins::kDisplaySda, pins::kDisplayScl, 100000);
    Wire.setTimeOut(20);
    int found = 0;
    for (uint8_t address = 0x08; address < 0x78; ++address) {
        Wire.beginTransmission(address);
        if (Wire.endTransmission() == 0) {
            ++found;
            Serial.printf("  Found a device at 0x%02X%s\n", address, address == 0x3C ? " (the display)" : "");
        }
    }
    Wire.end();
    if (found == 0) {
        Serial.println(
            "  Nothing found. THIS IS EXPECTED: the display does not answer until its D2 pads are bridged.");
    }
    // The scan used the display's wires for its own purposes, so start the display again.
    display->begin();
    showLines("I2C scan",
              {found ? "Found: " + std::to_string(found) : "Nothing found.", found ? "" : "That is OK!"});
}

void drawDisplayPattern(uint32_t phase) {
    U8G2& g = display->u8g2();
    g.clearBuffer();
    g.setDrawColor(1);
    g.setFontMode(1);
    switch (phase) {
        case 0:  // borders and corners: shows whether the picture is shifted
            g.drawFrame(0, 0, 128, 64);
            g.drawLine(0, 0, 127, 63);
            g.drawLine(0, 63, 127, 0);
            g.drawDisc(64, 32, 12);
            break;
        case 1:  // every pixel on
            g.drawBox(0, 0, 128, 64);
            break;
        case 2:  // chessboard
            for (int y = 0; y < 8; ++y) {
                for (int x = y % 2; x < 16; x += 2) {
                    g.drawBox(x * 8, y * 8, 8, 8);
                }
            }
            break;
        default:  // big digits, as in the stopwatch
            g.setFont(u8g2_font_logisoso26_tn);
            g.drawStr(3, 40, "12:34:56");
            g.setFont(u8g2_font_5x7_tf);
            g.drawStr(20, 58, displayVariant == 2 ? "SSD1309 NONAME2" : "SSD1309 NONAME0");
            break;
    }
}

uint32_t displayPhase = UINT32_MAX;

void enterDisplay() {
    displayPhase = UINT32_MAX;
    Serial.printf("  Controller variant now: SSD1309 NONAME%d. Press 'v' to switch to the other one.\n",
                  displayVariant);
}

void tickDisplay(uint32_t ms) {
    const uint32_t phase = ms / 2500 % 4;
    if (phase == displayPhase) {
        return;
    }
    const bool measure = displayPhase == UINT32_MAX;
    displayPhase = phase;
    drawDisplayPattern(phase);
    if (measure) {
        const uint32_t start = millis();
        display->u8g2().sendBuffer();
        Serial.printf("  Sending one full picture takes %u ms\n", static_cast<unsigned>(millis() - start));
    }
    display->flush();
}

void toggleDisplayVariant() {
    displayVariant = displayVariant == 2 ? 0 : 2;
    display = displayVariant == 2 ? &display2 : &display0;
    display->begin();
    displayPhase = UINT32_MAX;
    Serial.printf(
        "  Switched to SSD1309 NONAME%d. If this one looks right, set -DMSP_OLED_VARIANT=%d in "
        "platformio.ini.\n",
        displayVariant, displayVariant);
}

void enterRing() {
    showLines("LED ring", {"One LED after the other,", "then red, green, blue"});
}

void tickRing(uint32_t ms) {
    constexpr uint32_t kPerLed = 200;
    constexpr uint32_t kPerColor = 1200;
    constexpr uint32_t kChase = kPerLed * msp::kLedCount;
    const uint32_t t = ms % (kChase + 3 * kPerColor);
    msp::LedFrame frame{};
    if (t < kChase) {
        frame[t / kPerLed] = {kOn, kOn, kOn};
    } else {
        const uint32_t color = (t - kChase) / kPerColor;
        frame =
            filled({static_cast<uint8_t>(color == 0 ? kOn : 0), static_cast<uint8_t>(color == 1 ? kOn : 0),
                    static_cast<uint8_t>(color == 2 ? kOn : 0)});
    }
    ring.show(frame);
}

void printIdleLevels() {
    for (size_t i = 0; i < msp::kButtonCount; ++i) {
        const auto id = static_cast<ButtonId>(i);
        Serial.printf(
            "  %-4s idle level %-4s%s%s\n", kButtonNames[i], buttons.idleLevel(id) ? "HIGH" : "LOW",
            id == ButtonId::Big ? (buttons.idleLevel(id) ? " -> NO contact" : " -> NC contact") : "",
            buttons.wasStableAtBoot(id) ? "" : "  UNSTABLE during start: loose wire, or was it touched?");
    }
}

int buttonsShown = -1;

void enterButtons() {
    buttonsShown = -1;
    printIdleLevels();
}

void tickButtons(uint32_t) {
    int state = 0;
    for (size_t i = 0; i < msp::kButtonCount; ++i) {
        state |= buttons.isPressed(static_cast<ButtonId>(i)) ? 1 << i : 0;
    }
    if (state == buttonsShown) {
        return;
    }
    buttonsShown = state;

    msp::ScreenModel screen;
    screen.kind = msp::ScreenKind::List;
    screen.status.label = "BUTTONS";
    msp::LedFrame frame{};
    for (size_t i = 0; i < msp::kButtonCount; ++i) {
        const auto id = static_cast<ButtonId>(i);
        const bool pressed = buttons.isPressed(id);
        screen.rows.push_back(
            {std::string(kButtonNames[i]) + (buttons.idleLevel(id) ? " idle=HIGH" : " idle=LOW"),
             pressed ? "PRESSED" : "-"});
        for (size_t led = i * 5; pressed && led < i * 5 + 5; ++led) {
            frame[led] = {static_cast<uint8_t>(i == 0 ? kOn : 0), static_cast<uint8_t>(i == 1 ? kOn : 0),
                          static_cast<uint8_t>(i == 2 ? kOn : 0)};
        }
    }
    screen.rows.push_back({"", ""});
    screen.rows.push_back({"Hold BIG 1.5 s = next", ""});
    display->show(screen);
    ring.show(frame);
}

uint32_t lastBatteryPrint = 0;

void enterBattery() {
    lastBatteryPrint = UINT32_MAX;
}

void tickBattery(uint32_t ms) {
    if (ms / 1000 == lastBatteryPrint) {
        return;
    }
    lastBatteryPrint = ms / 1000;
    const battery_adc::Reading r = battery_adc::read();
    const bool plausible = r.batteryMv >= msp::BatteryEstimator::kMinPlausibleMv &&
                           r.batteryMv <= msp::BatteryEstimator::kMaxPlausibleMv;
    char volts[32];
    snprintf(volts, sizeof(volts), "%u.%02u V", static_cast<unsigned>(r.batteryMv / 1000),
             static_cast<unsigned>(r.batteryMv % 1000 / 10));
    const std::string percent =
        plausible ? std::to_string(msp::BatteryEstimator::percentFromMillivolts(r.batteryMv)) + " %"
                  : "no battery?";
    Serial.printf("  Pin GPIO2: %4u mV   battery: %s   %s\n", static_cast<unsigned>(r.pinMv), volts,
                  percent.c_str());
    showLines("Battery", {volts, percent});
}

bool wifiScanning = false;

void enterWifi() {
    showLines("Wi-Fi scan", {"Searching..."});
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    WiFi.scanNetworks(true);  // in the background
    wifiScanning = true;
}

void tickWifi(uint32_t) {
    if (!wifiScanning) {
        return;
    }
    const int found = WiFi.scanComplete();
    if (found == WIFI_SCAN_RUNNING) {
        return;
    }
    wifiScanning = false;
    if (found < 0) {
        Serial.println("  The scan FAILED. Press 'r' to repeat it.");
        showLines("Wi-Fi scan", {"FAILED"});
        return;
    }
    Serial.printf("  %d network(s) found, strongest first:\n", found);
    const std::string wanted = loadDeviceConfig().wifiSsid;
    bool wantedFound = false;
    for (int i = 0; i < found; ++i) {
        const std::string name = WiFi.SSID(i).c_str();
        wantedFound = wantedFound || name == wanted;
        if (i < 10) {
            Serial.printf("    %4d dBm  %s\n", static_cast<int>(WiFi.RSSI(i)),
                          name.empty() ? "(hidden)" : name.c_str());
        }
    }
    if (loadDeviceConfig().complete()) {
        Serial.printf("  Your network \"%s\" from secrets.h was %s\n", wanted.c_str(),
                      wantedFound ? "found." : "NOT FOUND. Is it 2.4 GHz? Is the name exact?");
    }
    const std::string best = found > 0 ? std::string(WiFi.SSID(0).c_str()).substr(0, 24) : "";
    showLines("Wi-Fi scan", {std::to_string(found) + " network(s) found", best});
    WiFi.scanDelete();
}

void leaveWifi() {
    WiFi.scanDelete();
    WiFi.mode(WIFI_OFF);
}

void enterMaybeLed() {
    pinMode(pins::kMaybeLed, OUTPUT);
    showLines("Green LED?", {"Does a green LED on the", "board blink now?"});
}
void tickMaybeLed(uint32_t ms) {
    digitalWrite(pins::kMaybeLed, ms / 500 % 2 == 0 ? HIGH : LOW);
}
void leaveMaybeLed() {
    pinMode(pins::kMaybeLed, INPUT);
}

struct Step {
    const char* title;
    const char* expect;
    const char* otherwise;
    void (*enter)();
    void (*tick)(uint32_t ms);
    void (*leave)();
};

constexpr Step kSteps[] = {
    {"Start", "chip ESP32-C3, 4 MB flash, and a welcome text on the display.",
     "If you can read this, the board itself works. A dark display is examined in step 3.", enterBanner,
     nullptr, nullptr},
    {"I2C scan", "most likely 'Nothing found'. That is NORMAL for this display.",
     "Nothing can fail here. Continue with step 3, which is the real display test.", enterI2cScan, nullptr,
     nullptr},
    {"Display",
     "four pictures in turn: a frame with a cross and a disc, all white, a chessboard, and 12:34:56.\n"
     "           The frame must touch all four edges.",
     "Garbage or shifted: press 'v'. Dark: check SDA=18, SCL=19, 3V3 and GND. Send a photo of the display.",
     enterDisplay, tickDisplay, nullptr},
    {"LED ring",
     "a white dot running once around the ring, then all red, all green, all blue. Rather dim: that is "
     "intended.",
     "Dark: check DI=7, 3V3, GND, and that you used DI, not DO. Flicker or wrong colours: write down which.",
     enterRing, tickRing, nullptr},
    {"Buttons", "each button shows PRESSED only while you press it, and a part of the ring lights up.",
     "The wrong way round: it was held during start, so switch OFF and ON. No reaction: check its wires.\n"
     "           Copy the 'idle level' lines above into HARDWARE.md.",
     enterButtons, tickButtons, nullptr},
    {"Battery", "3.3 to 4.2 V with a battery. Without one, any value is possible.",
     "Compare it with a multimeter. More than 0.1 V difference: write down both values.", enterBattery,
     tickBattery, nullptr},
    {"Wi-Fi", "a list of networks, including your own (2.4 GHz only).",
     "A restart at this point means that the power supply is too weak (brownout). Send the log.", enterWifi,
     tickWifi, leaveWifi},
    {"GPIO3 LED", "MAYBE a blinking green LED on the board. We do not know whether it exists.",
     "No LED blinks: that is fine, just write it down in HARDWARE.md.", enterMaybeLed, tickMaybeLed,
     leaveMaybeLed},
};
constexpr int kStepCount = sizeof(kSteps) / sizeof(kSteps[0]);
constexpr int kButtonStep = 4;

int current = 0;
uint32_t enteredAt = 0;

void printHelp() {
    Serial.println(
        "Keys: Enter or n = next step, b = back, r = repeat, 1-8 = go to step, v = other display variant, h "
        "= help");
    Serial.println("On the device: big button = next step (in the button test: hold it for 1.5 seconds)");
}

void goTo(int step) {
    if (kSteps[current].leave != nullptr) {
        kSteps[current].leave();
    }
    ring.show(msp::LedFrame{});
    current = (step + kStepCount) % kStepCount;
    const Step& s = kSteps[current];
    Serial.printf("\n===== STEP %d of %d: %s =====\n", current + 1, kStepCount, s.title);
    s.enter();
    Serial.printf("  EXPECT:  %s\n  IF NOT:  %s\n", s.expect, s.otherwise);
    Serial.println(current + 1 < kStepCount
                       ? "  Press Enter for the next step."
                       : "  This was the last step. Enter starts again. All good? Then: make flash");
    enteredAt = millis();
}

void onButton(const msp::ButtonEvent& e) {
    if (current == kButtonStep &&
        (e.type == msp::ButtonEventType::Press || e.type == msp::ButtonEventType::Release)) {
        Serial.printf("  %-4s %s\n", kButtonNames[static_cast<size_t>(e.id)],
                      e.type == msp::ButtonEventType::Press ? "PRESSED" : "released");
    }
    const auto advance =
        current == kButtonStep ? msp::ButtonEventType::LongPress : msp::ButtonEventType::ShortClick;
    if (e.id == ButtonId::Big && e.type == advance) {
        goTo(current + 1);
    }
}

void onKey(int key) {
    static int previous = 0;
    const bool secondHalfOfEnter = key == '\n' && previous == '\r';
    previous = key;
    if (secondHalfOfEnter) {
        return;
    }
    if (key == '\r' || key == '\n' || key == 'n' || key == ' ') {
        goTo(current + 1);
    } else if (key == 'b') {
        goTo(current - 1);
    } else if (key == 'r') {
        goTo(current);
    } else if (key >= '1' && key < '1' + kStepCount) {
        goTo(key - '1');
    } else if (key == 'v') {
        toggleDisplayVariant();
    } else {
        printHelp();
    }
}

}  // namespace

void setup() {
    Serial.begin(115200);
    Serial.println("\n\nMySpeedPuzzling stopwatch - HARDWARE TEST");
    buttons.begin();  // must come early: learns the idle levels
    ring.begin();
    display->begin();
    printHelp();
    goTo(0);
}

void loop() {
    buttons.poll(onButton);
    while (Serial.available() > 0) {
        onKey(Serial.read());
    }
    if (kSteps[current].tick != nullptr) {
        kSteps[current].tick(millis() - enteredAt);
    }
    vTaskDelay(1);
}
