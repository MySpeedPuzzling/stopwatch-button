#include "msp/BatteryEstimator.h"

namespace msp {
namespace {

struct CurvePoint {
    uint32_t mv;
    uint8_t percent;
};

// Typical Li-ion cell under a light load. Good to about +-10 %, which is all a voltage can tell.
constexpr CurvePoint kCurve[] = {{3300, 0},  {3500, 5},  {3680, 10}, {3740, 20}, {3770, 30}, {3790, 40},
                                 {3820, 50}, {3870, 60}, {3920, 70}, {3980, 80}, {4060, 90}, {4200, 100}};

constexpr float kSmoothing = 0.1f;

}  // namespace

uint8_t BatteryEstimator::percentFromMillivolts(uint32_t mv) {
    if (mv <= kCurve[0].mv) {
        return 0;
    }
    const CurvePoint* low = &kCurve[0];
    for (const CurvePoint& high : kCurve) {
        if (mv <= high.mv) {
            return static_cast<uint8_t>(low->percent +
                                        (high.percent - low->percent) * (mv - low->mv) / (high.mv - low->mv));
        }
        low = &high;
    }
    return 100;
}

void BatteryEstimator::addSample(uint32_t batteryMv, uint64_t nowMs) {
    if (batteryMv < kMinPlausibleMv || batteryMv > kMaxPlausibleMv) {
        known_ = false;
        critical_ = false;
        criticalSinceMs_.reset();
        charging_ = false;
        return;
    }
    const float sample = static_cast<float>(batteryMv);
    if (!known_) {
        known_ = true;
        smoothedMv_ = sample;
        trendStartMv_ = sample;
        trendStartMs_ = nowMs;
    } else {
        smoothedMv_ += (sample - smoothedMv_) * kSmoothing;
    }
    updateCharging(nowMs);
    updateCritical(nowMs);
}

void BatteryEstimator::updateCharging(uint64_t nowMs) {
    if (nowMs - trendStartMs_ < kTrendWindowMs) {
        return;
    }
    const float change = smoothedMv_ - trendStartMv_;
    if (change >= 15.0f || smoothedMv_ >= 4190.0f) {
        charging_ = true;
    } else if (change < 0.0f) {
        charging_ = false;
    }
    trendStartMv_ = smoothedMv_;
    trendStartMs_ = nowMs;
}

void BatteryEstimator::updateCritical(uint64_t nowMs) {
    if (smoothedMv_ >= static_cast<float>(kCriticalMv)) {
        seenHealthy_ = true;
        critical_ = false;
        criticalSinceMs_.reset();
        return;
    }
    if (!criticalSinceMs_) {
        criticalSinceMs_ = nowMs;
    }
    critical_ = nowMs - *criticalSinceMs_ >= (seenHealthy_ ? kCriticalAfterMs : kCriticalAfterUnprovenMs);
}

std::optional<uint32_t> BatteryEstimator::millivolts() const {
    return known_ ? std::optional<uint32_t>(static_cast<uint32_t>(smoothedMv_ + 0.5f)) : std::nullopt;
}

std::optional<uint8_t> BatteryEstimator::percent() const {
    const auto mv = millivolts();
    return mv ? std::optional<uint8_t>(percentFromMillivolts(*mv)) : std::nullopt;
}

bool BatteryEstimator::isLow() const {
    const auto p = percent();
    return p && *p <= kLowPercent;
}

}  // namespace msp
