#include "msp/Record.h"

#include <cstdio>

namespace msp {

uint32_t crc32(std::string_view bytes) {
    uint32_t crc = 0xFFFFFFFFu;
    for (const char c : bytes) {
        crc ^= static_cast<uint8_t>(c);
        for (int bit = 0; bit < 8; ++bit) {
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
        }
    }
    return ~crc;
}

std::string sealRecord(std::string_view payload) {
    char suffix[12];
    snprintf(suffix, sizeof(suffix), "*%08lx", static_cast<unsigned long>(crc32(payload)));
    std::string line(payload);
    line += suffix;
    return line;
}

std::optional<std::string_view> openRecord(std::string_view line) {
    constexpr size_t kSuffix = 9;  // '*' and 8 hex digits
    if (line.size() <= kSuffix) {
        return std::nullopt;
    }
    const std::string_view payload = line.substr(0, line.size() - kSuffix);
    if (sealRecord(payload) != line) {
        return std::nullopt;
    }
    return payload;
}

std::string_view FieldReader::text() {
    if (rest_.empty()) {
        failed_ = true;
        return {};
    }
    const size_t space = rest_.find(' ');
    const std::string_view field = rest_.substr(0, space);
    rest_ = space == std::string_view::npos ? std::string_view{} : rest_.substr(space + 1);
    return field;
}

std::optional<uint64_t> FieldReader::number() {
    const std::string_view field = text();
    if (field == "-") {
        return std::nullopt;
    }
    uint64_t value = 0;
    if (field.empty() || field.size() > 18) {
        failed_ = true;
        return std::nullopt;
    }
    for (const char c : field) {
        if (c < '0' || c > '9') {
            failed_ = true;
            return std::nullopt;
        }
        value = value * 10 + static_cast<uint64_t>(c - '0');
    }
    return value;
}

}  // namespace msp
