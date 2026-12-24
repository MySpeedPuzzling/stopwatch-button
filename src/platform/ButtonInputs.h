#pragma once

#include <esp_timer.h>

#include <array>
#include <atomic>
#include <optional>

#include "msp/Buttons.h"

// Reads the three buttons.
//
// The pins are sampled by a timer, not by the main loop: drawing or writing to flash can block the loop for
// a while, and a press must neither get lost nor get the wrong time. Level changes go through a small
// queue, together with the moment they happened.
class ButtonInputs {
public:
    // Learns the idle levels. Takes 200 ms, during which nobody may touch the buttons.
    void begin();

    // Delivers everything that happened since the last call. Call it from the main loop.
    void poll(const msp::ButtonDetector::Sink& sink);

    bool isPressed(msp::ButtonId id) const { return detector(id).isPressed(); }
    bool idleLevel(msp::ButtonId id) const { return detector(id).idleLevel(); }
    bool wasStableAtBoot(msp::ButtonId id) const { return stable_[static_cast<size_t>(id)]; }
    static bool rawLevel(msp::ButtonId id);

private:
    struct Change {
        uint64_t atMs;
        uint8_t button;
        bool level;
    };
    static constexpr uint32_t kSamplePeriodUs = 2000;
    static constexpr size_t kQueueSize = 128;  // power of two

    void sample();
    const msp::ButtonDetector& detector(msp::ButtonId id) const {
        return *detectors_[static_cast<size_t>(id)];
    }

    std::array<std::optional<msp::ButtonDetector>, msp::kButtonCount> detectors_;
    std::array<bool, msp::kButtonCount> stable_{};
    std::array<bool, msp::kButtonCount> lastLevel_{};  // used by the timer only
    std::array<bool, msp::kButtonCount> levels_{};     // used by poll() only
    esp_timer_handle_t timer_ = nullptr;

    // Single producer (timer), single consumer (main loop).
    std::array<Change, kQueueSize> queue_{};
    std::atomic<uint32_t> written_{0};
    std::atomic<uint32_t> read_{0};
};
