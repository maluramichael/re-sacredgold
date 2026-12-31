#pragma once
// A look at the ASF header of a film before a player gets it. A film cut short (half copied, broken disc) would play
// half or end the graph with an error, and the header says how long the file has to be.
#include <string>

namespace sacred {

// Empty when the film can go to a player, else why not. Only the header is read.
std::string wmv_fault(const std::string& path);

}  // namespace sacred
