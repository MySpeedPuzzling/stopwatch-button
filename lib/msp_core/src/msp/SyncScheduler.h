// Decides WHEN to talk to the server and what to do with the answer. HOW is the transport's business:
// Wi-Fi + HTTP today, a radio link later.
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "msp/Journal.h"
#include "msp/Result.h"

namespace msp {

enum class SyncStatus : uint8_t { Ok, NoNetwork, ServerError, Unauthorized, BadResponse };

struct SyncOutcome {
    SyncStatus status = SyncStatus::NoNetwork;
    std::vector<std::string> acknowledged;  // stored by the server, now or earlier (duplicates)
    std::vector<std::string> rejected;      // refused by the server; kept on the device
};

// Delivers a batch in the background. Neither call may block.
class ISyncTransport {
public:
    virtual ~ISyncTransport() = default;
    virtual bool configured() const = 0;
    // Starts a job. An empty batch means "just connect and set the clock". False when still busy.
    virtual bool begin(const std::vector<Result>& batch) = 0;
    // The outcome of the finished job, exactly once; nothing while it is still running.
    virtual std::optional<SyncOutcome> poll() = 0;
};

class SyncScheduler {
public:
    static constexpr size_t kBatchSize = 10;
    static constexpr uint32_t kFirstRetryMs = 10000;
    static constexpr uint32_t kMaxRetryMs = 1800000;      // 30 minutes
    static constexpr uint32_t kClockRefreshMs = 3600000;  // retry NTP hourly if it did not work

    enum class State : uint8_t { NotConfigured, UpToDate, Waiting, Active, Failed };

    SyncScheduler(ISyncTransport& transport, Journal& journal) : transport_(transport), journal_(journal) {}

    // `mayStart` is false while the stopwatch runs: no radio peaks during a solve. A job that has already
    // started is always completed.
    void tick(uint64_t nowMs, bool mayStart, bool clockIsSet);

    // Forget the backoff and try as soon as possible (new result, or "sync now" in the menu).
    void requestNow();

    State state() const;
    std::optional<SyncStatus> lastStatus() const { return lastStatus_; }
    unsigned failures() const { return failures_; }
    uint32_t nextAttemptInMs(uint64_t nowMs) const;

    static uint32_t backoffMs(unsigned failures);

private:
    void handle(const SyncOutcome& outcome, uint64_t nowMs);

    ISyncTransport& transport_;
    Journal& journal_;
    bool active_ = false;
    bool requested_ = false;
    size_t batchSize_ = 0;
    std::string lastSentId_;  // the next batch starts behind this one
    unsigned failures_ = 0;
    uint64_t nextAttemptMs_ = 0;
    std::optional<SyncStatus> lastStatus_;
};

}  // namespace msp
