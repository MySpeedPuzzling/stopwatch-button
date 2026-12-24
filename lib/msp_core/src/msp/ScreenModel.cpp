#include "msp/ScreenModel.h"

#include <algorithm>

namespace msp {

BigSize bigSizeFor(size_t characters, bool withTenths) {
    const bool wide = characters > 8;
    if (wide && withTenths) {
        return BigSize::Small;
    }
    return wide || withTenths ? BigSize::Medium : BigSize::Large;
}

size_t scrollWindowStart(size_t cursor, size_t total) {
    if (total <= kVisibleRows) {
        return 0;
    }
    const size_t half = kVisibleRows / 2;
    const size_t start = cursor > half ? cursor - half : 0;
    return std::min(start, total - kVisibleRows);
}

}  // namespace msp
