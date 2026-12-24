#pragma once

#include <cstdint>

namespace msp {

enum class StopwatchState : uint8_t { Idle, Countdown, Running, Paused, Finished };

// The stopwatch state machine. It knows nothing about buttons, storage or displays.
//
// Every transition takes the moment it happened, because the caller often learns about it later (a click
// is recognised after debouncing). Illegal transitions return false and change nothing.
class Stopwatch {
public:
    bool beginCountdown(uint64_t atMs, uint32_t lengthMs);  // Idle -> Countdown
    bool cancelCountdown();                                 // Countdown -> Idle
    bool start(uint64_t atMs);                              // Idle or Countdown -> Running
    bool pause(uint64_t atMs);                              // Running -> Paused
    bool resume(uint64_t atMs);                             // Paused -> Running
    bool finish(uint64_t atMs);                             // Running or Paused -> Finished
    bool reset();                                           // Finished -> Idle
    bool restorePaused(uint64_t elapsedMs);                 // Idle -> Paused, after an unexpected reboot

    StopwatchState state() const { return state_; }
    uint64_t elapsedMs(uint64_t nowMs) const;
    bool countdownOver(uint64_t nowMs) const;
    uint64_t countdownRemainingMs(uint64_t nowMs) const;
    uint64_t countdownEndMs() const { return segmentStartMs_; }

private:
    StopwatchState state_ = StopwatchState::Idle;
    uint64_t accumulatedMs_ = 0;   // time from completed segments
    uint64_t segmentStartMs_ = 0;  // start of the running segment (Countdown: when it will start)
};

}  // namespace msp
