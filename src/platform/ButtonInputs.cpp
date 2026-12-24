#include "ButtonInputs.h"

#include <Arduino.h>

#include "Pins.h"

namespace {

constexpr uint8_t kPins[msp::kButtonCount] = {pins::kBigButton, pins::kUpButton, pins::kDownButton};

uint64_t nowMs() {
    return static_cast<uint64_t>(esp_timer_get_time()) / 1000;
}

}  // namespace

bool ButtonInputs::rawLevel(msp::ButtonId id) {
    return digitalRead(kPins[static_cast<size_t>(id)]) == HIGH;
}

void ButtonInputs::begin() {
    for (const uint8_t pin : kPins) {
        // The big button needs the pull-up. For the modules it does no harm, and it gives an unconnected
        // wire a defined level.
        pinMode(pin, INPUT_PULLUP);
    }
    delay(10);  // let the pull-ups charge the wires

    std::array<msp::IdleLevelDetector, msp::kButtonCount> idle;
    for (int i = 0; i < 100; ++i) {
        for (size_t b = 0; b < msp::kButtonCount; ++b) {
            idle[b].addSample(digitalRead(kPins[b]) == HIGH);
        }
        delay(2);
    }
    for (size_t b = 0; b < msp::kButtonCount; ++b) {
        const auto id = static_cast<msp::ButtonId>(b);
        msp::ButtonTiming timing;
        if (id == msp::ButtonId::Big) {
            timing.repeatIntervalMs = 0;
        }
        detectors_[b].emplace(id, idle[b].idleLevel(), timing);
        stable_[b] = idle[b].isStable();
        lastLevel_[b] = idle[b].idleLevel();
        levels_[b] = idle[b].idleLevel();
    }

    esp_timer_create_args_t args = {};
    args.callback = [](void* self) { static_cast<ButtonInputs*>(self)->sample(); };
    args.arg = this;
    args.name = "buttons";
    args.skip_unhandled_events = true;
    ESP_ERROR_CHECK(esp_timer_create(&args, &timer_));
    ESP_ERROR_CHECK(esp_timer_start_periodic(timer_, kSamplePeriodUs));
}

void ButtonInputs::sample() {
    for (size_t b = 0; b < msp::kButtonCount; ++b) {
        const bool level = digitalRead(kPins[b]) == HIGH;
        if (level == lastLevel_[b]) {
            continue;
        }
        const uint32_t written = written_.load(std::memory_order_relaxed);
        if (written - read_.load(std::memory_order_acquire) >= kQueueSize) {
            return;  // full: lastLevel_ stays as it is, so the change is reported as soon as there is room
        }
        lastLevel_[b] = level;
        queue_[written % kQueueSize] = {nowMs(), static_cast<uint8_t>(b), level};
        written_.store(written + 1, std::memory_order_release);
    }
}

void ButtonInputs::poll(const msp::ButtonDetector::Sink& sink) {
    // Taken before draining: a change that arrives meanwhile must not appear to be older than "now".
    const uint64_t now = nowMs();
    const uint32_t end = written_.load(std::memory_order_acquire);
    for (uint32_t i = read_.load(std::memory_order_relaxed); i != end; ++i) {
        const Change& change = queue_[i % kQueueSize];
        levels_[change.button] = change.level;
        detectors_[change.button]->update(change.level, change.atMs, sink);
    }
    read_.store(end, std::memory_order_release);
    for (size_t b = 0; b < msp::kButtonCount; ++b) {
        detectors_[b]->update(levels_[b], now, sink);  // time passes: long press and repeat
    }
}
