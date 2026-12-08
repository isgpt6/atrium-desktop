#include "shell/earbuds/earbuds_config.h"

namespace atrium::earbuds {

const Config& DefaultConfig()
{
    static const Config kConfig;
    return kConfig;
}

} // namespace atrium::earbuds
