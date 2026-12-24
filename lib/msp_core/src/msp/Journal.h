// The device's memory: an append-only event log, and the state derived from it.
//
// There is deliberately only ONE file. The outbox is not stored separately, it is "every finished result
// in the log that has no ACK yet". So "the session is finished" and "the result is waiting for sync" are
// a single atomic write, and no power loss can leave one without the other.
//
// The format is described in docs/ARCHITECTURE.md.
#pragma once

#include <deque>
#include <optional>
#include <string>
#include <vector>

#include "msp/Ports.h"
#include "msp/Result.h"

namespace msp {

struct OpenSession {
    std::string id;
    std::optional<int64_t> startedAtMs;
    uint64_t elapsedMs = 0;              // at the last event or checkpoint
    bool running = false;                // false = paused
    std::optional<int64_t> lastEventAt;  // wall clock of the last event, if known
    uint32_t pauseCount = 0;
    std::vector<Pause> pauses;  // completed pauses only
};

struct HistoryEntry {
    Result result;
    bool synced = false;
};

class Journal {
public:
    static constexpr const char* kFile = "journal.log";
    static constexpr size_t kKeepSynced = 50;            // synced results kept for the history screen
    static constexpr size_t kCompactIdleBytes = 32768;   // compact when no session is running...
    static constexpr size_t kCompactBusyBytes = 131072;  // ...or, on a very long session, anyway
    static constexpr uint32_t kRetryMs = 5000;

    explicit Journal(IStorage& storage) : storage_(storage) {}

    // Rebuilds the state from flash. Call once at boot. Returns false when the log could not be read
    // completely; the journal then still records new events but never compacts, so nothing is lost.
    bool load();

    // Every change is written at once. A failed write is kept in RAM and retried by tick().
    void sessionStarted(const std::string& id, std::optional<int64_t> wallMs);
    void sessionPaused(uint64_t elapsedMs, std::optional<int64_t> wallMs);
    void sessionResumed(uint64_t elapsedMs, std::optional<int64_t> wallMs, std::optional<uint64_t> pauseMs);
    void checkpoint(uint64_t elapsedMs, std::optional<int64_t> wallMs);
    void sessionFinished(uint64_t durationMs, std::optional<int64_t> startedAtMs,
                         std::optional<int64_t> finishedAtMs);

    // Marks a result as received by the server. Unknown and repeated ids are ignored (returns false).
    bool acknowledge(const std::string& id);

    // Retries failed writes and compacts the log when it has grown.
    void tick(uint64_t nowMs);
    bool compact();

    const std::optional<OpenSession>& openSession() const { return open_; }
    const std::deque<HistoryEntry>& history() const { return history_; }  // oldest first
    std::vector<Result> pending(size_t limit, const std::string& afterId = {}) const;
    size_t pendingCount() const { return pendingCount_; }

    bool healthy() const { return unsaved_.empty() && readable_; }
    size_t corruptRecords() const { return corrupt_; }

private:
    void replay(std::string_view payload);
    void applyStart(std::string id, std::optional<int64_t> wallMs);
    void applyPause(uint64_t elapsedMs, std::optional<int64_t> wallMs);
    void applyResume(uint64_t elapsedMs, std::optional<int64_t> wallMs, std::optional<uint64_t> pauseMs);
    void applyCheckpoint(uint64_t elapsedMs, std::optional<int64_t> wallMs);
    void applyFinish(Result result, bool synced);
    bool applyAck(const std::string& id);
    void trimHistory();

    void write(std::string payload);
    bool flush();

    IStorage& storage_;
    std::optional<OpenSession> open_;
    std::deque<HistoryEntry> history_;
    size_t pendingCount_ = 0;
    std::deque<std::string> unsaved_;  // sealed lines that are not in flash yet
    bool startWithNewline_ = false;    // the file may end in a torn line: do not append to it directly
    bool readable_ = true;
    size_t corrupt_ = 0;
    size_t fileSize_ = 0;  // tracked in RAM: asking the file system on every tick would be slow
    size_t compactedSize_ = 0;
    uint64_t nextRetryMs_ = 0;
};

}  // namespace msp
