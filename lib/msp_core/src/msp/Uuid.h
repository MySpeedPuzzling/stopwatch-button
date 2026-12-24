#pragma once

#include <string>

#include "msp/Ports.h"

namespace msp {

// Random (version 4) UUID in lower case, e.g. "3f2b8c1e-....-4...-a...-............".
std::string makeUuidV4(IRandom& random);

}  // namespace msp
