#include "msp/Stopwatch.h"

namespace msp {
namespace {
uint64_t since(uint64_t startMs, uint64_t nowMs) {
    return nowMs > startMs ? nowMs - startMs : 0;
}
}  // namespace

bool Stopwatch::beginCountdown(uint64_t atMs, uint32_t lengthMs) {
    if (state_ != StopwatchState::Idle) {
        return false;
    }
    state_ = StopwatchState::Countdown;
    segmentStartMs_ = atMs + lengthMs;
    return true;
}

bool Stopwatch::cancelCountdown() {
    if (state_ != StopwatchState::Countdown) {
        return false;
    }
    state_ = StopwatchState::Idle;
    return true;
}

bool Stopwatch::start(uint64_t atMs) {
    if (state_ != StopwatchState::Idle && state_ != StopwatchState::Countdown) {
        return false;
    }
    state_ = StopwatchState::Running;
    accumulatedMs_ = 0;
    segmentStartMs_ = atMs;
    return true;
}

bool Stopwatch::pause(uint64_t atMs) {
    if (state_ != StopwatchState::Running) {
        return false;
    }
    accumulatedMs_ += since(segmentStartMs_, atMs);
    state_ = StopwatchState::Paused;
    return true;
}

bool Stopwatch::resume(uint64_t atMs) {
    if (state_ != StopwatchState::Paused) {
        return false;
    }
    segmentStartMs_ = atMs;
    state_ = StopwatchState::Running;
    return true;
}

bool Stopwatch::finish(uint64_t atMs) {
    if (state_ == StopwatchState::Running) {
        accumulatedMs_ += since(segmentStartMs_, atMs);
    } else if (state_ != StopwatchState::Paused) {
        return false;
    }
    state_ = StopwatchState::Finished;
    return true;
}

bool Stopwatch::reset() {
    if (state_ != StopwatchState::Finished) {
        return false;
    }
    state_ = StopwatchState::Idle;
    accumulatedMs_ = 0;
    return true;
}

bool Stopwatch::restorePaused(uint64_t elapsedMs) {
    if (state_ != StopwatchState::Idle) {
        return false;
    }
    accumulatedMs_ = elapsedMs;
    state_ = StopwatchState::Paused;
    return true;
}

uint64_t Stopwatch::elapsedMs(uint64_t nowMs) const {
    switch (state_) {
        case StopwatchState::Running:
            return accumulatedMs_ + since(segmentStartMs_, nowMs);
        case StopwatchState::Paused:
        case StopwatchState::Finished:
            return accumulatedMs_;
        default:
            return 0;
    }
}

bool Stopwatch::countdownOver(uint64_t nowMs) const {
    return state_ == StopwatchState::Countdown && nowMs >= segmentStartMs_;
}

uint64_t Stopwatch::countdownRemainingMs(uint64_t nowMs) const {
    return state_ == StopwatchState::Countdown ? since(nowMs, segmentStartMs_) : 0;
}

}  // namespace msp
