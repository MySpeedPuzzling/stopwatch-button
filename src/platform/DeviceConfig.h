// Wi-Fi and server settings from the git-ignored include/secrets.h, and the identity of this device.
#pragma once

#include <string>

struct DeviceConfig {
    std::string wifiSsid;
    std::string wifiPassword;
    std::string syncUrl;
    std::string apiToken;

    // False without secrets.h, or when it still contains the template values.
    bool complete() const;
};

DeviceConfig loadDeviceConfig();
std::string deviceId();  // "msp-" and the MAC address
