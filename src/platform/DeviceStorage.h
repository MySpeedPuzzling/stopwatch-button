#pragma once

namespace device_storage {

constexpr const char* kMountPoint = "/littlefs";

// Mounts the file system, formatting it on the very first start. Returns false when it cannot be mounted:
// the stopwatch then works, but shows "STORAGE ERROR" because nothing can be saved.
bool mount();

}  // namespace device_storage
