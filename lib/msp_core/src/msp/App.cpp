#include "msp/App.h"

#include <algorithm>
#include <utility>

#include "msp/TimeFormat.h"
#include "msp/Uuid.h"

namespace msp {

App::App(IClock& clock, IRandom& random, IStorage& storage, ISyncTransport& transport, AppInfo info)
    : clock_(clock),
      random_(random),
      storage_(storage),
      info_(std::move(info)),
      journal_(storage),
      sync_(transport, journal_) {}

void App::begin() {
    settings_ = loadSettings(storage_);
    journal_.load();

    if (const auto& open = journal_.openSession()) {
        // The device lost power during a session. We cannot know how long it was off or whether the user
        // kept puzzling, so continue PAUSED at the last value that reached the flash.
        const uint64_t elapsed = open->elapsedMs;
        if (open->running) {
            journal_.sessionPaused(elapsed, open->lastEventAt);
        }
        stopwatch_.restorePaused(elapsed);
        recovered_ = true;
    }
    updateLedMode(clock_.monotonicMs());
}

// ----------------------------------------------------------------------------------------------- buttons

void App::onButton(const ButtonEvent& e) {
    if (e.type == ButtonEventType::Press || e.type == ButtonEventType::Release) {
        pressed_[static_cast<size_t>(e.id)] = e.type == ButtonEventType::Press;
    }
    if (shutdown_) {
        return;
    }
    if (e.id != ButtonId::Big) {
        if (e.type == ButtonEventType::Press || e.type == ButtonEventType::Repeat) {
            onNavigate(e.id);
        }
        return;
    }
    switch (e.type) {
        case ButtonEventType::Press:
            hold_ = Hold::Unused;
            onBigPress(e.atMs);
            break;
        case ButtonEventType::ShortClick:
            if (hold_ == Hold::Unused) {
                onBigClick(e.pressedAtMs);
            }
            break;
        case ButtonEventType::LongPress:
            if (hold_ != Hold::Consumed) {
                onBigLongPress();
            }
            break;
        default:
            break;
    }
}

// Starting and stopping react to the button going down, because that is the moment that counts.
void App::onBigPress(uint64_t atMs) {
    if (menu_.isOpen()) {
        return;
    }
    switch (stopwatch_.state()) {
        case StopwatchState::Idle:
            requestStart(atMs);
            hold_ = Hold::Consumed;
            break;
        case StopwatchState::Countdown:
            stopwatch_.cancelCountdown();
            hold_ = Hold::Consumed;
            break;
        case StopwatchState::Running:
            pauseSession(atMs);
            hold_ = Hold::PausedByThisPress;  // may still become "finish" when held
            break;
        case StopwatchState::Finished:
            stopwatch_.reset();
            hold_ = Hold::Consumed;
            break;
        case StopwatchState::Paused:
            break;  // resume or finish? Only the release or the long press will tell.
    }
}

void App::onBigClick(uint64_t pressedAtMs) {
    if (menu_.isOpen()) {
        perform(menu_.ok(), pressedAtMs);
    } else if (stopwatch_.state() == StopwatchState::Paused) {
        // Recognised on release, but counted from the moment the button went down.
        resumeSession(pressedAtMs);
    }
}

void App::onBigLongPress() {
    if (menu_.isOpen()) {
        menu_.back();
    } else if (stopwatch_.state() == StopwatchState::Paused) {
        // Also the way to finish from Running: that press paused the watch when it went down, so holding
        // the button never adds to the result.
        finishSession(clock_.monotonicMs());
    }
    hold_ = Hold::Consumed;
}

void App::onNavigate(ButtonId id) {
    if (!menu_.isOpen()) {
        if (stopwatch_.state() == StopwatchState::Idle) {
            menu_.open();
        }
        return;
    }
    if (id == ButtonId::Up) {
        menu_.up();
    } else {
        menu_.down(journal_.history().size());
    }
}

void App::perform(MenuAction action, uint64_t atMs) {
    switch (action) {
        case MenuAction::None:
            return;
        case MenuAction::StartStopwatch:
            requestStart(atMs);
            return;
        case MenuAction::SyncNow:
            sync_.requestNow();
            return;
        case MenuAction::CycleBrightness:
            settings_.ledLevel = static_cast<uint8_t>((settings_.ledLevel + 1) % (kMaxLedLevel + 1));
            break;
        case MenuAction::ToggleCountdown:
            settings_.countdown = !settings_.countdown;
            break;
        case MenuAction::ToggleTenths:
            settings_.tenths = !settings_.tenths;
            break;
    }
    settingsUnsaved_ = !saveSettings(storage_, settings_);
}

// ----------------------------------------------------------------------------------------------- session

void App::requestStart(uint64_t atMs) {
    if (settings_.countdown) {
        stopwatch_.beginCountdown(atMs, kCountdownMs);
    } else {
        startSession(atMs);
    }
}

void App::startSession(uint64_t atMs) {
    if (!stopwatch_.start(atMs)) {
        return;
    }
    startedAtMono_ = atMs;
    pausedAtMono_.reset();
    recovered_ = false;
    lastCheckpointMs_ = atMs;
    journal_.sessionStarted(makeUuidV4(random_), wallAt(atMs));
}

void App::pauseSession(uint64_t atMs) {
    if (!stopwatch_.pause(atMs)) {
        return;
    }
    pausedAtMono_ = atMs;
    journal_.sessionPaused(stopwatch_.elapsedMs(atMs), wallAt(atMs));
}

void App::resumeSession(uint64_t atMs) {
    if (!stopwatch_.resume(atMs)) {
        return;
    }
    std::optional<uint64_t> pauseMs;
    const auto wallNow = wallAt(atMs);
    if (pausedAtMono_) {
        pauseMs = atMs - *pausedAtMono_;
    } else if (wallNow && journal_.openSession()) {
        // The device was off in between. If the time was known then and is known now, use that.
        const int64_t pausedAt = journal_.openSession()->lastEventAt.value_or(INT64_MAX);
        if (*wallNow >= pausedAt) {
            pauseMs = static_cast<uint64_t>(*wallNow - pausedAt);
        }
    }
    pausedAtMono_.reset();
    recovered_ = false;
    lastCheckpointMs_ = atMs;
    journal_.sessionResumed(stopwatch_.elapsedMs(atMs), wallNow, pauseMs);
}

void App::finishSession(uint64_t atMs) {
    const uint64_t endedAt = pausedAtMono_.value_or(atMs);
    if (!stopwatch_.finish(atMs)) {
        return;
    }
    std::optional<int64_t> startedAt =
        journal_.openSession() ? journal_.openSession()->startedAtMs : std::nullopt;
    if (!startedAt && startedAtMono_) {
        startedAt = wallAt(*startedAtMono_);  // NTP arrived only after the start
    }
    // After a reboot the end is the last thing we know about, which is what the journal remembers.
    const std::optional<int64_t> finishedAt =
        pausedAtMono_ ? wallAt(endedAt)
                      : (journal_.openSession() ? journal_.openSession()->lastEventAt : std::nullopt);
    journal_.sessionFinished(stopwatch_.elapsedMs(atMs), startedAt, finishedAt);
    startedAtMono_.reset();
    pausedAtMono_.reset();
    recovered_ = false;
    sync_.requestNow();
}

std::optional<int64_t> App::wallAt(uint64_t monotonicMs) const {
    const auto wallNow = clock_.wallClockMs();
    if (!wallNow) {
        return std::nullopt;
    }
    return *wallNow - (static_cast<int64_t>(clock_.monotonicMs()) - static_cast<int64_t>(monotonicMs));
}

// -------------------------------------------------------------------------------------------- background

void App::onBatterySample(uint32_t batteryMv) {
    battery_.addSample(batteryMv, clock_.monotonicMs());
}

void App::tick() {
    const uint64_t now = clock_.monotonicMs();

    if (battery_.isCritical() && !shutdown_) {
        stopwatch_.cancelCountdown();
        pauseSession(now);
        shutdown_ = true;
    }
    if (stopwatch_.countdownOver(now)) {
        startSession(stopwatch_.countdownEndMs());
    }
    if (stopwatch_.state() == StopwatchState::Running && now - lastCheckpointMs_ >= kCheckpointMs) {
        lastCheckpointMs_ = now;
        journal_.checkpoint(stopwatch_.elapsedMs(now), wallAt(now));
    }
    journal_.tick(now);

    const bool timing =
        stopwatch_.state() == StopwatchState::Running || stopwatch_.state() == StopwatchState::Countdown;
    sync_.tick(now, !timing && !shutdown_, clock_.wallClockMs().has_value());
    updateLedMode(now);
}

// ----------------------------------------------------------------------------------------------- outputs

LedMode App::ledMode() const {
    if (shutdown_) {
        return LedMode::Off;
    }
    if (menu_.page() == MenuPage::HardwareTest) {
        return LedMode::Test;
    }
    switch (stopwatch_.state()) {
        case StopwatchState::Countdown:
            return LedMode::Countdown;
        case StopwatchState::Running:
            return LedMode::Running;
        case StopwatchState::Paused:
            return LedMode::Paused;
        case StopwatchState::Finished:
            return LedMode::Finished;
        case StopwatchState::Idle:
            break;
    }
    if (menu_.isOpen()) {
        return LedMode::Off;
    }
    return battery_.isLow() ? LedMode::LowBattery : LedMode::Idle;
}

void App::updateLedMode(uint64_t nowMs) {
    const LedMode mode = ledMode();
    if (mode != currentLedMode_) {
        currentLedMode_ = mode;
        ledModeSinceMs_ = nowMs;
    }
}

LedFrame App::leds() const {
    const uint64_t now = clock_.monotonicMs();
    LedInput in;
    in.mode = currentLedMode_;
    in.level = settings_.ledLevel;
    in.lowBattery = battery_.isLow();
    in.modeMs = now - ledModeSinceMs_;
    in.elapsedMs = stopwatch_.elapsedMs(now);
    return computeLeds(in);
}

StatusBar App::statusBar(std::string label) const {
    StatusBar bar;
    bar.label = std::move(label);
    bar.batteryPercent = battery_.percent();
    bar.charging = battery_.isProbablyCharging();
    bar.pending = journal_.pendingCount();
    switch (sync_.state()) {
        case SyncScheduler::State::NotConfigured:
            bar.sync = SyncIcon::Off;
            break;
        case SyncScheduler::State::UpToDate:
            bar.sync = SyncIcon::Ok;
            break;
        case SyncScheduler::State::Waiting:
            bar.sync = SyncIcon::Waiting;
            break;
        case SyncScheduler::State::Active:
            bar.sync = SyncIcon::Active;
            break;
        case SyncScheduler::State::Failed:
            bar.sync = SyncIcon::Failed;
            break;
    }
    return bar;
}

ScreenModel App::screen() const {
    if (shutdown_) {
        return shutdownScreen();
    }
    return menu_.isOpen() ? menuScreen() : timeScreen();
}

ScreenModel App::timeScreen() const {
    const uint64_t now = clock_.monotonicMs();
    const uint64_t elapsed = stopwatch_.elapsedMs(now);
    ScreenModel s;
    s.kind = ScreenKind::Time;
    s.big = formatHms(elapsed);
    s.tenths = settings_.tenths ? tenthsDigit(elapsed) : 0;

    switch (stopwatch_.state()) {
        case StopwatchState::Idle:
            s.status = statusBar("READY");
            if (!journal_.history().empty()) {
                s.line1 = "Last " + formatHms(journal_.history().back().result.durationMs);
            }
            s.line2 = "Press=start  Up/Dn=menu";
            break;
        case StopwatchState::Countdown:
            s.status = statusBar("GET READY");
            s.big = std::to_string((stopwatch_.countdownRemainingMs(now) + 999) / 1000);
            s.tenths = 0;
            s.line2 = "Press=cancel";
            break;
        case StopwatchState::Running:
            s.status = statusBar("RUNNING");
            s.line2 = "Press=pause  Hold=finish";
            break;
        case StopwatchState::Paused:
            s.status = statusBar(recovered_ ? "RECOVERED" : "PAUSED");
            s.line1 = recovered_ ? "Power was lost. Paused." : "";
            s.line2 = "Press=resume Hold=finish";
            break;
        case StopwatchState::Finished:
            s.status = statusBar("FINISHED");
            s.line1 = journal_.healthy() ? "Result saved" : "";
            s.line2 = "Press=OK";
            break;
    }
    s.bigSize = bigSizeFor(s.big.size(), s.tenths != 0);
    // Problems win over everything else on the first line.
    if (!journal_.healthy()) {
        s.line1 = "! STORAGE ERROR";
    } else if (battery_.isLow() && s.line1.empty()) {
        s.line1 = "! LOW BATTERY";
    }
    return s;
}

ScreenModel App::menuScreen() const {
    ScreenModel s;
    s.kind = ScreenKind::List;
    const auto addRow = [&s](std::string label, std::string value = "") {
        s.rows.push_back({std::move(label), std::move(value)});
    };
    // Lists longer than the display: keep only the visible rows.
    const auto scrollTo = [&s](size_t cursor, size_t total) {
        s.scrollFirst = scrollWindowStart(cursor, total);
        s.scrollTotal = total;
        s.selected = cursor - s.scrollFirst;
    };

    switch (menu_.page()) {
        case MenuPage::Closed:
            break;
        case MenuPage::Root: {
            static constexpr const char* kItems[kRootItemCount] = {
                "Start", "Last results", "Battery", "Wi-Fi / sync", "Settings", "Hardware test", "About"};
            s.status = statusBar("MENU");
            scrollTo(menu_.cursor(), kRootItemCount);
            for (size_t i = s.scrollFirst; i < kRootItemCount && s.rows.size() < kVisibleRows; ++i) {
                addRow(kItems[i]);
            }
            break;
        }
        case MenuPage::History: {
            const auto& history = journal_.history();
            s.status = statusBar("RESULTS");
            if (history.empty()) {
                addRow("No results yet");
                break;
            }
            scrollTo(std::min(menu_.cursor(), history.size() - 1), history.size());
            for (size_t i = s.scrollFirst; i < history.size() && s.rows.size() < kVisibleRows; ++i) {
                const HistoryEntry& entry = history[history.size() - 1 - i];  // newest first
                const auto when = entry.result.finishedAtMs;
                addRow(
                    formatHms(entry.result.durationMs),
                    (when ? formatUtcMinute(*when).substr(0, 10) : "no date") + (entry.synced ? " " : "*"));
            }
            break;
        }
        case MenuPage::Battery: {
            const auto mv = battery_.millivolts();
            s.status = statusBar("BATTERY");
            if (!mv) {
                addRow("Voltage", "unknown");
                addRow("No battery?");
                break;
            }
            const std::string hundredths = std::to_string(*mv % 1000 / 10);
            addRow("Voltage",
                   std::to_string(*mv / 1000) + (hundredths.size() < 2 ? ".0" : ".") + hundredths + " V");
            addRow("Charge", std::to_string(*battery_.percent()) + " %");
            addRow("Charging?", battery_.isProbablyCharging() ? "probably" : "no sign");
            break;
        }
        case MenuPage::Wifi: {
            s.status = statusBar("SYNC");
            const auto state = sync_.state();
            if (state == SyncScheduler::State::NotConfigured) {
                addRow("Not configured");
                addRow("See secrets.example.h");
                addRow("Unsynced", std::to_string(journal_.pendingCount()));
                break;
            }
            addRow("Wi-Fi", info_.network.substr(0, 17));
            addRow("Unsynced", std::to_string(journal_.pendingCount()));
            std::string last = "not yet";
            if (const auto status = sync_.lastStatus()) {
                switch (*status) {
                    case SyncStatus::Ok:
                        last = "OK";
                        break;
                    case SyncStatus::NoNetwork:
                        last = "no network";
                        break;
                    case SyncStatus::ServerError:
                        last = "server error";
                        break;
                    case SyncStatus::Unauthorized:
                        last = "bad token";
                        break;
                    case SyncStatus::BadResponse:
                        last = "bad response";
                        break;
                }
            }
            addRow("Last sync", last);
            if (state == SyncScheduler::State::Active) {
                addRow("Syncing...");
            } else if (state == SyncScheduler::State::Failed) {
                addRow("Retry in", std::to_string(sync_.nextAttemptInMs(clock_.monotonicMs()) / 1000) + " s");
            } else {
                addRow("");
            }
            addRow("Press = sync now");
            break;
        }
        case MenuPage::Settings:
            s.status = statusBar(settingsUnsaved_ ? "NOT SAVED!" : "SETTINGS");
            addRow("LED brightness", settings_.ledLevel == 0 ? "off"
                                                             : std::to_string(settings_.ledLevel) + "/" +
                                                                   std::to_string(kMaxLedLevel));
            addRow("Countdown 3-2-1", settings_.countdown ? "on" : "off");
            addRow("Show tenths", settings_.tenths ? "on" : "off");
            scrollTo(menu_.cursor(), kSettingsItemCount);
            break;
        case MenuPage::HardwareTest: {
            const auto mv = battery_.millivolts();
            const auto level = [this](ButtonId id) {
                return pressed_[static_cast<size_t>(id)] ? "PRESSED" : "-";
            };
            s.status = statusBar("HW TEST");
            addRow("Big button", level(ButtonId::Big));
            addRow("Up", level(ButtonId::Up));
            addRow("Down", level(ButtonId::Down));
            addRow("Battery", mv ? std::to_string(*mv) + " mV" : "unknown");
            addRow("Hold big button = back");
            break;
        }
        case MenuPage::About:
            s.status = statusBar("ABOUT");
            addRow("MSP Stopwatch");
            addRow("Version", info_.version);
            addRow("Git", info_.gitHash);
            addRow("Device", info_.deviceId);
            break;
    }
    return s;
}

ScreenModel App::shutdownScreen() const {
    ScreenModel s;
    s.kind = ScreenKind::Message;
    s.title = "BATTERY EMPTY";
    if (stopwatch_.state() == StopwatchState::Paused) {
        s.rows.push_back({"Session is saved.", ""});
    }
    s.rows.push_back({"Charge it, then switch", ""});
    s.rows.push_back({"it OFF and ON again.", ""});
    return s;
}

}  // namespace msp
