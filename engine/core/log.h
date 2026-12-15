#pragma once
#include <string>

namespace sacred {

// Schreibt in die Logdatei (sacred.log neben der Exe) und in den Debugger-Ausgabestrom (Windows) bzw. nach stderr.
void log_open(const std::string& path);
void log_line(const char* fmt, ...);

}  // namespace sacred
