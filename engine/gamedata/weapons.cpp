#include "gamedata/weapons.h"

#include <cstring>
#include <stdexcept>

#include "core/file.h"
#include "gamedata/fixed_table.h"
#include "gamedata/table_fields.h"

namespace sacred {

ItemValues ItemValues::parse(ByteView v) {
    if (v.size < kSize) throw std::runtime_error("Item-Wertesatz zu kurz");
    ItemValues r;
    r.type = v.read<uint32_t>(0x00);
    r.flags = v.read<uint32_t>(0x04);
    r.price = v.read<uint32_t>(0x08);
    for (int i = 0; i < 8; ++i) r.sockets[i] = v.read<uint8_t>(0x0C + i);
    r.required_level = v.read<uint8_t>(0x14);
    for (int i = 0; i < 4; ++i) r.required[i] = v.read<uint8_t>(0x15 + i);
    r.level = v.read<uint8_t>(0x19);
    r.skill = v.read<uint8_t>(0x1A);
    r.skill_level = v.read<uint8_t>(0x1B);
    for (int i = 0; i < 4; ++i) {
        r.damage_min[i] = v.read<uint16_t>(0x1C + 2 * i);
        r.damage_max[i] = v.read<uint16_t>(0x24 + 2 * i);
        r.resist[i] = v.read<int16_t>(0x32 + 2 * i);
    }
    r.attack = v.read<int16_t>(0x2C);
    r.defense = v.read<int16_t>(0x2E);
    r.value_30 = v.read<int16_t>(0x30);
    for (int i = 0; i < 8; ++i) {
        r.bonus_condition[i] = v.read<uint16_t>(0x3A + 2 * i);
        r.bonus_effect[i] = v.read<uint32_t>(0x4A + 4 * i);
        r.bonus_value[i] = v.read<int16_t>(0x6A + 2 * i);
    }
    for (int i = 0; i < 7; ++i) r.legacy[i] = v.read<uint8_t>(0x7A + i);
    r.smith_level = v.read<uint8_t>(0x81);
    return r;
}

WeaponRecord WeaponRecord::parse(ByteView rec, ByteView reserve) {
    if (rec.size < kSize || reserve.size < kReserveSize) throw std::runtime_error("Weapon.pak: Satz zu kurz");
    WeaponRecord r;
    std::memcpy(r.raw.data(), rec.data, kSize);
    std::memcpy(r.reserve.data(), reserve.data, kReserveSize);
    r.preview_scale = rec.read<float>(0x00);
    for (int i = 0; i < 3; ++i) {
        r.preview_rotation[i] = rec.read<float>(0x04 + 4 * i);
        r.preview_offset[i] = rec.read<float>(0x10 + 4 * i);
    }
    r.width = rec.read<uint8_t>(0x1C);
    r.height = rec.read<uint8_t>(0x1D);
    r.weapon_kind = rec.read<uint8_t>(0x1E);
    for (int i = 0; i < 4; ++i) r.event_sets[i] = rec.read<uint8_t>(0x1F + i);
    r.set_number = rec.read<uint8_t>(0x23);
    r.parent = rec.read<uint32_t>(0x24);
    r.name = rec.read_string(0x28, 64);
    for (int i = 0; i < 6; ++i) r.slot_default[i] = rec.read<uint32_t>(0x68 + 4 * i);
    r.values = ItemValues::parse(rec.sub(0x80, ItemValues::kSize));
    return r;
}

WeaponTable WeaponTable::load(const std::string& path) {
    std::vector<uint8_t> data = read_file(path);
    apply_mod_rows_weapon(data);  // tables/Weapon.csv der aktiven Mods (table_fields.h)
    return parse({data.data(), data.size()});
}

WeaponTable WeaponTable::parse(ByteView file) {
    const FixedTableHeader h = read_fixed_header(file, "WPN", 8, WeaponRecord::kSize + WeaponRecord::kReserveSize);
    WeaponTable t;
    t.records_.reserve(h.count);
    const size_t reserve_base = 0x100 + size_t(h.count) * WeaponRecord::kSize;
    for (uint32_t i = 0; i < h.count; ++i) {
        t.records_.push_back(WeaponRecord::parse(file.sub(0x100 + size_t(i) * WeaponRecord::kSize, WeaponRecord::kSize),
                                                 file.sub(reserve_base + size_t(i) * WeaponRecord::kReserveSize,
                                                          WeaponRecord::kReserveSize)));
        t.by_id_.emplace(t.records_.back().id(), static_cast<int>(i));
    }
    return t;
}

const WeaponRecord* WeaponTable::find(uint32_t id) const {
    const int i = index_of(id);
    return i < 0 ? nullptr : &records_[size_t(i)];
}

int WeaponTable::index_of(uint32_t id) const {
    auto it = by_id_.find(id);
    return it == by_id_.end() ? -1 : it->second;
}

}  // namespace sacred
