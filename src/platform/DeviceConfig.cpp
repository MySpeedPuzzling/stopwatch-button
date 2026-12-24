#include "DeviceConfig.h"

#include <esp_mac.h>

#include <cstdio>

#if __has_include("secrets.h")
#include "secrets.h"
#endif
#ifndef MSP_WIFI_SSID
#define MSP_WIFI_SSID ""
#endif
#ifndef MSP_WIFI_PASSWORD
#define MSP_WIFI_PASSWORD ""
#endif
#ifndef MSP_SYNC_URL
#define MSP_SYNC_URL ""
#endif
#ifndef MSP_API_TOKEN
#define MSP_API_TOKEN ""
#endif

bool DeviceConfig::complete() const {
    return !wifiSsid.empty() && wifiSsid != "your-wifi-name" && !syncUrl.empty();
}

DeviceConfig loadDeviceConfig() {
    return {MSP_WIFI_SSID, MSP_WIFI_PASSWORD, MSP_SYNC_URL, MSP_API_TOKEN};
}

std::string deviceId() {
    uint8_t mac[6] = {};
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    char text[20];
    snprintf(text, sizeof(text), "msp-%02x%02x%02x%02x%02x%02x", mac[0], mac[1], mac[2], mac[3], mac[4],
             mac[5]);
    return text;
}
