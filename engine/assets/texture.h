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

private:
    PakFile pak_;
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
