// Schrittname des Ladebalkens auf macOS: noch ohne Text (der Balken selbst ist plattformfrei, docs/macos.md "Offen").
// Gegenstück für Windows: loading_bar_win32.cpp.
#include "ui/loading_bar.h"

namespace sacred {

void draw_loading_text(Image&, const std::string&) {}

}  // namespace sacred
