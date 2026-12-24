#include "msp/TimeFormat.h"

#include <algorithm>
#include <cstdio>

namespace msp {
namespace {

struct UtcTime {
    int year;
    unsigned month, day, hour, minute, second, millis;
};

// Howard Hinnant's days-from-civil algorithm. Used instead of gmtime() because that depends on the C
// library and on the width of time_t.
UtcTime toUtc(int64_t unixMs) {
    constexpr int64_t kDayMs = 86400000;
    int64_t days = unixMs / kDayMs;
    int64_t rest = unixMs % kDayMs;
    if (rest < 0) {
        rest += kDayMs;
        --days;
    }
    days += 719468;
    const int64_t era = (days >= 0 ? days : days - 146096) / 146097;
    const unsigned doe = static_cast<unsigned>(days - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;

    UtcTime t{};
    t.day = doy - (153 * mp + 2) / 5 + 1;
    t.month = mp < 10 ? mp + 3 : mp - 9;
    t.year = static_cast<int>(static_cast<int64_t>(yoe) + era * 400) + (t.month <= 2 ? 1 : 0);
    const unsigned ms = static_cast<unsigned>(rest);
    t.hour = ms / 3600000;
    t.minute = ms / 60000 % 60;
    t.second = ms / 1000 % 60;
    t.millis = ms % 1000;
    return t;
}

}  // namespace

std::string formatHms(uint64_t durationMs) {
    const unsigned total = static_cast<unsigned>(std::min(durationMs, kMaxDisplayMs) / 1000);
    char buffer[24];
    snprintf(buffer, sizeof(buffer), "%02u:%02u:%02u", total / 3600, total / 60 % 60, total % 60);
    return buffer;
}

char tenthsDigit(uint64_t durationMs) {
    return static_cast<char>('0' + std::min(durationMs, kMaxDisplayMs) / 100 % 10);
}

std::string formatUtcMinute(int64_t unixMs) {
    const UtcTime t = toUtc(unixMs);
    char buffer[48];
    snprintf(buffer, sizeof(buffer), "%04d-%02u-%02u %02u:%02u", t.year, t.month, t.day, t.hour, t.minute);
    return buffer;
}

std::string formatRfc3339(int64_t unixMs) {
    const UtcTime t = toUtc(unixMs);
    char buffer[80];
    snprintf(buffer, sizeof(buffer), "%04d-%02u-%02uT%02u:%02u:%02u.%03uZ", t.year, t.month, t.day, t.hour,
             t.minute, t.second, t.millis);
    return buffer;
}

}  // namespace msp
