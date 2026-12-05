#pragma once
// ZIP-Leser für den Launcher (Mods als .zip installieren, docs/launcher.md). Eigene Umsetzung nach der PKWARE-
// Beschreibung "APPNOTE.TXT - .ZIP File Format Specification" (Version 6.3.x), Abschnitte 4.3.6 (Aufbau), 4.3.7
// (lokaler Kopf, 30 Byte), 4.3.12 (Eintrag im zentralen Verzeichnis, 46 Byte) und 4.3.16 (Ende des zentralen
// Verzeichnisses, 22 Byte plus Kommentar). Entpackt wird mit dem eigenen Inflate aus engine/core/inflate (RFC 1951),
// die CRC-32 jedes Eintrags wird geprüft (crc32_iso aus core/image_file).
//
// Unterstützt: Methode 0 (gespeichert) und 8 (Deflate), Datendeskriptor (Bit 3, die Größen stehen dann im zentralen
// Verzeichnis), Namen in UTF-8 (Bit 11) oder Codepage 437. Abgelehnt: ZIP64, verschlüsselte Einträge (Bit 0), andere
// Methoden, Archive über mehrere Teile. Gelesen wird stückweise über RandomAccessFile, ein großes Archiv muss nicht
// in den Adressraum passen.
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace sacred {
class RandomAccessFile;
}

namespace sacred::launcher {

struct ZipEntry {
    std::string name;        // wie im Archiv, Trenner '/', in UTF-8
    uint16_t method = 0;     // 0 gespeichert, 8 Deflate
    uint16_t flags = 0;
    uint32_t crc = 0;
    uint32_t packed_size = 0;
    uint32_t size = 0;
    uint32_t local_offset = 0;
    bool directory = false;  // Name endet auf '/'
    bool symlink = false;    // Unix-Verknüpfung (externe Attribute, S_IFLNK): wird nie entpackt
};

class ZipReader {
public:
    // Liest das zentrale Verzeichnis. Wirft std::runtime_error mit Grund, wenn die Datei kein lesbares ZIP ist.
    explicit ZipReader(const std::string& path);
    ~ZipReader();
    ZipReader(const ZipReader&) = delete;
    ZipReader& operator=(const ZipReader&) = delete;

    const std::vector<ZipEntry>& entries() const { return entries_; }
    // Entpackt einen Eintrag und prüft Größe und CRC-32. Wirft bei Fehlern.
    std::vector<uint8_t> read(const ZipEntry& e) const;

private:
    std::unique_ptr<RandomAccessFile> file_;
    std::vector<ZipEntry> entries_;
};

// Prüft einen Eintragsnamen für das Entpacken und liefert ihn bereinigt (Trenner '/', ohne "./"-Teile und doppelte
// Trenner). false bei absoluten Pfaden ("/x", "\\x", "C:..."), Teilen "..", Doppelpunkten (Laufwerk, alternative
// Datenströme), Steuerzeichen, Windows-Gerätenamen (CON, NUL, COM1 ...) und leeren Namen.
bool safe_zip_path(const std::string& name, std::string* clean);

}  // namespace sacred::launcher
