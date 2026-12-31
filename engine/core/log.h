#pragma once
#include <string>

namespace sacred {

// Schreibt in die Logdatei (sacred.log neben der Exe) und in den Debugger-Ausgabestrom (Windows) bzw. nach stderr.
void log_open(const std::string& path);
void log_line(const char* fmt, ...);
void log_close();
// The first lines of sacred.log, what a report of a player needs: version of the program and the system.
void log_head(const char* version);

}  // namespace sacred
