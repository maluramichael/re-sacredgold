#pragma once
// Texturen aus PAK/texture.pak (TEX v3) und den Zusatzarchiven (texture03.pak).
//
// Eintrag (80 Byte Kopf, gepackt, Formatwissen aus OpenSacred docs/02 §3.1 und
// openheilig formats/pak-containers.md, belegt an allen 25.535 Einträgen in test_assets):
//   +0x00 char[32] Name (*.TGA oder MIXnnnn.444, nicht immer nullterminiert, nicht eindeutig)
//   +0x20 u16 Breite, +0x22 u16 Höhe
//   +0x24 u8  Format: 4 = ARGB4444 zlib-gepackt, 6 = A8R8G8B8 ungepackt, 0 = leer
//   +0x25 u32 Datengröße (bei Format 4 nur Obergrenze, der zlib-Strom bestimmt seine Länge)
//   +0x50 Daten
//
// Mods (mods/mod_set.h): liegt im aktiven ModSet ein Bild textures/<Name ohne Endung>.png oder .tga, ersetzt es
// jeden Eintrag dieses Namens. info() nennt dann Größe und Format des Ersatzes (Format 6, ARGB8888), decode()
// liest die Datei. Die Archivreihenfolge und die Nummern bleiben, neue Einträge kommen nicht hinzu.
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "assets/pak.h"
#include "core/image.h"

namespace sacred {

struct TextureInfo {
    std::string name;
    uint16_t width = 0;
    uint16_t height = 0;
    uint8_t format = 0;
    uint32_t data_size = 0;
};

enum TextureFormat : uint8_t { kTexEmpty = 0, kTexArgb4444Zlib = 4, kTexArgb8888 = 6 };

// Ein TEX-Archiv. Kopfdaten aller Einträge werden beim Öffnen gelesen (25.535 x 80 Byte verteilt
// über 860 MB: einmal durchlaufen, danach liegt alles im Speicher).
class TextureArchive {
public:
    explicit TextureArchive(const std::string& path);

    const PakFile& pak() const { return pak_; }
    uint32_t count() const { return uint32_t(infos_.size()); }
    const TextureInfo& info(uint32_t i) const;

    // Entpackt Eintrag i nach 0xAARRGGBB. Leere Einträge geben ein leeres Bild.
    Image decode(uint32_t i) const;

    // Erster Eintrag mit diesem Namen (Groß-/Kleinschreibung egal), -1 wenn keiner.
    int find(const std::string& name) const;

    // Eintrag i wird durch eine lose Datei eines Mods ersetzt.
    bool replaced(uint32_t i) const { return loose_.find(i) != loose_.end(); }
    size_t replaced_count() const { return loose_.size(); }

private:
    PakFile pak_;
    std::map<uint32_t, std::string> loose_;  // Eintrag -> Ersatzbild aus einem Mod
    std::vector<TextureInfo> infos_;
    std::map<std::string, uint32_t> by_name_;  // Name in Großbuchstaben
};

// ARGB4444 (A im obersten Halbbyte, D3DFMT_A4R4G4B4) nach 0xAARRGGBB, Halbbyte x 17.
inline uint32_t argb4444_to_8888(uint16_t p) {
    const uint32_t a = (p >> 12) & 15, r = (p >> 8) & 15, g = (p >> 4) & 15, b = p & 15;
    return (a * 17) << 24 | (r * 17) << 16 | (g * 17) << 8 | (b * 17);
}

std::string to_upper_ascii(std::string s);

}  // namespace sacred
