#pragma once
// Small helpers for the text of a route: its numbers, and the lines of the report.
#include <cstddef>
#include <string>

#include "flow/autopilot_route.h"

namespace sacred::flow {

std::string format(const char* f, ...);

// Value i of the step as a number.
int number(const RouteStep& s, size_t i);

}  // namespace sacred::flow
