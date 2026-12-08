#include "build_info.h"

#include "build_info_generated.h"

namespace build_info {

const char* gitVersion() {
    return FW_GIT_VERSION;
}

const char* buildTime() {
    return FW_BUILD_TIME;
}

uint32_t buildId() {
    return FW_BUILD_ID;
}

}  // namespace build_info
