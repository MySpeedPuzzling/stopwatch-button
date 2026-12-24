#pragma once

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <atomic>
#include <string>

#include "DeviceConfig.h"
#include "msp/SyncScheduler.h"

// Sends results over Wi-Fi and HTTP(S).
//
// All network calls block for seconds, so they run in their own FreeRTOS task. That task gets a copy of the
// results and hands back an outcome; it never touches the journal or the stopwatch. Wi-Fi is switched on
// for each job and off again afterwards.
class WifiSyncTransport : public msp::ISyncTransport {
public:
    WifiSyncTransport(DeviceConfig config, std::string deviceId, std::string firmware);
    void begin();  // starts the task

    bool configured() const override { return config_.complete(); }
    bool begin(const std::vector<msp::Result>& batch) override;
    std::optional<msp::SyncOutcome> poll() override;

private:
    enum class Phase : uint8_t { Free, Working, Done };

    void run();
    msp::SyncOutcome execute();
    bool connect();
    static void updateClock();
    int post(const std::string& body, std::string& response);

    const DeviceConfig config_;
    const std::string deviceId_;
    const std::string firmware_;
    TaskHandle_t task_ = nullptr;

    // Whoever `phase_` names owns the two fields below: the task while Working, the main loop otherwise.
    std::atomic<Phase> phase_{Phase::Free};
    std::vector<msp::Result> batch_;
    msp::SyncOutcome outcome_;
};
