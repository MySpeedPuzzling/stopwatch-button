#include "msp/Journal.h"

#include <algorithm>
#include <utility>

#include "msp/Record.h"

// Record types. Fields are separated by spaces, "-" means unknown.
//   S <id> <wall>                              session started
//   P <elapsed> <wall>                         paused
//   R <elapsed> <wall> <pauseMs>               resumed
//   C <elapsed> <wall>                         checkpoint while running
//   F <id> <duration> <start> <end> <pauses>   finished; complete on its own, this is the outbox entry
//   A <id>                                     acknowledged by the server
//   O <id> <start> <elapsed> <running> <wall> <pauses>   open session (written by compaction only)
// <pauses> is "<count> [<at>:<duration>,...]".

namespace msp {
namespace {

template <typename T>
std::string field(const std::optional<T>& value) {
    return value && *value >= T{0} ? std::to_string(*value) : "-";
}

std::optional<int64_t> toWall(std::optional<uint64_t> value) {
    return value ? std::optional<int64_t>(static_cast<int64_t>(*value)) : std::nullopt;
}

std::string writePauses(uint32_t count, const std::vector<Pause>& pauses) {
    std::string out = std::to_string(count);
    char separator = ' ';
    for (const Pause& pause : pauses) {
        out += separator;
        out += std::to_string(pause.atElapsedMs) + ":" + field(pause.durationMs);
        separator = ',';
    }
    return out;
}

bool readPauses(FieldReader& in, uint32_t& count, std::vector<Pause>& pauses) {
    count = static_cast<uint32_t>(in.number().value_or(0));
    if (in.failed() || in.atEnd()) {
        return !in.failed();
    }
    std::string_view list = in.text();
    while (!list.empty()) {
        const size_t comma = list.find(',');
        std::string item(list.substr(0, comma));
        list = comma == std::string_view::npos ? std::string_view{} : list.substr(comma + 1);
        std::replace(item.begin(), item.end(), ':', ' ');
        FieldReader fields(item);
        Pause pause;
        pause.atElapsedMs = fields.number().value_or(0);
        pause.durationMs = fields.number();
        if (fields.failed()) {
            return false;
        }
        pauses.push_back(pause);
    }
    return true;
}

std::string finishRecord(const Result& r) {
    return "F " + r.id + " " + std::to_string(r.durationMs) + " " + field(r.startedAtMs) + " " +
           field(r.finishedAtMs) + " " + writePauses(r.pauseCount, r.pauses);
}

std::string openRecordPayload(const OpenSession& s) {
    return "O " + s.id + " " + field(s.startedAtMs) + " " + std::to_string(s.elapsedMs) + " " +
           (s.running ? "1" : "0") + " " + field(s.lastEventAt) + " " + writePauses(s.pauseCount, s.pauses);
}

}  // namespace

// ---------------------------------------------------------------------------------------------- loading

bool Journal::load() {
    open_.reset();
    history_.clear();
    pendingCount_ = 0;
    corrupt_ = 0;
    startWithNewline_ = false;
    readable_ = storage_.readLines(kFile, [this](std::string_view line, bool terminated) {
        startWithNewline_ = !terminated;
        if (line.empty()) {
            return;
        }
        if (const auto payload = openRecord(line)) {
            replay(*payload);
        } else {
            ++corrupt_;
        }
    });
    if (!readable_) {
        startWithNewline_ = true;
    }
    fileSize_ = storage_.size(kFile);
    return readable_;
}

void Journal::replay(std::string_view payload) {
    FieldReader in(payload);
    const std::string_view type = in.text();
    if (type == "S") {
        std::string id(in.text());
        const auto wall = toWall(in.number());
        if (!in.failed()) {
            applyStart(std::move(id), wall);
            return;
        }
    } else if (type == "P" || type == "C" || type == "R") {
        const uint64_t elapsed = in.number().value_or(0);
        const auto wall = toWall(in.number());
        const auto pauseMs = type == "R" ? in.number() : std::nullopt;
        if (!in.failed()) {
            if (type == "P") {
                applyPause(elapsed, wall);
            } else if (type == "C") {
                applyCheckpoint(elapsed, wall);
            } else {
                applyResume(elapsed, wall, pauseMs);
            }
            return;
        }
    } else if (type == "F") {
        Result r;
        r.id = std::string(in.text());
        r.durationMs = in.number().value_or(0);
        r.startedAtMs = toWall(in.number());
        r.finishedAtMs = toWall(in.number());
        if (readPauses(in, r.pauseCount, r.pauses)) {
            applyFinish(std::move(r), false);
            return;
        }
    } else if (type == "A") {
        applyAck(std::string(in.text()));
        return;
    } else if (type == "O") {
        OpenSession s;
        s.id = std::string(in.text());
        s.startedAtMs = toWall(in.number());
        s.elapsedMs = in.number().value_or(0);
        s.running = in.number().value_or(0) == 1;
        s.lastEventAt = toWall(in.number());
        if (readPauses(in, s.pauseCount, s.pauses)) {
            open_ = std::move(s);
            return;
        }
    }
    ++corrupt_;
}

// ----------------------------------------------------------------------- state changes (live and replay)

void Journal::applyStart(std::string id, std::optional<int64_t> wallMs) {
    OpenSession s;
    s.id = std::move(id);
    s.startedAtMs = wallMs;
    s.lastEventAt = wallMs;
    s.running = true;
    open_ = std::move(s);
}

void Journal::applyPause(uint64_t elapsedMs, std::optional<int64_t> wallMs) {
    applyCheckpoint(elapsedMs, wallMs);
    if (open_) {
        open_->running = false;
    }
}

void Journal::applyResume(uint64_t elapsedMs, std::optional<int64_t> wallMs,
                          std::optional<uint64_t> pauseMs) {
    if (!open_) {
        return;
    }
    ++open_->pauseCount;
    if (open_->pauses.size() < kMaxPauseDetails) {
        open_->pauses.push_back({elapsedMs, pauseMs});
    }
    applyCheckpoint(elapsedMs, wallMs);
    open_->running = true;
}

void Journal::applyCheckpoint(uint64_t elapsedMs, std::optional<int64_t> wallMs) {
    if (open_) {
        open_->elapsedMs = elapsedMs;
        open_->lastEventAt = wallMs;
    }
}

void Journal::applyFinish(Result result, bool synced) {
    if (open_ && open_->id == result.id) {
        open_.reset();
    }
    const bool known = std::any_of(history_.begin(), history_.end(),
                                   [&](const HistoryEntry& e) { return e.result.id == result.id; });
    if (known) {
        return;
    }
    history_.push_back({std::move(result), synced});
    if (!synced) {
        ++pendingCount_;
    }
    trimHistory();
}

bool Journal::applyAck(const std::string& id) {
    for (HistoryEntry& entry : history_) {
        if (entry.result.id == id && !entry.synced) {
            entry.synced = true;
            --pendingCount_;
            trimHistory();
            return true;
        }
    }
    return false;
}

// Forgets the oldest results, but only ones the server has confirmed. Pending results are never dropped.
void Journal::trimHistory() {
    size_t synced = history_.size() - pendingCount_;
    for (auto it = history_.begin(); synced > kKeepSynced && it != history_.end();) {
        if (it->synced) {
            it = history_.erase(it);
            --synced;
        } else {
            ++it;
        }
    }
}

// ------------------------------------------------------------------------------------------- live events

void Journal::sessionStarted(const std::string& id, std::optional<int64_t> wallMs) {
    applyStart(id, wallMs);
    write("S " + id + " " + field(wallMs));
}

void Journal::sessionPaused(uint64_t elapsedMs, std::optional<int64_t> wallMs) {
    applyPause(elapsedMs, wallMs);
    write("P " + std::to_string(elapsedMs) + " " + field(wallMs));
}

void Journal::sessionResumed(uint64_t elapsedMs, std::optional<int64_t> wallMs,
                             std::optional<uint64_t> pauseMs) {
    applyResume(elapsedMs, wallMs, pauseMs);
    write("R " + std::to_string(elapsedMs) + " " + field(wallMs) + " " + field(pauseMs));
}

void Journal::checkpoint(uint64_t elapsedMs, std::optional<int64_t> wallMs) {
    applyCheckpoint(elapsedMs, wallMs);
    if (!unsaved_.empty() && unsaved_.back().compare(0, 2, "C ") == 0) {
        unsaved_.pop_back();  // flash is failing: only the newest checkpoint is worth keeping
    }
    write("C " + std::to_string(elapsedMs) + " " + field(wallMs));
}

void Journal::sessionFinished(uint64_t durationMs, std::optional<int64_t> startedAtMs,
                              std::optional<int64_t> finishedAtMs) {
    if (!open_) {
        return;
    }
    Result r;
    r.id = open_->id;
    r.durationMs = durationMs;
    r.startedAtMs = startedAtMs;
    r.finishedAtMs = finishedAtMs;
    r.pauseCount = open_->pauseCount;
    r.pauses = open_->pauses;
    std::string record = finishRecord(r);
    applyFinish(std::move(r), false);
    write(std::move(record));
}

bool Journal::acknowledge(const std::string& id) {
    if (!applyAck(id)) {
        return false;
    }
    write("A " + id);
    return true;
}

std::vector<Result> Journal::pending(size_t limit, const std::string& afterId) const {
    // Starts after `afterId` and wraps around, so that results the server keeps rejecting cannot block
    // the ones behind them.
    std::vector<Result> before;
    std::vector<Result> after;
    bool passed = false;
    for (const HistoryEntry& entry : history_) {
        if (!entry.synced) {
            auto& target = passed ? after : before;
            if (target.size() < limit) {
                target.push_back(entry.result);
            }
        }
        passed = passed || entry.result.id == afterId;
    }
    for (Result& r : before) {
        if (after.size() >= limit) {
            break;
        }
        after.push_back(std::move(r));
    }
    return after;
}

// --------------------------------------------------------------------------------------- flash handling

void Journal::write(std::string payload) {
    unsaved_.push_back(sealRecord(payload));
    flush();
}

bool Journal::flush() {
    while (!unsaved_.empty()) {
        const std::string bytes = (startWithNewline_ ? "\n" : "") + unsaved_.front() + "\n";
        if (!storage_.append(kFile, bytes)) {
            startWithNewline_ = true;  // part of the line may have been written
            fileSize_ = storage_.size(kFile);
            return false;
        }
        startWithNewline_ = false;
        fileSize_ += bytes.size();
        unsaved_.pop_front();
    }
    return true;
}

void Journal::tick(uint64_t nowMs) {
    if (!unsaved_.empty() && nowMs >= nextRetryMs_) {
        nextRetryMs_ = nowMs + kRetryMs;
        // The most likely reason is a full file system, and compaction is what frees space.
        if (!flush()) {
            compact();
        }
    }
    const bool busy = open_ && open_->running;
    const size_t limit = std::max(busy ? kCompactBusyBytes : kCompactIdleBytes, compactedSize_ * 2);
    if (readable_ && unsaved_.empty() && nowMs >= nextRetryMs_ && fileSize_ > limit) {
        if (!compact()) {
            nextRetryMs_ = nowMs + kRetryMs;
        }
    }
}

bool Journal::compact() {
    if (!readable_) {
        return false;  // rewriting would destroy whatever we failed to read
    }
    const bool ok = storage_.replace(kFile, [this](const IStorage::LineSink& sink) {
        for (const HistoryEntry& entry : history_) {
            if (!sink(sealRecord(finishRecord(entry.result)))) {
                return false;
            }
            if (entry.synced && !sink(sealRecord("A " + entry.result.id))) {
                return false;
            }
        }
        return !open_ || sink(sealRecord(openRecordPayload(*open_)));
    });
    if (ok) {
        unsaved_.clear();  // everything in RAM is now in the new file
        startWithNewline_ = false;
        fileSize_ = storage_.size(kFile);
        compactedSize_ = fileSize_;
    }
    return ok;
}

}  // namespace msp
