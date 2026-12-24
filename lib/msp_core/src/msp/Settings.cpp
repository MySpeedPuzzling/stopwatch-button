#include "msp/Settings.h"

#include <algorithm>
#include <string>

#include "msp/Record.h"

namespace msp {

Settings loadSettings(IStorage& storage) {
    Settings settings;
    storage.readLines(kSettingsFile, [&](std::string_view line, bool) {
        const auto payload = openRecord(line);
        if (!payload) {
            return;
        }
        FieldReader in(*payload);
        const std::string_view version = in.text();
        const auto level = in.number();
        const auto countdown = in.number();
        const auto tenths = in.number();
        if (version == "V1" && !in.failed() && level && countdown && tenths) {
            settings.ledLevel = static_cast<uint8_t>(std::min<uint64_t>(*level, kMaxLedLevel));
            settings.countdown = *countdown != 0;
            settings.tenths = *tenths != 0;
        }
    });
    return settings;
}

bool saveSettings(IStorage& storage, const Settings& s) {
    const std::string payload =
        "V1 " + std::to_string(s.ledLevel) + (s.countdown ? " 1" : " 0") + (s.tenths ? " 1" : " 0");
    return storage.replace(kSettingsFile,
                           [&](const IStorage::LineSink& sink) { return sink(sealRecord(payload)); });
}

}  // namespace msp
