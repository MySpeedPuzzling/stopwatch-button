// The application: connects buttons, stopwatch, journal, menu, battery, LEDs and sync.
// It has no idea what hardware it runs on; main.cpp and the simulator both drive this same class.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>

#include "msp/BatteryEstimator.h"
#include "msp/Buttons.h"
#include "msp/Journal.h"
#include "msp/LedPatterns.h"
#include "msp/MenuModel.h"
#include "msp/Ports.h"
#include "msp/ScreenModel.h"
#include "msp/Settings.h"
#include "msp/Stopwatch.h"
#include "msp/SyncScheduler.h"

namespace msp {

struct AppInfo {
    std::string version;
    std::string gitHash;
    std::string deviceId;
    std::string network;  // Wi-Fi name, shown on the sync page
};

class App {
public:
    static constexpr uint32_t kCheckpointMs = 30000;
    static constexpr uint32_t kCountdownMs = 3000;

    App(IClock& clock, IRandom& random, IStorage& storage, ISyncTransport& transport, AppInfo info);

    void begin();  // load everything from flash, restore an interrupted session
    void onButton(const ButtonEvent& event);
    void onBatterySample(uint32_t batteryMv);
    void tick();

    ScreenModel screen() const;
    LedFrame leds() const;

    // The battery is empty: everything is saved and the device should show the screen, then sleep.
    bool shutdownRequested() const { return shutdown_; }

    StopwatchState state() const { return stopwatch_.state(); }
    uint64_t elapsedMs() const { return stopwatch_.elapsedMs(clock_.monotonicMs()); }
    bool recovered() const { return recovered_; }
    const Journal& journal() const { return journal_; }
    const Settings& settings() const { return settings_; }

private:
    // What the current press of the big button has already done. Decides what its release or long press
    // may still do, so that one press never triggers two things.
    enum class Hold : uint8_t { Unused, Consumed, PausedByThisPress };

    void onBigPress(uint64_t atMs);
    void onBigClick(uint64_t pressedAtMs);
    void onBigLongPress();
    void onNavigate(ButtonId id);
    void perform(MenuAction action, uint64_t atMs);

    void requestStart(uint64_t atMs);
    void startSession(uint64_t atMs);
    void pauseSession(uint64_t atMs);
    void resumeSession(uint64_t atMs);
    void finishSession(uint64_t atMs);

    // Wall-clock time of a past moment of this boot, if the clock is set.
    std::optional<int64_t> wallAt(uint64_t monotonicMs) const;

    LedMode ledMode() const;
    void updateLedMode(uint64_t nowMs);
    StatusBar statusBar(std::string label) const;
    ScreenModel timeScreen() const;
    ScreenModel menuScreen() const;
    ScreenModel shutdownScreen() const;

    IClock& clock_;
    IRandom& random_;
    IStorage& storage_;
    AppInfo info_;

    Journal journal_;
    SyncScheduler sync_;
    Stopwatch stopwatch_;
    MenuModel menu_;
    Settings settings_;
    bool settingsUnsaved_ = false;
    BatteryEstimator battery_;

    Hold hold_ = Hold::Unused;
    std::array<bool, kButtonCount> pressed_{};
    bool recovered_ = false;
    bool shutdown_ = false;
    uint64_t lastCheckpointMs_ = 0;
    std::optional<uint64_t> startedAtMono_;  // unset when the session began before this boot
    std::optional<uint64_t> pausedAtMono_;   // unset when the pause began before this boot

    LedMode currentLedMode_ = LedMode::Off;
    uint64_t ledModeSinceMs_ = 0;
};

}  // namespace msp
