#pragma once

#include <cstdint>
#include <string>

namespace msp {

// Largest value the display formats. Longer durations are shown as this one (and stored correctly).
constexpr uint64_t kMaxDisplayMs = ((999ULL * 60 + 59) * 60 + 59) * 1000 + 999;

// "HH:MM:SS", hours grow to three digits from 100 h. Always rounds down, like every stopwatch.
std::string formatHms(uint64_t durationMs);

// Tenths of a second as a single digit, 0-9.
char tenthsDigit(uint64_t durationMs);

// "2026-12-24 18:05" in UTC, for the history list.
std::string formatUtcMinute(int64_t unixMs);

// "2026-12-24T18:05:09.123Z" (RFC 3339), for the sync protocol.
std::string formatRfc3339(int64_t unixMs);

}  // namespace msp
