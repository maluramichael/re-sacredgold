#include "flow/autopilot_text.h"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>

namespace sacred::flow {

std::string format(const char* f, ...) {
    char buf[512];
    va_list ap = {};
    va_start(ap, f);
    std::vsnprintf(buf, sizeof(buf), f, ap);
    va_end(ap);
    return buf;
}

int number(const RouteStep& s, size_t i) {
    return std::atoi(s.args.at(i).c_str());
}

}  // namespace sacred::flow
