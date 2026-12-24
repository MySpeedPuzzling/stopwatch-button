// Framing for one line in flash: "<payload>*<crc32 as 8 hex digits>".
// Text, so that a dump of the flash is readable; checksummed, so that a torn write is detected.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace msp {

uint32_t crc32(std::string_view bytes);
std::string sealRecord(std::string_view payload);
std::optional<std::string_view> openRecord(std::string_view line);

// Splits a payload into space-separated fields. Absent optional numbers are written as "-".
class FieldReader {
public:
    explicit FieldReader(std::string_view text) : rest_(text) {}
    std::string_view text();
    std::optional<uint64_t> number();
    bool failed() const { return failed_; }
    bool atEnd() const { return rest_.empty(); }

private:
    std::string_view rest_;
    bool failed_ = false;
};

}  // namespace msp
