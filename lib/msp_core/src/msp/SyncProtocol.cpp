#include "msp/SyncProtocol.h"

// Keep this file free of Arduino types when it is compiled for the device.
#define ARDUINOJSON_ENABLE_ARDUINO_STRING 0
#define ARDUINOJSON_ENABLE_ARDUINO_STREAM 0
#define ARDUINOJSON_ENABLE_ARDUINO_PRINT 0
#define ARDUINOJSON_ENABLE_PROGMEM 0
#define ARDUINOJSON_USE_LONG_LONG 1
#include <ArduinoJson.h>

#include "msp/TimeFormat.h"

namespace msp {
namespace {

void setTime(JsonObject object, const char* key, const std::optional<int64_t>& unixMs) {
    if (unixMs) {
        object[key] = formatRfc3339(*unixMs);
    } else {
        object[key] = nullptr;
    }
}

void collectIds(JsonArrayConst array, std::vector<std::string>& ids) {
    for (const JsonVariantConst item : array) {
        // "rejected" holds objects with a reason, the other lists hold plain ids.
        const JsonVariantConst id = item.is<JsonObjectConst>() ? item["id"] : item;
        if (id.is<const char*>()) {
            ids.emplace_back(id.as<const char*>());
        }
    }
}

}  // namespace

std::string encodeSyncRequest(const std::string& deviceId, const std::string& firmware,
                              const std::vector<Result>& results) {
    JsonDocument doc;
    doc["protocol"] = kSyncProtocolVersion;
    doc["device"]["id"] = deviceId;
    doc["device"]["firmware"] = firmware;
    const JsonArray list = doc["results"].to<JsonArray>();
    for (const Result& result : results) {
        const JsonObject item = list.add<JsonObject>();
        item["id"] = result.id;
        item["duration_ms"] = result.durationMs;
        setTime(item, "started_at", result.startedAtMs);
        setTime(item, "finished_at", result.finishedAtMs);
        item["pause_count"] = result.pauseCount;
        const JsonArray pauses = item["pauses"].to<JsonArray>();
        for (const Pause& pause : result.pauses) {
            const JsonObject p = pauses.add<JsonObject>();
            p["at_ms"] = pause.atElapsedMs;
            if (pause.durationMs) {
                p["duration_ms"] = *pause.durationMs;
            } else {
                p["duration_ms"] = nullptr;
            }
        }
    }
    std::string json;
    serializeJson(doc, json);
    return json;
}

SyncOutcome decodeSyncResponse(int httpStatus, std::string_view body) {
    SyncOutcome outcome;
    if (httpStatus <= 0) {
        outcome.status = SyncStatus::NoNetwork;
        return outcome;
    }
    if (httpStatus == 401 || httpStatus == 403) {
        outcome.status = SyncStatus::Unauthorized;
        return outcome;
    }
    if (httpStatus != 200) {
        outcome.status = SyncStatus::ServerError;
        return outcome;
    }
    // A captive portal answers "200 OK" with a web page. Only a valid answer may delete results.
    JsonDocument doc;
    if (deserializeJson(doc, body.data(), body.size()) || !doc["accepted"].is<JsonArrayConst>()) {
        outcome.status = SyncStatus::BadResponse;
        return outcome;
    }
    outcome.status = SyncStatus::Ok;
    collectIds(doc["accepted"], outcome.acknowledged);
    collectIds(doc["duplicates"], outcome.acknowledged);
    collectIds(doc["rejected"], outcome.rejected);
    return outcome;
}

}  // namespace msp
