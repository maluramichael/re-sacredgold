#include "gamedata/items.h"

#include <cstring>
#include <stdexcept>

#include "assets/pak.h"
#include "gamedata/weapons.h"

namespace sacred {

void ItemType::set_u16(size_t off, uint16_t v) {
    if (off + 2 > kSize) throw std::out_of_range("ItemType::set_u16");
    std::memcpy(raw.data() + off, &v, 2);
}

void ItemType::set_u32(size_t off, uint32_t v) {
    if (off + 4 > kSize) throw std::out_of_range("ItemType::set_u32");
    std::memcpy(raw.data() + off, &v, 4);
}

namespace {

// Liest alle Sätze eines ITM-Archivs; nur Plätze mit Verzeichnis-Flag 2 gelten als belegt
// (OpenSacred §6.1: die leeren Plätze von Items03.pak sind nicht 0, der Client liest nur Typ 2).
std::vector<ItemType> read_itm(const std::string& path) {
    PakFile pak(path);
    if (pak.magic() != "ITM" || pak.version() != 5)
        throw std::runtime_error("Items: unerwartete Kennung " + pak.magic() + " in " + path);
    std::vector<ItemType> out(pak.count());
    for (uint32_t i = 0; i < pak.count(); ++i) {
        const PakEntry& e = pak.entry(i);
        if (e.flags != 2) continue;
        if (e.size != ItemType::kSize) throw std::runtime_error("Items: Satzgröße " + std::to_string(e.size));
        pak.read(e.offset, out[i].raw.data(), ItemType::kSize);
        out[i].used = true;
    }
    return out;
}

}  // namespace

ItemTable ItemTable::load(const std::string& path) {
    ItemTable t;
    t.types_ = read_itm(path);
    if (t.types_.size() != kSlots) throw std::runtime_error("Items: erwartet 32768 Plätze in " + path);
    return t;
}

size_t ItemTable::apply_overlay(const std::string& path, uint32_t texture_offset) {
    std::vector<ItemType> ov = read_itm(path);
    size_t laid = 0;
    for (ItemType& r : ov) {
        if (!r.used || r.category() == 0) continue;
        const uint32_t slot = r.overlay_slot();
        if (slot >= types_.size()) continue;
        if (r.texture()) r.set_u32(0x08, r.texture() + texture_offset);
        if (r.effect_texture()) r.set_u32(0x66, r.effect_texture() + texture_offset);
        r.set_u32(0x70, 0);
        types_[slot] = r;
        ++laid;
    }
    return laid;
}

size_t ItemTable::used_count() const {
    size_t n = 0;
    for (const ItemType& t : types_) n += t.used ? 1 : 0;
    return n;
}

ItemType& ItemTable::at(size_t i) {
    if (i >= types_.size()) throw std::out_of_range("ItemTable::at");
    return types_[i];
}

InheritanceStats apply_weapon_inheritance(ItemTable& items, const WeaponTable& weapons, bool loader_fixes) {
    constexpr uint32_t kMaxType = 32351;  // 0x4257A0: 0 < Typ < 0x7E60
    InheritanceStats s;
    if (loader_fixes) {
        // 0x429950: Typen 0x20 bis 0x2C9, unabhängig von Weapon.pak, vor dem Lesen von Weapon.pak.
        for (uint32_t id = 32; id < 714 && id < items.size(); ++id) {
            ItemType& t = items.at(id);
            if (t.resource_id() != 0 && t.resource_id() != id) {
                t.set_u32(0x20, id);
                ++s.range_fixes;
            }
        }
    }
    for (size_t i = 0; i < weapons.size(); ++i) {
        const uint32_t id = weapons[i].id();
        if (id < 1 || id > kMaxType || id >= items.size()) continue;
        ItemType& t = items.at(id);
        t.set_u16(0x18, static_cast<uint16_t>(i));
        ++s.stamped;
        if (!loader_fixes) continue;
        if (id == 4053) t.raw[0x2E] = 6;  // 0x434100: Vergleich mit 0xFD5, Byte +0x2E des Typs
        if (t.resource_id() != 0 && t.resource_id() != id) {
            t.set_u32(0x20, id);
            ++s.resource_fixes;
        }
    }
    for (size_t i = 0; i < weapons.size(); ++i) {
        const uint32_t id = weapons[i].id();
        const uint32_t parent = weapons[i].parent;
        if (parent == 0) continue;
        if (id < 1 || id > kMaxType || parent < 1 || parent > kMaxType) continue;
        if (id >= items.size() || parent >= items.size()) continue;
        ItemType& dst = items.at(id);
        const uint16_t keep_weapon = dst.weapon_index();
        const uint32_t keep_resource = dst.resource_id();
        if (!dst.used) ++s.created;
        const ItemType src = items[parent];
        dst.raw = src.raw;
        dst.used = dst.used || src.used;
        dst.set_u16(0x18, keep_weapon);
        dst.set_u32(0x20, keep_resource ? keep_resource : id);
        ++s.inherited;
    }
    return s;
}

}  // namespace sacred
