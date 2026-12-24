// The interfaces ("ports") through which the core talks to the outside world.
// Firmware, simulator and tests each provide their own implementations ("adapters").
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string_view>

namespace msp {

class IClock {
public:
    virtual ~IClock() = default;

    // Milliseconds since boot. Never jumps and never goes backwards. All durations are measured with this.
    virtual uint64_t monotonicMs() const = 0;

    // Unix time in milliseconds, or nothing while the clock has not been set (no NTP yet).
    // Only ever used as metadata, never to compute a solving time.
    virtual std::optional<int64_t> wallClockMs() const = 0;
};

class IRandom {
public:
    virtual ~IRandom() = default;
    virtual uint32_t next() = 0;
};

// A tiny file store. Everything the device persists goes through it.
class IStorage {
public:
    // `terminated` is false when the file ends in the middle of a line (power loss during a write).
    using LineVisitor = std::function<void(std::string_view line, bool terminated)>;
    using LineSink = std::function<bool(std::string_view line)>;

    virtual ~IStorage() = default;

    // Appends bytes. When this returns true the data must already survive a power loss.
    virtual bool append(const char* name, std::string_view bytes) = 0;

    // Streams the file line by line (without '\n'). A missing file is not an error: it has no lines.
    // Returns false when the file exists but could not be read completely.
    virtual bool readLines(const char* name, const LineVisitor& visit) = 0;

    // Atomically replaces the file by the lines that `produce` writes into the sink. After a power loss
    // the file has either the complete old or the complete new content.
    virtual bool replace(const char* name, const std::function<bool(const LineSink&)>& produce) = 0;

    // File size in bytes, 0 when missing.
    virtual size_t size(const char* name) = 0;
};

}  // namespace msp
