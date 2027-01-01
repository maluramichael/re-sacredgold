#pragma once
// The routes of the autopilot, read in place from the source tree (tests/playthrough).
#include <string>

namespace sacred::test {

inline std::string route_dir() {
    return std::string(SACRED_SOURCE_DIR) + "/tests/playthrough";
}

}  // namespace sacred::test
