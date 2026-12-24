#include "msp/Buttons.h"

#include <algorithm>

namespace msp {

void IdleLevelDetector::addSample(bool level) {
    if (level) {
        ++high_;
    } else {
        ++low_;
    }
}

ButtonDetector::ButtonDetector(ButtonId id, bool idleLevel, ButtonTiming timing)
    : id_(id), idleLevel_(idleLevel), timing_(timing) {}

void ButtonDetector::update(bool level, uint64_t nowMs, const Sink& sink) {
    // Samples come from a timer and ticks from the main loop, so a sample may be a few ms "late".
    nowMs = std::max(nowMs, lastUpdateMs_);
    lastUpdateMs_ = nowMs;

    // First settle everything that happened with the previous level up to now...
    advance(nowMs, sink);

    // ...and only then look at the new one.
    const bool rawPressed = level != idleLevel_;
    if (rawPressed != rawPressed_) {
        rawPressed_ = rawPressed;
        rawSinceMs_ = nowMs;
    }
}

void ButtonDetector::advance(uint64_t nowMs, const Sink& sink) {
    const bool changePending = rawPressed_ != pressed_;
    const bool settled = changePending && nowMs - rawSinceMs_ >= timing_.debounceMs;

    // While a release is pending, the button was physically down only until rawSinceMs_.
    emitHoldEvents(changePending ? rawSinceMs_ : nowMs, sink);
    if (settled) {
        commit(rawSinceMs_, sink);
        emitHoldEvents(nowMs, sink);
    }
}

void ButtonDetector::commit(uint64_t atMs, const Sink& sink) {
    pressed_ = rawPressed_;
    if (pressed_) {
        pressedAtMs_ = atMs;
        nextRepeatMs_ = atMs + timing_.repeatDelayMs;
        longFired_ = false;
        sink({id_, ButtonEventType::Press, atMs, pressedAtMs_});
        return;
    }
    sink({id_, ButtonEventType::Release, atMs, pressedAtMs_});
    if (!longFired_) {
        sink({id_, ButtonEventType::ShortClick, atMs, pressedAtMs_});
    }
}

void ButtonDetector::emitHoldEvents(uint64_t untilMs, const Sink& sink) {
    if (!pressed_) {
        return;
    }
    if (!longFired_ && untilMs >= pressedAtMs_ + timing_.longPressMs) {
        longFired_ = true;
        sink({id_, ButtonEventType::LongPress, pressedAtMs_ + timing_.longPressMs, pressedAtMs_});
    }
    if (timing_.repeatIntervalMs > 0 && untilMs >= nextRepeatMs_) {
        // At most one per call: after a stall the user must not see a burst of queued repeats.
        sink({id_, ButtonEventType::Repeat, nextRepeatMs_, pressedAtMs_});
        nextRepeatMs_ = untilMs + timing_.repeatIntervalMs;
    }
}

}  // namespace msp
