#pragma once
// BMP-Leser für die Ladebilder PAK/loading0.bmp, loading1.bmp, LoadingUW00.bmp, LoadingUW01.bmp,
// loadgame.bmp und savegame.bmp (Meilenstein 10).
//
// Aufbau (OpenSacred docs/02-data-formats.md §11 "Loading screens"; belegt an allen sechs Dateien der
// GOG 2.28 durch tests/test_ui.cpp): BITMAPFILEHEADER (14 Byte, "BM", Offset der Pixel bei +10),
// BITMAPINFOHEADER (40 Byte), 1024 x 768, 24 Bit, unkomprimiert (BI_RGB), Zeilen von unten, jede Zeile auf
// 4 Byte aufgefüllt; drei Dateien tragen 2 Byte hinter den Pixeln. Gelesen werden außerdem 32 Bit und
// 16 Bit 5-5-5 (laut OpenSacred hat die Steam-Fassung ein loading1.bmp mit 16 Bit) und Zeilen von oben
// (negative Höhe). Paletten und Kompression werden abgelehnt.
#include <string>

#include "core/bytes.h"
#include "core/image.h"

namespace sacred {

// Wirft std::runtime_error mit Grund, wenn die Daten kein lesbares BMP sind. Alpha immer 255.
Image decode_bmp(ByteView data);
Image load_bmp(const std::string& path);

}  // namespace sacred
