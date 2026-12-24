// Test doubles for the core's ports.
#pragma once

#include <map>
#include <string>
#include <vector>

#include "msp/Ports.h"
#include "msp/SyncScheduler.h"

struct FakeClock : msp::IClock {
    uint64_t now = 1000;
    std::optional<int64_t> wallOffset;  // wall = now + offset

    uint64_t monotonicMs() const override { return now; }
    std::optional<int64_t> wallClockMs() const override {
        return wallOffset ? std::optional<int64_t>(*wallOffset + static_cast<int64_t>(now)) : std::nullopt;
    }
};

struct FakeRandom : msp::IRandom {
    uint32_t state = 1;
    uint32_t next() override { return state = state * 1664525u + 1013904223u; }
};

// RAM "flash" that can fail, and that can lose power in the middle of a write.
struct MemoryStorage : msp::IStorage {
    std::map<std::string, std::string> files;
    int writes = 0;
    bool failWrites = false;
    bool failReads = false;
    long tearAfterBytes = -1;  // the next append stores only this many bytes and reports a failure

    bool append(const char* name, std::string_view bytes) override {
        ++writes;
        if (tearAfterBytes >= 0) {
            files[name] += std::string(bytes.substr(0, static_cast<size_t>(tearAfterBytes)));
            tearAfterBytes = -1;
            return false;
        }
        if (failWrites) {
            return false;
        }
        files[name] += std::string(bytes);
        return true;
    }

    bool readLines(const char* name, const LineVisitor& visit) override {
        if (failReads) {
            return false;
        }
        const std::string content = files[name];
        size_t start = 0;
        while (start < content.size()) {
            const size_t end = content.find('\n', start);
            if (end == std::string::npos) {
                visit(std::string_view(content).substr(start), false);
                break;
            }
            visit(std::string_view(content).substr(start, end - start), true);
            start = end + 1;
        }
        return true;
    }

    bool replace(const char* name, const std::function<bool(const LineSink&)>& produce) override {
        std::string content;
        const bool ok = produce([&](std::string_view line) {
            content += std::string(line) + "\n";
            return true;
        });
        if (!ok || failWrites) {
            return false;
        }
        files[name] = content;
        return true;
    }

    size_t size(const char* name) override { return files[name].size(); }
};

struct FakeTransport : msp::ISyncTransport {
    bool isConfigured = true;
    std::vector<std::vector<msp::Result>> batches;
    std::optional<msp::SyncOutcome> outcome;  // set by the test to finish the job

    bool configured() const override { return isConfigured; }
    bool begin(const std::vector<msp::Result>& batch) override {
        batches.push_back(batch);
        return true;
    }
    std::optional<msp::SyncOutcome> poll() override {
        auto result = outcome;
        outcome.reset();
        return result;
    }

    // Finishes the current job by acknowledging everything in it.
    void acknowledgeAll() {
        msp::SyncOutcome ok;
        ok.status = msp::SyncStatus::Ok;
        for (const msp::Result& r : batches.back()) {
            ok.acknowledged.push_back(r.id);
        }
        outcome = ok;
    }
    void fail(msp::SyncStatus status) {
        msp::SyncOutcome bad;
        bad.status = status;
        outcome = bad;
    }
};
