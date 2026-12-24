// The JSON contract with the MySpeedPuzzling server. Documented in docs/SYNC-PROTOCOL.md: change both
// together. Independent of how the bytes travel, so a radio gateway can reuse it.
#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "msp/Result.h"
#include "msp/SyncScheduler.h"

namespace msp {

constexpr int kSyncProtocolVersion = 1;

std::string encodeSyncRequest(const std::string& deviceId, const std::string& firmware,
                              const std::vector<Result>& results);

// `httpStatus` <= 0 means that no response arrived at all.
SyncOutcome decodeSyncResponse(int httpStatus, std::string_view body);

}  // namespace msp
