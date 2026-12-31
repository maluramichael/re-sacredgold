#include "world/sectors.h"

#include <cstring>
#include <stdexcept>

#include "core/bytes.h"
#include "re/inflate.h"

namespace sacred {

Cell parse_cell(const uint8_t* p) {
    ByteView v(p, kCellBytes);
    Cell c;
    c.tile = v.read<uint32_t>(0x00);
    c.first_static = v.read<uint32_t>(0x04);
    c.dynamic = v.read<uint32_t>(0x08);
    c.first_floor = v.read<uint32_t>(0x0C);
    for (int i = 0; i < 4; ++i) {
        c.height[i] = int8_t(p[0x10 + i]);
        c.light[i] = p[0x14 + i];
        c.height2[i] = int8_t(p[0x18 + i]);
    }
    c.anchor_dx = int8_t(p[0x1C]);
    c.anchor_dy = int8_t(p[0x1D]);
    c.flags = p[0x1E];
    c.ground = p[0x1F];
    return c;
}

SectorArchive::SectorArchive(const std::string& keyx_path, const std::string& wldx_path)
    : by_index_(size_t(kSectorGrid) * kSectorGrid, -1), wldx_(std::make_unique<RandomAccessFile>(wldx_path)) {
    const std::vector<uint8_t> raw = read_file(keyx_path);  // 4,4 MB, einmal ganz gelesen
    ByteView v(raw.data(), raw.size());
    if (raw.size() < 0x100 || std::memcmp(raw.data(), "WLK", 3) != 0 || raw[3] != 5)
        throw std::runtime_error("keine sectors.keyx (WLK v5): " + keyx_path);
    for (int i = 0; i < 6; ++i) header_[size_t(i)] = v.read<int32_t>(4 + size_t(i) * 4);
    const uint32_t n = uint32_t(header_[0]);
    constexpr size_t kStride = 768;
    if (0x100 + uint64_t(n) * kStride != raw.size())
        throw std::runtime_error("sectors.keyx: Datensätze füllen die Datei nicht: " + keyx_path);
    keys_.resize(n);
    for (uint32_t i = 0; i < n; ++i) {
        ByteView r = v.sub(0x100 + size_t(i) * kStride, kStride);
        SectorKey& k = keys_[i];
        k.record = i;
        const uint32_t index = r.read<uint32_t>(0x20);
        if (index >= uint32_t(kSectorGrid * kSectorGrid))
            throw std::runtime_error("sectors.keyx: Sektorindex außerhalb des Rasters in Datensatz " +
                                     std::to_string(i));
        k.x = int(index % kSectorGrid);
        k.y = int(index / kSectorGrid);
        k.id = r.read<uint32_t>(0x24);
        for (size_t j = 0; j < 8; ++j) k.neighbours[j] = r.read<uint16_t>(0x2C + j * 2);
        k.layer_count = r.read<uint32_t>(0x6C);
        k.wldx_offset = r.read<uint32_t>(0xEC);
        k.packed_size = r.read<uint32_t>(0xF0);
        k.unpacked_size = r.read<uint32_t>(0x108);
        k.nature = r.read<uint8_t>(0x1D8);
        k.area = r.read<uint8_t>(0x2C0);
        k.music = r.read<uint32_t>(0x2D8);
        k.liquid_a = r.read<uint8_t>(0x2E0);
        k.liquid_b = r.read<uint8_t>(0x2E1);
        by_index_[index] = int32_t(i);
    }
}

const SectorKey* SectorArchive::find(int x, int y) const {
    if (x < 0 || y < 0 || x >= kSectorGrid || y >= kSectorGrid) return nullptr;
    const int32_t r = by_index_[size_t(y) * kSectorGrid + size_t(x)];
    return r < 0 ? nullptr : &keys_[size_t(r)];
}

std::vector<uint8_t> SectorArchive::inflate(const SectorKey& key) const {
    std::vector<uint8_t> packed = wldx_->read_at(key.wldx_offset, key.packed_size);
    std::vector<uint8_t> out =
        re::zlib_decompress(ByteView(packed.data(), packed.size()), key.unpacked_size, key.unpacked_size);
    if (out.size() != key.unpacked_size)
        throw std::runtime_error("Sektor " + std::to_string(key.x) + "," + std::to_string(key.y) + ": entpackt " +
                                 std::to_string(out.size()) + " statt " + std::to_string(key.unpacked_size) + " Byte");
    return out;
}

Sector SectorArchive::load(const SectorKey& key) const {
    Sector s;
    s.key = key;
    s.raw = inflate(key);
    if (s.raw.size() >= 256) {  // Anhang (sectors.h)
        const uint8_t* a = s.raw.data() + s.raw.size() - 256;
        for (int k = 0; k < 4; ++k) {
            if (!(a[4] & (1u << k))) continue;
            const uint8_t* e = a + 5 + 28 * k;
            if (e[0] == 4 && e[1] == 0) s.dungeon = true;
            if (e[1] != 0 || e[0] > 2) continue;
            const auto word = [e](int at) {
                return uint32_t(e[at]) | uint32_t(e[at + 1]) << 8 | uint32_t(e[at + 2]) << 16 |
                       uint32_t(e[at + 3]) << 24;
            };
            WeatherEntry w;
            w.type = e[0];
            w.off_min = word(2);
            w.off_max = word(6);
            w.on_min = word(10);
            w.on_max = word(14);
            w.lowest = e[18];
            w.highest = e[19];
            s.weather.push_back(w);
        }
    }
    const std::string where = "Sektor " + std::to_string(key.x) + "," + std::to_string(key.y);
    constexpr size_t kCellsAt = 0x20, kLayersAt = 0x20 + size_t(kSectorCells) * kSectorCells * kCellBytes;
    if (s.raw.size() < kLayersAt || key.layer_count > (s.raw.size() - kLayersAt) / 36)
        throw std::runtime_error(where + ": Block zu kurz");
    ByteView v(s.raw.data(), s.raw.size());
    s.name = v.read_string(0, 32);
    s.cells.resize(size_t(kSectorCells) * kSectorCells);
    for (size_t i = 0; i < s.cells.size(); ++i) s.cells[i] = parse_cell(s.raw.data() + kCellsAt + i * kCellBytes);
    s.layers.resize(key.layer_count);
    for (size_t i = 0; i < s.layers.size(); ++i) {
        ByteReader r(v, kLayersAt + i * 36);
        SectorLayer& l = s.layers[i];
        l.x = r.u32();
        l.y = r.u32();
        l.width = r.u16();
        l.height = r.u16();
        l.kind = r.u32();
        l.offset = r.u32();
        l.size = r.u32();
        if (uint64_t(l.offset) + l.size > s.raw.size()) throw std::runtime_error(where + ": Lage außerhalb des Blocks");
    }
    return s;
}

}  // namespace sacred
