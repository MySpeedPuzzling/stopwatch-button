// Template for include/secrets.h
//
//   cp include/secrets.example.h include/secrets.h
//
// Then edit include/secrets.h (NOT this file). secrets.h is git-ignored: this repository is public,
// so a Wi-Fi password or token must never be committed.
//
// The firmware also builds without secrets.h. The stopwatch then works fully offline and keeps every
// result in flash until sync is configured.
#pragma once

// The ESP32-C3 supports 2.4 GHz Wi-Fi only. A 5 GHz-only network will not be found.
#define MSP_WIFI_SSID "your-wifi-name"
#define MSP_WIFI_PASSWORD "your-wifi-password"

// Where results are sent. For the local mock server (`make mock-server`) use your Mac's LAN address,
// which the mock server prints when it starts. "localhost" would mean the stopwatch itself.
#define MSP_SYNC_URL "http://192.168.1.10:8080/api/stopwatch/v1/results"

// Sent as "Authorization: Bearer <token>". The mock server accepts this default value.
#define MSP_API_TOKEN "dev-token"
