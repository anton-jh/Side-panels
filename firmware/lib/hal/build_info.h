#pragma once

// Filled in at build time by scripts/git_version.py.
namespace build_info {

const char* gitVersion();  // short commit hash, "-dirty" if firmware/ had local changes
const char* buildTime();   // local time, "YYYY-MM-DD HH:MM"

}  // namespace build_info
