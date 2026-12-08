#pragma once

#include <cstdint>

// Filled in at build time by scripts/git_version.py.
namespace build_info {

const char* gitVersion();  // short commit hash, "-dirty" if firmware/ had local changes
const char* buildTime();   // local time, "YYYY-MM-DD HH:MM"
uint32_t buildId();        // first 7 hex digits of the commit, bit 31 = dirty; 0 = unknown

}  // namespace build_info
