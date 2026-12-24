#include "DeviceStorage.h"

#include <Arduino.h>
#include <LittleFS.h>
#include <Preferences.h>

namespace device_storage {

bool mount() {
    // A new board has some random content here and must be formatted. But once we have stored results, a
    // failing mount must NOT silently wipe them. A flag in another partition tells the two cases apart.
    Preferences preferences;
    preferences.begin("msp", false);
    const bool formattedBefore = preferences.getBool("fs_ready", false);

    bool mounted = LittleFS.begin(false, kMountPoint);
    if (!mounted && !formattedBefore) {
        Serial.println("[storage] first start: formatting the data partition, this takes a few seconds");
        mounted = LittleFS.begin(true, kMountPoint);
    }
    if (mounted && !formattedBefore) {
        preferences.putBool("fs_ready", true);
    }
    preferences.end();

    if (mounted) {
        Serial.printf("[storage] OK, %u of %u bytes used\n", static_cast<unsigned>(LittleFS.usedBytes()),
                      static_cast<unsigned>(LittleFS.totalBytes()));
    } else {
        Serial.println("[storage] ERROR: cannot mount. Results are NOT saved. See docs/FIRST-FLASH.md.");
    }
    return mounted;
}

}  // namespace device_storage
