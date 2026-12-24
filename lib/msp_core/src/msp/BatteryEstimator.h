// Turns noisy battery voltages into something worth showing.
#pragma once

#include <cstdint>
#include <optional>

namespace msp {

class BatteryEstimator {
public:
    // Readings outside this window cannot be a Li-ion cell: no battery, or the divider is not what the
    // schematic says. They are reported as "unknown" and never trigger a shutdown.
    static constexpr uint32_t kMinPlausibleMv = 2500;
    static constexpr uint32_t kMaxPlausibleMv = 4500;
    static constexpr uint32_t kCriticalMv = 3350;
    static constexpr uint8_t kLowPercent = 10;

    // The voltage must stay critical this long before we act on it. If this boot has never seen a healthy
    // voltage, the measurement itself is suspicious (first flash!), so be much more patient.
    static constexpr uint32_t kCriticalAfterMs = 15000;
    static constexpr uint32_t kCriticalAfterUnprovenMs = 60000;

    static uint8_t percentFromMillivolts(uint32_t mv);

    void addSample(uint32_t batteryMv, uint64_t nowMs);  // call about once per second

    std::optional<uint32_t> millivolts() const;
    std::optional<uint8_t> percent() const;
    bool isLow() const;
    bool isCritical() const { return critical_; }

    // Only a guess from a rising voltage: the board does not expose the charger state.
    bool isProbablyCharging() const { return charging_; }

private:
    static constexpr uint32_t kTrendWindowMs = 60000;

    void updateCharging(uint64_t nowMs);
    void updateCritical(uint64_t nowMs);

    bool known_ = false;
    float smoothedMv_ = 0;
    bool seenHealthy_ = false;
    bool critical_ = false;
    std::optional<uint64_t> criticalSinceMs_;
    bool charging_ = false;
    float trendStartMv_ = 0;
    uint64_t trendStartMs_ = 0;
};

}  // namespace msp
