#pragma once
// Tabellen, die das Gelände und die statischen Objekte zum Zeichnen brauchen: PAK/tiles.pak (Bodenkacheln),
// PAK/mixed.pak (Sprites der Statics) und von PAK/Items.pak nur die Felder, mit denen ein Static seinen
// Sprite, seine Zeichenliste und seinen Schatten findet. Alle drei passen klein in den Speicher.
//
// tiles.pak (ISO v3), 90.132 x 64 Byte (OpenSacred docs/02 §5.5, openheilig formats/world-sectors.md
// "tiles.pak", belegt an allen Datensätzen in test_world):
//   +0x00 char[32] Quellname isoNNNN.tga   +0x20 u32 texture.pak-Eintrag   +0x24 u32 Raute = Index % 18
//   +0x28 u32 0   +0x2C u32 65536   +0x30 16 Nullbytes. Je 18 Kacheln teilen Namen und Textur (5.008 Blätter).
//
// mixed.pak (MIX v0), 32.096 Einträge (OpenSacred docs/02 §3.3, openheilig formats/pak-containers.md):
//   Eintrag 0: 16 Byte (u32 99, Dateigröße - 16, u32 16, 0xCCCCCCCC)
//   Sprite: u32 n, u16 Breite, u16 Höhe, i16 dx, i16 dy (nicht anwenden, siehe unten), u32 0xCCCCCCCC,
//           dann n Stücke zu 64 Byte: char[32] Atlas (MIXnnnn.444), u32 texture.pak-Eintrag,
//           u16 x1, y1, x0, y0 (Stück in Sprite-Pixeln, belegt: x1/y1 zuerst), u32 0, f32 u0, v0, u1, v1
//   dx, dy ist die Verneinung der kleinsten Stückecke; der Sprite liegt mit seiner Ecke (0, 0) auf der Lage
//   des Statics (openheilig "mixed.pak - the header anchor must NOT be applied").
//
// Items.pak (ITM v5), 32.768 x 128 Byte, Verzeichnistyp 2 = belegt (OpenSacred docs/02 §6.1):
//   +0x00 u8 Art (als u32 gelesen: Typflags, Bit 0x4 Unterlage, 0x200 oberes Stockwerk, 0x10000 Schatten,
//         0x20000 Licht, 0x800000 Liste 4)   +0x04 u32 Atlas der Miniaturen   +0x10 u32 mixed.pak-Sprite
//   +0x37 char[32] Name   +0x5B u16 Schattenzelle in SHADOW_TREE00   +0x5D i16, +0x5F i16 halber Fußversatz
//   +0x63 u8 Form (0 Rechteck, sonst nach rechts geneigt)   +0x64 u16 Größe s
#include <cstdint>
#include <string>
#include <vector>

namespace sacred {

constexpr int kDiamondCount = 18;

struct TileInfo {
    uint32_t texture = 0;  // texture.pak-Eintrag des Blatts
    uint8_t diamond = 0;   // 0..17
};

class TileTable {
public:
    explicit TileTable(const std::string& path);
    uint32_t count() const { return uint32_t(tiles_.size()); }
    const TileInfo& tile(uint32_t i) const { return tiles_.at(i); }
    bool valid(uint32_t i) const { return i < tiles_.size(); }
    // Quellname der Kachelgruppe (isoNNNN.tga), je 18 Kacheln einer.
    const std::string& group_name(uint32_t i) const { return names_.at(i / kDiamondCount); }
    uint32_t group_count() const { return uint32_t(names_.size()); }
    // Prüfwerte beim Lesen: Kacheln, deren Raute nicht Index % 18 ist, und Gruppen mit uneinheitlichem
    // Namen oder Textur, und Datensätze mit unerwarteten festen Feldern.
    uint32_t bad_diamonds = 0, mixed_groups = 0, bad_constants = 0;

private:
    std::vector<TileInfo> tiles_;
    std::vector<std::string> names_;
};

struct SpritePiece {
    uint32_t texture = 0;                    // texture.pak-Eintrag des Atlas
    int16_t x0 = 0, y0 = 0, x1 = 0, y1 = 0;  // im Sprite
    float u0 = 0, v0 = 0, u1 = 0, v1 = 0;    // im Atlas, Bruchteile
};

struct Sprite {
    uint16_t width = 0, height = 0;
    int16_t dx = 0, dy = 0;
    uint32_t first_piece = 0, piece_count = 0;
};

class SpriteTable {
public:
    explicit SpriteTable(const std::string& path);
    uint32_t count() const { return uint32_t(sprites_.size()); }
    const Sprite& sprite(uint32_t i) const { return sprites_.at(i); }
    bool valid(uint32_t i) const { return i < sprites_.size(); }
    const SpritePiece& piece(uint32_t i) const { return pieces_[i]; }
    uint32_t piece_count() const { return uint32_t(pieces_.size()); }

private:
    std::vector<Sprite> sprites_;
    std::vector<SpritePiece> pieces_;
};

enum ItemTypeFlags : uint32_t {
    kTypeUnderlay = 0x4,
    kTypeUpperFloor = 0x200,
    kTypeShadow = 0x10000,
    kTypeLight = 0x20000,
    kTypeTopList = 0x800000,
};

struct StaticItemType {
    bool used = false;
    uint32_t flags = 0;                    // +0x00 als u32
    uint8_t kind = 0;                      // +0x00 als u8
    uint32_t mini_atlas = 0;               // +0x04
    uint32_t sprite = 0;                   // +0x10
    uint16_t light_radius = 0;             // +0x32, nur mit kTypeLight
    uint16_t shadow_cell = 0;              // +0x5B
    int16_t shadow_dx = 0, shadow_dy = 0;  // +0x5D, +0x5F (Hälften)
    uint8_t shadow_shape = 0;              // +0x63
    uint16_t shadow_size = 0;              // +0x64
    std::string name;                      // +0x37
};

class ItemTypes {
public:
    explicit ItemTypes(const std::string& path);
    uint32_t count() const { return uint32_t(types_.size()); }
    const StaticItemType& type(uint32_t i) const;
    uint32_t used_count() const { return used_; }

private:
    std::vector<StaticItemType> types_;
    uint32_t used_ = 0;
    StaticItemType empty_;
};

}  // namespace sacred
