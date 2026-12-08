#include "world/tables.h"

#include <cstring>
#include <stdexcept>

#include "core/bytes.h"
#include "core/file.h"

namespace sacred {
namespace {

// Liest eine ganze kleine PAK-Datei und prüft Kennung und Version; gibt die Zahl der Einträge zurück.
uint32_t open_small_pak(const std::vector<uint8_t>& raw, const std::string& path, const char* magic, int version) {
    if (raw.size() < 0x100 || std::memcmp(raw.data(), magic, 3) != 0 || raw[3] != version)
        throw std::runtime_error(std::string("keine ") + magic + "-Datei: " + path);
    const uint32_t n = ByteView(raw.data(), raw.size()).read<uint32_t>(4);
    if (0x100 + uint64_t(n) * 12 > raw.size()) throw std::runtime_error("Verzeichnis länger als die Datei: " + path);
    return n;
}

}  // namespace

TileTable::TileTable(const std::string& path) {
    const std::vector<uint8_t> raw = read_file(path);
    const uint32_t n = open_small_pak(raw, path, "ISO", 3);
    ByteView v(raw.data(), raw.size());
    tiles_.resize(n);
    for (uint32_t i = 0; i < n; ++i) {
        const uint32_t off = v.read<uint32_t>(0x100 + size_t(i) * 12 + 4);
        ByteView r = v.sub(off, 64);
        TileInfo& t = tiles_[i];
        t.texture = r.read<uint32_t>(0x20);
        const uint32_t diamond = r.read<uint32_t>(0x24);
        if (diamond != i % kDiamondCount) ++bad_diamonds;
        t.diamond = uint8_t(i % kDiamondCount);
        if (r.read<uint32_t>(0x28) != 0 || r.read<uint32_t>(0x2C) != 65536) ++bad_constants;
        const std::string name = r.read_string(0, 32);
        if (i % kDiamondCount == 0) {
            names_.push_back(name);
        } else if (name != names_.back() || t.texture != tiles_[i - 1].texture) {
            ++mixed_groups;
        }
    }
}

SpriteTable::SpriteTable(const std::string& path) {
    const std::vector<uint8_t> raw = read_file(path);
    const uint32_t n = open_small_pak(raw, path, "MIX", 0);
    ByteView v(raw.data(), raw.size());
    sprites_.resize(n);
    for (uint32_t i = 1; i < n; ++i) {  // Eintrag 0 ist der 16-Byte-Kopf ohne Sprite
        const uint32_t off = v.read<uint32_t>(0x100 + size_t(i) * 12 + 4);
        const uint32_t size = v.read<uint32_t>(0x100 + size_t(i) * 12 + 8);
        ByteReader r(v.sub(off, size));
        Sprite& s = sprites_[i];
        const uint32_t count = r.u32();
        s.width = r.u16();
        s.height = r.u16();
        s.dx = r.read<int16_t>();
        s.dy = r.read<int16_t>();
        r.skip(4);
        if (16 + uint64_t(count) * 64 != size)
            throw std::runtime_error("mixed.pak: Sprite " + std::to_string(i) + " passt nicht zur Eintragsgröße");
        s.first_piece = uint32_t(pieces_.size());
        s.piece_count = count;
        for (uint32_t k = 0; k < count; ++k) {
            SpritePiece p;
            r.skip(32);  // Atlasname, der Eintrag folgt als Zahl
            p.texture = r.u32();
            p.x1 = r.read<int16_t>();
            p.y1 = r.read<int16_t>();
            p.x0 = r.read<int16_t>();
            p.y0 = r.read<int16_t>();
            r.skip(4);
            p.u0 = r.read<float>();
            p.v0 = r.read<float>();
            p.u1 = r.read<float>();
            p.v1 = r.read<float>();
            pieces_.push_back(p);
        }
    }
}

ItemTypes::ItemTypes(const std::string& path) {
    const std::vector<uint8_t> raw = read_file(path);
    const uint32_t n = open_small_pak(raw, path, "ITM", 5);
    ByteView v(raw.data(), raw.size());
    types_.resize(n);
    for (uint32_t i = 0; i < n; ++i) {
        const uint32_t dir_type = v.read<uint32_t>(0x100 + size_t(i) * 12);
        const uint32_t off = v.read<uint32_t>(0x100 + size_t(i) * 12 + 4);
        if (dir_type != 2) continue;  // 0 = leerer Platz (OpenSacred docs/02 §6.1)
        ByteView r = v.sub(off, 128);
        StaticItemType& t = types_[i];
        t.used = true;
        ++used_;
        t.flags = r.read<uint32_t>(0x00);
        t.kind = r.read<uint8_t>(0x00);
        t.mini_atlas = r.read<uint32_t>(0x04);
        t.sprite = r.read<uint32_t>(0x10);
        t.light_radius = r.read<uint16_t>(0x32);
        t.name = r.read_string(0x37, 32);
        t.shadow_cell = r.read<uint16_t>(0x5B);
        t.shadow_dx = r.read<int16_t>(0x5D);
        t.shadow_dy = r.read<int16_t>(0x5F);
        t.shadow_shape = r.read<uint8_t>(0x63);
        t.shadow_size = r.read<uint16_t>(0x64);
    }
}

const StaticItemType& ItemTypes::type(uint32_t i) const {
    return i < types_.size() ? types_[i] : empty_;
}

}  // namespace sacred
