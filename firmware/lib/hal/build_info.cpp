#include "build_info.h"

#include "build_info_generated.h"

namespace build_info {

const char* gitVersion() {
    return FW_GIT_VERSION;
}

const char* buildTime() {
    return FW_BUILD_TIME;
}

}  // namespace build_info
