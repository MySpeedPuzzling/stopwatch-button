#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace msp {

struct Pause {
    uint64_t atElapsedMs = 0;            // stopwatch reading when the pause began
    std::optional<uint64_t> durationMs;  // unknown when the device was off during the pause

    bool operator==(const Pause& o) const {
        return atElapsedMs == o.atElapsedMs && durationMs == o.durationMs;
    }
};

// Pauses beyond this many are still counted, but their details are not kept (bounded RAM and flash).
constexpr size_t kMaxPauseDetails = 32;

struct Result {
    std::string id;  // UUID v4, created at START. Makes syncing idempotent.
    uint64_t durationMs = 0;
    std::optional<int64_t> startedAtMs;   // wall clock, unknown without NTP
    std::optional<int64_t> finishedAtMs;  // wall clock, unknown without NTP
    uint32_t pauseCount = 0;
    std::vector<Pause> pauses;

    bool operator==(const Result& o) const {
        return id == o.id && durationMs == o.durationMs && startedAtMs == o.startedAtMs &&
               finishedAtMs == o.finishedAtMs && pauseCount == o.pauseCount && pauses == o.pauses;
    }
};

}  // namespace msp
