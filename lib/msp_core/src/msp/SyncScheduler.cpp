#include "msp/SyncScheduler.h"

#include <algorithm>

namespace msp {

uint32_t SyncScheduler::backoffMs(unsigned failures) {
    if (failures == 0) {
        return 0;
    }
    const unsigned doublings = std::min(failures - 1, 16u);
    return static_cast<uint32_t>(
        std::min<uint64_t>(static_cast<uint64_t>(kFirstRetryMs) << doublings, kMaxRetryMs));
}

void SyncScheduler::requestNow() {
    requested_ = true;
    failures_ = 0;
    nextAttemptMs_ = 0;
}

void SyncScheduler::tick(uint64_t nowMs, bool mayStart, bool clockIsSet) {
    if (!transport_.configured()) {
        return;
    }
    if (active_) {
        if (const auto outcome = transport_.poll()) {
            active_ = false;
            handle(*outcome, nowMs);
        }
        return;
    }
    const bool haveWork = requested_ || journal_.pendingCount() > 0 || !clockIsSet;
    if (!mayStart || !haveWork || nowMs < nextAttemptMs_) {
        return;
    }
    const std::vector<Result> batch = journal_.pending(kBatchSize, lastSentId_);
    if (transport_.begin(batch)) {
        active_ = true;
        requested_ = false;
        batchSize_ = batch.size();
        if (!batch.empty()) {
            lastSentId_ = batch.back().id;
        }
    }
}

void SyncScheduler::handle(const SyncOutcome& outcome, uint64_t nowMs) {
    lastStatus_ = outcome.status;
    size_t progress = 0;
    if (outcome.status == SyncStatus::Ok) {
        for (const std::string& id : outcome.acknowledged) {
            progress += journal_.acknowledge(id) ? 1 : 0;
        }
    }
    if (outcome.status == SyncStatus::Ok && (progress > 0 || batchSize_ == 0)) {
        failures_ = 0;
        // More results may be waiting: continue at once. Without results this was only an NTP attempt.
        nextAttemptMs_ = batchSize_ > 0 ? nowMs : nowMs + (journal_.pendingCount() > 0 ? 0 : kClockRefreshMs);
        return;
    }
    // Everything else counts as a failure, including "200 OK, but nothing was acknowledged".
    if (outcome.status == SyncStatus::Ok && !outcome.rejected.empty()) {
        lastStatus_ = SyncStatus::ServerError;
    } else if (outcome.status == SyncStatus::Ok) {
        lastStatus_ = SyncStatus::BadResponse;
    }
    ++failures_;
    nextAttemptMs_ = nowMs + backoffMs(failures_);
}

SyncScheduler::State SyncScheduler::state() const {
    if (!transport_.configured()) {
        return State::NotConfigured;
    }
    if (active_) {
        return State::Active;
    }
    if (failures_ > 0) {
        return State::Failed;
    }
    return journal_.pendingCount() > 0 ? State::Waiting : State::UpToDate;
}

uint32_t SyncScheduler::nextAttemptInMs(uint64_t nowMs) const {
    return nextAttemptMs_ > nowMs ? static_cast<uint32_t>(nextAttemptMs_ - nowMs) : 0;
}

}  // namespace msp
