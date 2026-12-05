#pragma once
// Bilddateien für Mods: TGA und PNG lesen, TGA und PNG schreiben (Prüfdateien, Beispiel-Mod).
//
// TGA nach der Truevision-Beschreibung "Truevision TGA File Format Specification 2.0" (1989): 18 Byte Kopf
// (u8 Länge der Kennung, u8 Farbtabelle ja/nein, u8 Bildtyp, 5 Byte Farbtabelle, u16 x, u16 y, u16 Breite,
// u16 Höhe, u8 Bit je Pixel, u8 Beschreibung), danach Kennung, Farbtabelle, Bilddaten. Unterstützt: Typ 2/10
// (Echtfarbe ungepackt/RLE, 15, 16, 24, 32 Bit), 3/11 (Grau 8 Bit), 1/9 (Farbtabelle 8 Bit mit 15/16/24/32-Bit-
// Einträgen). Beschreibung Bit 5: erste Zeile oben, Bit 4: von rechts nach links.
//
// PNG nach der W3C-Empfehlung "Portable Network Graphics (PNG) Specification (Second Edition)" (2003):
// Signatur, Blöcke mit CRC-32 (geprüft), IHDR, PLTE, tRNS, IDAT (zusammengehängt, zlib über das eigene Inflate
// aus core/inflate), IEND. Alle Farbtypen (0, 2, 3, 4, 6) und Tiefen (1, 2, 4, 8, 16; 16 Bit wird auf 8 Bit
// gekürzt), alle fünf Zeilenfilter, Adam7-Zeilensprung. Gamma, Farbprofile und Textblöcke werden übergangen.
//
// Eigene Umsetzung, keine Fremdbibliothek. Ergebnis immer 0xAARRGGBB wie core/image.h.
#include <cstdint>
#include <string>
#include <vector>

#include "core/bytes.h"
#include "core/image.h"

namespace sacred {

// Wirft std::runtime_error mit lesbarer Meldung bei kaputten oder nicht unterstützten Dateien.
Image decode_tga(ByteView file);
Image decode_png(ByteView file);
// Nach Inhalt (PNG-Signatur, sonst TGA).
Image decode_image_file(ByteView file);
// Liest eine Datei und entpackt sie (decode_image_file), Meldungen nennen den Pfad.
Image load_image_file(const std::string& path);

// Nur Breite und Höhe aus dem Kopf (ohne zu entpacken), false wenn die Datei kein lesbares TGA oder PNG ist.
bool image_file_size(const std::string& path, int* width, int* height);

// TGA Typ 2 (rle = false) oder 10 (rle = true), 32 Bit, erste Zeile oben.
std::vector<uint8_t> encode_tga(const Image& img, bool rle = false);
// PNG Farbtyp 6, 8 Bit, ohne Zeilensprung, Filter je Zeile 0 bis 4 im Wechsel (damit Tests alle Filter
// prüfen), zlib-Strom aus ungepackten Deflate-Blöcken (kein Packer in der Engine; groß, aber gültig).
std::vector<uint8_t> encode_png(const Image& img);

// CRC-32 nach ISO 3309 (Polynom 0xEDB88320), wie PNG sie verlangt.
uint32_t crc32_iso(const uint8_t* data, size_t size, uint32_t crc = 0);

}  // namespace sacred
