#include "msp/Uuid.h"

#include <cstdio>

namespace msp {

std::string makeUuidV4(IRandom& random) {
    uint8_t b[16];
    for (int word = 0; word < 4; ++word) {
        const uint32_t r = random.next();
        for (int i = 0; i < 4; ++i) {
            b[word * 4 + i] = static_cast<uint8_t>(r >> (8 * i));
        }
    }
    b[6] = (b[6] & 0x0F) | 0x40;  // version 4
    b[8] = (b[8] & 0x3F) | 0x80;  // RFC 4122 variant
    char text[37];
    snprintf(text, sizeof(text), "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x", b[0],
             b[1], b[2], b[3], b[4], b[5], b[6], b[7], b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15]);
    return text;
}

}  // namespace msp
