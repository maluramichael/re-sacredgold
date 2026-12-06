#pragma once
// Ressourcen aus einer PE-Datei als Daten lesen, ohne sie zu laden oder auszuführen. Gebraucht für die Bilder,
// die Sacred.exe selbst trägt (z. B. die Ladebalken RT_BITMAP 112 und 113, docs/module-ui.md "Ladebildschirm").
//
// Aufbau nach der PE-Spezifikation (Microsoft "PE Format", .rsrc): Datenverzeichnis 2 zeigt auf einen Baum aus
// Typ, Nummer und Sprache; jeder Eintrag mit gesetztem Bit 31 führt zu einem Unterverzeichnis, die Blätter
// nennen RVA und Größe der Daten. RT_BITMAP-Ressourcen sind DIBs ohne BITMAPFILEHEADER.
#include <cstdint>
#include <vector>

#include "core/bytes.h"

namespace sacred {

// Bytes der Ressource (Typ, Nummer, erste Sprache), leer, wenn es sie nicht gibt. Wirft std::runtime_error bei
// einer Datei, die keine lesbare PE-Datei ist.
std::vector<uint8_t> pe_resource(ByteView pe, uint32_t type, uint32_t id);

// RT_BITMAP-Ressource als vollständige BMP-Datei (BITMAPFILEHEADER davor) für decode_bmp, leer, wenn sie fehlt.
std::vector<uint8_t> pe_bitmap_file(ByteView pe, uint32_t id);

}  // namespace sacred
