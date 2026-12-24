// Two ways for the simulator to "sync": a pretended server, or real HTTP to e.g. `make mock-server`.
#pragma once

#include <atomic>
#include <chrono>
#include <string>
#include <thread>

#include "msp/SyncScheduler.h"

// Acknowledges everything after a second. Can be switched "offline" to watch the retries.
class PretendTransport : public msp::ISyncTransport {
public:
    bool online = true;

    bool configured() const override { return true; }
    bool begin(const std::vector<msp::Result>& batch) override {
        batch_ = batch;
        readyAt_ = std::chrono::steady_clock::now() + std::chrono::seconds(1);
        return true;
    }
    std::optional<msp::SyncOutcome> poll() override {
        if (std::chrono::steady_clock::now() < readyAt_) {
            return std::nullopt;
        }
        msp::SyncOutcome outcome;
        if (online) {
            outcome.status = msp::SyncStatus::Ok;
            for (const msp::Result& r : batch_) {
                outcome.acknowledged.push_back(r.id);
            }
        }
        return outcome;
    }

private:
    std::vector<msp::Result> batch_;
    std::chrono::steady_clock::time_point readyAt_;
};

// The same protocol as the device, over a plain socket in a background thread. http:// only.
class HttpTransport : public msp::ISyncTransport {
public:
    HttpTransport(std::string url, std::string token, std::string deviceId, std::string firmware);
    ~HttpTransport() override;

    bool configured() const override { return true; }
    bool begin(const std::vector<msp::Result>& batch) override;
    std::optional<msp::SyncOutcome> poll() override;

private:
    // Returns the HTTP status, or 0 when there was no answer.
    int post(const std::string& body, std::string& response) const;

    std::string url_, token_, deviceId_, firmware_;
    std::thread worker_;
    std::atomic<bool> done_{false};
    msp::SyncOutcome outcome_;
};
