#pragma once

#include <string>

#include "msp/Ports.h"

namespace msp {

// Stores files in one directory. ESP-IDF exposes LittleFS through the same POSIX calls as macOS and
// Linux, so the code that runs on the device is the code the tests exercise.
class FileStorage : public IStorage {
public:
    explicit FileStorage(std::string directory) : directory_(std::move(directory)) {}

    bool append(const char* name, std::string_view bytes) override;
    bool readLines(const char* name, const LineVisitor& visit) override;
    bool replace(const char* name, const std::function<bool(const LineSink&)>& produce) override;
    size_t size(const char* name) override;

private:
    std::string path(const char* name) const { return directory_ + "/" + name; }
    std::string directory_;
};

}  // namespace msp
