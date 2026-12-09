#include "shell/earbuds/earbuds_config.h"

#include <algorithm>

namespace atrium::earbuds {

const Config& DefaultConfig()
{
    static const Config kConfig;
    return kConfig;
}

std::chrono::milliseconds RetryDelay(int attempt)
{
    // 2, 4, 8, 16, then 30 for as long as the pair stays away.
    constexpr auto kFirst = std::chrono::milliseconds(2000);
    constexpr auto kCeiling = std::chrono::milliseconds(30000);
    auto delay = kFirst;
    for (int i = 1; i < std::min(attempt, 8); ++i)
        delay *= 2;
    return std::min(delay, kCeiling);
}

} // namespace atrium::earbuds
