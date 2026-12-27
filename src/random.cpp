#include "random.h"

#include <cstdint>

namespace florin {

int SeededRandom::between(int low, int high) {
    // std::uniform_int_distribution differs between compilers, so the range is
    // reduced by hand. Values past the last full block are drawn again to stay fair.
    const std::uint64_t range = static_cast<std::uint64_t>(static_cast<std::int64_t>(high) - low) + 1;
    const std::uint64_t total = std::uint64_t{1} << 32;
    const std::uint64_t limit = total - total % range;
    std::uint64_t value = engine_();
    while (value >= limit) {
        value = engine_();
    }
    return static_cast<int>(low + static_cast<std::int64_t>(value % range));
}

}  // namespace florin
