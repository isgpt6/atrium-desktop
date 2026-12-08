#include "shell/earbuds/earbuds_config.h"

namespace atrium::earbuds {

const Config& DefaultConfig()
{
    static const Config config;
    return config;
}

} // namespace atrium::earbuds
