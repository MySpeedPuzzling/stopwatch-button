#include "msp_posix/FileStorage.h"

#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>

namespace msp {
namespace {

// Longer lines are never written by us. The limit protects the RAM if a file is full of garbage.
constexpr size_t kMaxLine = 4096;

bool writeAll(FILE* file, std::string_view bytes) {
    return fwrite(bytes.data(), 1, bytes.size(), file) == bytes.size();
}

// Flushes everything to the medium and closes the file. The data is safe only when this returns true.
bool commit(FILE* file, bool ok) {
    ok = ok && fflush(file) == 0 && fsync(fileno(file)) == 0;
    return fclose(file) == 0 && ok;
}

}  // namespace

bool FileStorage::append(const char* name, std::string_view bytes) {
    FILE* file = fopen(path(name).c_str(), "ab");
    return file != nullptr && commit(file, writeAll(file, bytes));
}

bool FileStorage::readLines(const char* name, const LineVisitor& visit) {
    FILE* file = fopen(path(name).c_str(), "rb");
    if (file == nullptr) {
        return errno == ENOENT;
    }
    std::string line;
    char chunk[256];
    size_t count;
    while ((count = fread(chunk, 1, sizeof(chunk), file)) > 0) {
        for (size_t i = 0; i < count; ++i) {
            if (chunk[i] == '\n') {
                visit(line, true);
                line.clear();
            } else if (line.size() < kMaxLine) {
                line += chunk[i];
            }
        }
    }
    const bool ok = ferror(file) == 0;
    fclose(file);
    if (ok && !line.empty()) {
        visit(line, false);
    }
    return ok;
}

bool FileStorage::replace(const char* name, const std::function<bool(const LineSink&)>& produce) {
    const std::string target = path(name);
    const std::string temporary = target + ".tmp";
    FILE* file = fopen(temporary.c_str(), "wb");
    if (file == nullptr) {
        return false;
    }
    const bool produced =
        produce([file](std::string_view line) { return writeAll(file, line) && writeAll(file, "\n"); });
    // rename() is atomic both on LittleFS and on desktop file systems.
    if (!commit(file, produced) || rename(temporary.c_str(), target.c_str()) != 0) {
        remove(temporary.c_str());
        return false;
    }
    return true;
}

size_t FileStorage::size(const char* name) {
    struct stat info;
    return stat(path(name).c_str(), &info) == 0 ? static_cast<size_t>(info.st_size) : 0;
}

}  // namespace msp
