#include "WifiSyncTransport.h"

#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <WiFi.h>

#include <utility>

#include "EspClock.h"
#include "msp/SyncProtocol.h"

namespace {

constexpr uint32_t kConnectTimeoutMs = 20000;
constexpr uint32_t kClockTimeoutMs = 6000;
constexpr int32_t kHttpConnectTimeoutMs = 5000;
constexpr uint16_t kHttpTimeoutMs = 10000;
constexpr int kMaxResponseBytes = 16384;
constexpr uint32_t kTaskStackBytes = 12288;  // TLS needs a lot

template <typename Condition>
bool waitFor(uint32_t timeoutMs, Condition condition) {
    const uint32_t start = millis();
    while (!condition()) {
        if (millis() - start > timeoutMs) {
            return false;
        }
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    return true;
}

}  // namespace

WifiSyncTransport::WifiSyncTransport(DeviceConfig config, std::string deviceId, std::string firmware)
    : config_(std::move(config)), deviceId_(std::move(deviceId)), firmware_(std::move(firmware)) {}

void WifiSyncTransport::begin() {
    if (configured() && task_ == nullptr) {
        xTaskCreate([](void* self) { static_cast<WifiSyncTransport*>(self)->run(); }, "sync", kTaskStackBytes,
                    this, 1, &task_);
    }
}

bool WifiSyncTransport::begin(const std::vector<msp::Result>& batch) {
    if (task_ == nullptr || phase_.load() != Phase::Free) {
        return false;
    }
    batch_ = batch;
    phase_.store(Phase::Working);
    xTaskNotifyGive(task_);
    return true;
}

std::optional<msp::SyncOutcome> WifiSyncTransport::poll() {
    if (phase_.load() != Phase::Done) {
        return std::nullopt;
    }
    msp::SyncOutcome outcome = std::move(outcome_);
    phase_.store(Phase::Free);
    return outcome;
}

void WifiSyncTransport::run() {
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        outcome_ = execute();
        phase_.store(Phase::Done);
    }
}

msp::SyncOutcome WifiSyncTransport::execute() {
    msp::SyncOutcome outcome;
    if (connect()) {
        updateClock();
        if (batch_.empty()) {
            outcome.status = msp::SyncStatus::Ok;  // the job was only to connect and set the clock
        } else {
            std::string response;
            const int status = post(msp::encodeSyncRequest(deviceId_, firmware_, batch_), response);
            outcome = msp::decodeSyncResponse(status, response);
            Serial.printf("[sync] sent %u result(s), HTTP %d, %u acknowledged, %u rejected\n",
                          static_cast<unsigned>(batch_.size()), status,
                          static_cast<unsigned>(outcome.acknowledged.size()),
                          static_cast<unsigned>(outcome.rejected.size()));
        }
    }
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    return outcome;
}

bool WifiSyncTransport::connect() {
    Serial.printf("[sync] connecting to Wi-Fi \"%s\"\n", config_.wifiSsid.c_str());
    WiFi.persistent(false);  // do not write the password to flash on every connection
    WiFi.mode(WIFI_STA);
    WiFi.begin(config_.wifiSsid.c_str(), config_.wifiPassword.c_str());
    if (!waitFor(kConnectTimeoutMs, [] { return WiFi.status() == WL_CONNECTED; })) {
        Serial.printf("[sync] no Wi-Fi (status %d). Check the name, the password and 2.4 GHz.\n",
                      static_cast<int>(WiFi.status()));
        return false;
    }
    Serial.printf("[sync] connected, address %s, signal %d dBm\n", WiFi.localIP().toString().c_str(),
                  static_cast<int>(WiFi.RSSI()));
    return true;
}

void WifiSyncTransport::updateClock() {
    configTime(0, 0, "pool.ntp.org", "time.google.com");
    // Results do not depend on the wall clock, so a missing answer is not an error.
    if (!waitFor(kClockTimeoutMs, [] { return EspClock().wallClockMs().has_value(); })) {
        Serial.println("[sync] no answer from the time server, continuing without date and time");
    }
}

int WifiSyncTransport::post(const std::string& body, std::string& response) {
    NetworkClient plain;
    NetworkClientSecure secure;
    HTTPClient http;
    http.setConnectTimeout(kHttpConnectTimeoutMs);
    http.setTimeout(kHttpTimeoutMs);
    http.setReuse(false);

    bool ready;
    if (config_.syncUrl.rfind("https://", 0) == 0) {
        secure.useBuiltinCACertBundle();
        ready = http.begin(secure, config_.syncUrl.c_str());
    } else {
        ready = http.begin(plain, config_.syncUrl.c_str());
    }
    if (!ready) {
        Serial.println("[sync] MSP_SYNC_URL is not a valid address");
        return 0;
    }
    http.addHeader("Content-Type", "application/json");
    http.addHeader("Authorization", ("Bearer " + config_.apiToken).c_str());
    const int status = http.POST(reinterpret_cast<uint8_t*>(const_cast<char*>(body.data())), body.size());
    if (status > 0 && http.getSize() <= kMaxResponseBytes) {
        response = http.getString().c_str();
    } else if (status <= 0) {
        Serial.printf("[sync] %s: %s\n", config_.syncUrl.c_str(), HTTPClient::errorToString(status).c_str());
    }
    http.end();
    return status;
}
