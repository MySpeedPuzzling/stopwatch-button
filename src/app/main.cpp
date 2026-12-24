// The stopwatch firmware. Only wiring: every decision is made in lib/msp_core (start with App.h).
#include <Arduino.h>
#include <esp_sleep.h>
#include <esp_system.h>

#include "../common/BuildInfo.h"
#include "../platform/BatteryAdc.h"
#include "../platform/ButtonInputs.h"
#include "../platform/DeviceConfig.h"
#include "../platform/DeviceStorage.h"
#include "../platform/EspClock.h"
#include "../platform/EspRandom.h"
#include "../platform/LedRing.h"
#include "../platform/OledDisplay.h"
#include "../platform/WifiSyncTransport.h"
#include "msp/App.h"
#include "msp/TimeFormat.h"
#include "msp_posix/FileStorage.h"

// The default of 8 KB would probably do. RAM is plentiful, and a stack overflow is hard to debug.
SET_LOOP_TASK_STACK_SIZE(16 * 1024);

namespace {

constexpr uint32_t kFrameMs = 60;  // about 16 frames per second
constexpr uint32_t kBatteryMs = 1000;
constexpr uint32_t kRefreshRowMs = 1000;
constexpr uint32_t kShutdownMessageMs = 8000;

EspClock deviceClock;
EspRandom deviceRandom;
ButtonInputs buttons;
OledDisplay display(MSP_OLED_VARIANT);
LedRing ring;
msp::FileStorage storage(device_storage::kMountPoint);
const DeviceConfig config = loadDeviceConfig();
WifiSyncTransport transport(config, deviceId(), kFirmwareVersion);
msp::App app(deviceClock, deviceRandom, storage, transport,
             {kFirmwareVersion, kGitHash, deviceId(), config.wifiSsid});

// True once per period. Keeps the main loop free of delays.
class Every {
public:
    explicit Every(uint32_t periodMs) : periodMs_(periodMs) {}
    bool due(uint64_t nowMs) {
        if (nowMs < next_) {
            return false;
        }
        next_ = nowMs + periodMs_;
        return true;
    }

private:
    uint32_t periodMs_;
    uint64_t next_ = 0;
};

const char* stateName(msp::StopwatchState state) {
    switch (state) {
        case msp::StopwatchState::Idle:
            return "IDLE";
        case msp::StopwatchState::Countdown:
            return "COUNTDOWN";
        case msp::StopwatchState::Running:
            return "RUNNING";
        case msp::StopwatchState::Paused:
            return "PAUSED";
        case msp::StopwatchState::Finished:
            return "FINISHED";
    }
    return "?";
}

void logStateChanges() {
    static auto last = msp::StopwatchState::Idle;
    if (app.state() != last) {
        last = app.state();
        Serial.printf("[app] %s at %s, %u result(s) not synced\n", stateName(last),
                      msp::formatHms(app.elapsedMs()).c_str(),
                      static_cast<unsigned>(app.journal().pendingCount()));
    }
}

void render() {
    static msp::ScreenModel shown;
    static bool first = true;
    msp::ScreenModel screen = app.screen();
    if (first || screen != shown) {
        first = false;
        display.show(screen);
        shown = std::move(screen);
    }
    ring.show(app.leds());
}

// The very first start formats the file system, which takes a few seconds.
void showStartScreen() {
    msp::ScreenModel screen;
    screen.kind = msp::ScreenKind::Message;
    screen.title = "MSP Stopwatch";
    screen.rows.push_back({std::string("Version ") + kFirmwareVersion, ""});
    screen.rows.push_back({"Starting...", ""});
    display.show(screen);
}

[[noreturn]] void shutDown() {
    Serial.println("[app] battery empty: everything is saved, going to deep sleep");
    Serial.flush();
    display.sleep();
    ring.show(msp::LedFrame{});
    esp_deep_sleep_start();  // no wake-up source: only switching OFF and ON brings the device back
}

}  // namespace

void setup() {
    Serial.begin(115200);
    Serial.printf("\n\nMSP stopwatch %s (%s), device %s, reset reason %d\n", kFirmwareVersion, kGitHash,
                  deviceId().c_str(), static_cast<int>(esp_reset_reason()));

    deviceRandom.begin();
    buttons.begin();
    ring.begin();
    display.begin();
    showStartScreen();
    device_storage::mount();
    app.begin();
    transport.begin();

    const msp::Journal& journal = app.journal();
    Serial.printf("[app] %u result(s) in history, %u not synced, %u damaged record(s) skipped\n",
                  static_cast<unsigned>(journal.history().size()),
                  static_cast<unsigned>(journal.pendingCount()),
                  static_cast<unsigned>(journal.corruptRecords()));
    if (app.recovered()) {
        Serial.printf("[app] power was lost during a session: restored as PAUSED at %s\n",
                      msp::formatHms(app.elapsedMs()).c_str());
    }
    if (!config.complete()) {
        Serial.println("[sync] not configured (no include/secrets.h): working offline");
    }
}

void loop() {
    static Every frame(kFrameMs);
    static Every battery(kBatteryMs);
    static Every refresh(kRefreshRowMs);
    static uint64_t shutdownAt = 0;

    const uint64_t now = deviceClock.monotonicMs();
    buttons.poll([](const msp::ButtonEvent& event) { app.onButton(event); });
    if (battery.due(now)) {
        app.onBatterySample(battery_adc::read().batteryMv);
    }
    app.tick();
    logStateChanges();
    if (frame.due(now)) {
        render();
    }
    if (refresh.due(now)) {
        display.refreshNextRow();
    }
    if (app.shutdownRequested()) {
        if (shutdownAt == 0) {
            shutdownAt = now + kShutdownMessageMs;
        } else if (now >= shutdownAt) {
            shutDown();
        }
    }
    vTaskDelay(1);  // give the CPU to the other tasks for one tick (1 ms); the loop itself never waits
}
