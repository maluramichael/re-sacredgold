#include "gamedata/creatures.h"

#include <cstring>

#include "core/file.h"
#include "gamedata/fixed_table.h"
#include "gamedata/table_fields.h"

namespace sacred {

CreatureRecord CreatureRecord::parse(ByteView rec) {
    CreatureRecord r;
    std::memcpy(r.raw.data(), rec.sub(0, kSize).data, kSize);
    r.id = rec.read<uint32_t>(0x00);
    r.creature_class = rec.read<uint8_t>(0x04);
    r.byte_05 = rec.read<uint8_t>(0x05);
    r.flags = rec.read<uint8_t>(0x06);
    r.byte_07 = rec.read<uint8_t>(0x07);
    r.exp_a = rec.read<uint16_t>(0x08);
    r.exp_b = rec.read<uint16_t>(0x0A);
    for (int i = 0; i < 6; ++i) r.base[i] = rec.read<uint8_t>(0x0C + i);
    for (int i = 0; i < 2; ++i) {
        r.bytes_12[i] = rec.read<uint8_t>(0x12 + i);
        r.skills[i] = rec.read<uint8_t>(0x14 + i);
    }
    for (int i = 0; i < 16; ++i) r.skills_extra[i] = rec.read<uint8_t>(0x16 + i);
    r.speed_walk = rec.read<uint16_t>(0x26);
    r.speed_run = rec.read<uint16_t>(0x28);
    for (int i = 0; i < 6; ++i) {
        r.bonus_kind[i] = rec.read<uint8_t>(0x2A + 2 * i);
        r.bonus_target[i] = rec.read<uint8_t>(0x2B + 2 * i);
        r.bonus_value[i] = rec.read<uint8_t>(0x36 + i);
        r.bonus_class[i] = rec.read<uint8_t>(0x3C + i);
    }
    for (int k = 0; k < 4; ++k)
        for (int d = 0; d < 5; ++d) r.damping[k][d] = rec.read<uint8_t>(0x42 + 5 * k + d);
    return r;
}

CreatureTable CreatureTable::load(const std::string& path) {
    std::vector<uint8_t> data = read_file(path);
    apply_mod_rows_creature(data);  // tables/Creature.csv der aktiven Mods (table_fields.h)
    return parse({data.data(), data.size()});
}

CreatureTable CreatureTable::parse(ByteView file) {
    const FixedTableHeader h = read_fixed_header(file, "CIF", 0, CreatureRecord::kSize);
    CreatureTable t;
    t.records_.reserve(h.count);
    for (uint32_t i = 0; i < h.count; ++i) {
        t.records_.push_back(CreatureRecord::parse(file.sub(0x100 + size_t(i) * CreatureRecord::kSize,
                                                            CreatureRecord::kSize)));
        t.by_id_.emplace(t.records_.back().id, size_t(i));
    }
    return t;
}

const CreatureRecord* CreatureTable::find(uint32_t id) const {
    auto it = by_id_.find(id);
    return it == by_id_.end() ? nullptr : &records_[it->second];
}

}  // namespace sacred
