// Button handling without any hardware: raw pin levels plus timestamps go in, events come out.
#pragma once

#include <cstdint>
#include <functional>

namespace msp {

enum class ButtonId : uint8_t { Big = 0, Up = 1, Down = 2 };
constexpr size_t kButtonCount = 3;

enum class ButtonEventType : uint8_t { Press, Release, ShortClick, LongPress, Repeat };

struct ButtonEvent {
    ButtonId id;
    ButtonEventType type;
    uint64_t atMs;         // when it happened
    uint64_t pressedAtMs;  // when the button went down; this is what the stopwatch uses as "the moment"
};

// Learns the level of an untouched button during the first ~200 ms after boot.
// This makes NO and NC contacts, and modules of either polarity, work without configuration.
// The price: nobody may hold a button while the device is being switched on.
class IdleLevelDetector {
public:
    void addSample(bool level);
    bool idleLevel() const { return high_ >= low_; }
    // False when the level changed while sampling: a bouncing contact, or somebody touched the button.
    bool isStable() const { return high_ == 0 || low_ == 0; }

private:
    unsigned high_ = 0;
    unsigned low_ = 0;
};

struct ButtonTiming {
    uint32_t debounceMs = 40;
    uint32_t longPressMs = 1500;
    uint32_t repeatDelayMs = 500;     // hold this long before auto-repeat starts...
    uint32_t repeatIntervalMs = 150;  // ...then one Repeat per interval. 0 disables auto-repeat.
};

class ButtonDetector {
public:
    using Sink = std::function<void(const ButtonEvent&)>;

    ButtonDetector(ButtonId id, bool idleLevel, ButtonTiming timing = {});

    // Feed the current raw level. Call it on every level change (with the time of the change) and also
    // regularly in between, because long press and repeat are produced by the passing of time.
    void update(bool level, uint64_t nowMs, const Sink& sink);

    bool isPressed() const { return pressed_; }
    bool idleLevel() const { return idleLevel_; }

private:
    void advance(uint64_t nowMs, const Sink& sink);
    void commit(uint64_t atMs, const Sink& sink);
    void emitHoldEvents(uint64_t untilMs, const Sink& sink);

    ButtonId id_;
    bool idleLevel_;
    ButtonTiming timing_;

    bool pressed_ = false;     // debounced state
    bool rawPressed_ = false;  // last raw state
    uint64_t rawSinceMs_ = 0;  // when the raw state last changed
    uint64_t pressedAtMs_ = 0;
    uint64_t nextRepeatMs_ = 0;
    bool longFired_ = false;
    uint64_t lastUpdateMs_ = 0;
};

}  // namespace msp
