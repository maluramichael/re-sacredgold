#include "gamedata/table_fields.h"

#include <cstdlib>
#include <cstring>
#include <map>

#include "core/log.h"
#include "gamedata/creatures.h"
#include "gamedata/items.h"
#include "gamedata/weapons.h"
#include "mods/mod_set.h"

namespace sacred {
namespace {

std::string lower(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    return s;
}

uint8_t type_size(FieldType t) {
    switch (t) {
        case FieldType::U8:
        case FieldType::I8:
            return 1;
        case FieldType::U16:
        case FieldType::I16:
            return 2;
        default:
            return 4;
    }
}

void add(std::vector<TableField>& v, const char* name, uint16_t off, FieldType t) {
    TableField f;
    f.name = name;
    f.offset = off;
    f.type = t;
    f.size = type_size(t);
    v.push_back(f);
}

void add_array(std::vector<TableField>& v, const char* name, uint16_t off, FieldType t, int count, int stride = 0) {
    const int step = stride ? stride : type_size(t);
    for (int i = 0; i < count; ++i)
        add(v, (std::string(name) + "_" + std::to_string(i)).c_str(), uint16_t(off + i * step), t);
}

void add_text(std::vector<TableField>& v, const char* name, uint16_t off, uint8_t size) {
    TableField f;
    f.name = name;
    f.offset = off;
    f.type = FieldType::Text;
    f.size = size;
    v.push_back(f);
}

// Items.pak, Offsets aus items.h. Nicht aufgenommen: +0x18/+0x1A (setzt der Lader), +0x70 (Zwischenspeicher).
std::vector<TableField> make_items() {
    using T = FieldType;
    std::vector<TableField> v;
    add(v, "kind", 0x00, T::U8);
    add(v, "item_class", 0x01, T::U8);
    add(v, "subclass", 0x02, T::U8);
    add(v, "flags_word", 0x00, T::U32);
    add(v, "mini_atlas", 0x04, T::U32);
    add(v, "texture", 0x08, T::U32);
    add(v, "color", 0x0C, T::U32);
    add(v, "sprite", 0x10, T::U32);
    add(v, "hit_size", 0x14, T::U32);
    add(v, "book_text", 0x1C, T::U32);
    add(v, "resource_id", 0x20, T::U32);
    add(v, "sound_profile", 0x24, T::U32);
    add(v, "category", 0x2E, T::U8);
    add(v, "light_radius", 0x32, T::U16);
    add_text(v, "name", 0x37, 32);
    add(v, "angle", 0x57, T::F32);
    add(v, "shadow_cell", 0x5B, T::U16);
    add(v, "shadow_x", 0x5D, T::I16);
    add(v, "shadow_y", 0x5F, T::I16);
    add(v, "shadow_shape", 0x63, T::U8);
    add(v, "shadow_size", 0x64, T::U16);
    add(v, "effect_texture", 0x66, T::U32);
    add(v, "gib_set", 0x6F, T::U8);
    return v;
}

// Weapon.pak, Offsets aus weapons.h (Satz) und ItemValues (+0x80). +0x80 (Item-Typ = Nummer) ist nicht änderbar.
std::vector<TableField> make_weapon() {
    using T = FieldType;
    std::vector<TableField> v;
    add(v, "preview_scale", 0x00, T::F32);
    add_array(v, "preview_rotation", 0x04, T::F32, 3);
    add_array(v, "preview_offset", 0x10, T::F32, 3);
    add(v, "width", 0x1C, T::U8);
    add(v, "height", 0x1D, T::U8);
    add(v, "weapon_kind", 0x1E, T::U8);
    add_array(v, "event_sets", 0x1F, T::U8, 4);
    add(v, "set_number", 0x23, T::U8);
    add(v, "parent", 0x24, T::U32);
    add_text(v, "name", 0x28, 64);
    const uint16_t b = 0x80;
    add(v, "flags", b + 0x04, T::U32);
    add(v, "price", b + 0x08, T::U32);
    add_array(v, "sockets", b + 0x0C, T::U8, 8);
    add(v, "required_level", b + 0x14, T::U8);
    add_array(v, "required", b + 0x15, T::U8, 4);
    add(v, "level", b + 0x19, T::U8);
    add(v, "skill", b + 0x1A, T::U8);
    add(v, "skill_level", b + 0x1B, T::U8);
    add_array(v, "damage_min", b + 0x1C, T::U16, 4);
    add_array(v, "damage_max", b + 0x24, T::U16, 4);
    add(v, "attack", b + 0x2C, T::I16);
    add(v, "defense", b + 0x2E, T::I16);
    add(v, "value_30", b + 0x30, T::I16);
    add_array(v, "resist", b + 0x32, T::I16, 4);
    add_array(v, "bonus_condition", b + 0x3A, T::U16, 8);
    add_array(v, "bonus_effect", b + 0x4A, T::U32, 8);
    add_array(v, "bonus_value", b + 0x6A, T::I16, 8);
    add(v, "smith_level", b + 0x81, T::U8);
    return v;
}

// Creature.pak, Offsets aus creatures.h. +0x00 (Kennung = Nummer) ist nicht änderbar.
std::vector<TableField> make_creature() {
    using T = FieldType;
    std::vector<TableField> v;
    add(v, "creature_class", 0x04, T::U8);
    add(v, "flags", 0x06, T::U8);
    add(v, "exp_a", 0x08, T::U16);
    add(v, "exp_b", 0x0A, T::U16);
    add_array(v, "base", 0x0C, T::U8, 6);
    add_array(v, "skills", 0x14, T::U8, 2);
    add_array(v, "skills_extra", 0x16, T::U8, 16);
    add(v, "speed_walk", 0x26, T::U16);
    add(v, "speed_run", 0x28, T::U16);
    add_array(v, "bonus_kind", 0x2A, T::U8, 6, 2);
    add_array(v, "bonus_target", 0x2B, T::U8, 6, 2);
    add_array(v, "bonus_value", 0x36, T::U8, 6);
    add_array(v, "bonus_class", 0x3C, T::U8, 6);
    for (int k = 0; k < 4; ++k)
        add_array(v, ("damping_" + std::to_string(k)).c_str(), uint16_t(0x42 + 5 * k), T::U8, 5);
    return v;
}

bool parse_type(const std::string& s, FieldType* t) {
    static const std::map<std::string, FieldType> kTypes = {
        {"u8", FieldType::U8},   {"i8", FieldType::I8},   {"u16", FieldType::U16}, {"i16", FieldType::I16},
        {"u32", FieldType::U32}, {"i32", FieldType::I32}, {"f32", FieldType::F32}};
    auto it = kTypes.find(s);
    if (it == kTypes.end()) return false;
    *t = it->second;
    return true;
}

// Legt die Zeilen einer Tabelle auf Sätze, die find(id) liefert. rec_size: Satzgröße, protected_off: nicht
// änderbare Nummernstelle (4 Byte).
template <typename Find>
size_t apply_rows(const char* table, size_t rec_size, int protected_off, Find&& find) {
    const std::shared_ptr<const ModSet> mods = active_mods();
    const std::vector<ModTableRow> rows = mods->table(table);
    if (rows.empty()) return 0;
    size_t changed = 0;
    for (const ModTableRow& row : rows) {
        uint8_t* rec = find(row.id);
        if (!rec) {
            log_line("Mod-Tabelle %s: Nummer %u gibt es nicht, Zeile übergangen", table, row.id);
            continue;
        }
        bool any = false;
        for (const ModTableCell& cell : row.cells) {
            TableField f;
            std::string err;
            if (!resolve_table_field(table, cell.column, rec_size, &f, &err)) {
                log_line("Mod-Tabelle %s %u: %s", table, row.id, err.c_str());
                continue;
            }
            if (protected_off >= 0 && int(f.offset) < protected_off + 4 && int(f.offset + f.size) > protected_off) {
                log_line("Mod-Tabelle %s %u: Spalte %s überschreibt die Nummer, übergangen", table, row.id,
                         cell.column.c_str());
                continue;
            }
            if (!write_table_field(rec, f, cell.value, &err)) {
                log_line("Mod-Tabelle %s %u.%s: %s", table, row.id, cell.column.c_str(), err.c_str());
                continue;
            }
            any = true;
        }
        if (any) ++changed;
    }
    log_line("Mods: %zu Sätze in %s geändert", changed, table);
    return changed;
}

// Satz mit Nummer id in einer Datei mit PAK-Kopf und Sätzen fester Länge ab 0x100 (Nummer bei id_off).
uint8_t* find_fixed(std::vector<uint8_t>& file, size_t stride, size_t id_off, uint32_t id) {
    if (file.size() < 0x100) return nullptr;
    uint32_t count = 0;
    std::memcpy(&count, file.data() + 4, 4);
    for (uint32_t i = 0; i < count; ++i) {
        const size_t off = 0x100 + size_t(i) * stride;
        if (off + stride > file.size()) break;
        uint32_t v = 0;
        std::memcpy(&v, file.data() + off + id_off, 4);
        if (v == id) return file.data() + off;
    }
    return nullptr;
}

}  // namespace

const std::vector<TableField>& table_fields(const std::string& table) {
    static const std::vector<TableField> items = make_items(), weapon = make_weapon(), creature = make_creature(), none;
    const std::string t = lower(table);
    if (t == "items") return items;
    if (t == "weapon") return weapon;
    if (t == "creature") return creature;
    return none;
}

bool resolve_table_field(const std::string& table, const std::string& column, size_t rec_size, TableField* out,
                         std::string* error) {
    const std::string c = lower(column);
    const size_t at = c.find('@');
    if (at != std::string::npos) {
        TableField f;
        int64_t off = 0;
        if (!parse_type(c.substr(0, at), &f.type) || !parse_mod_int(c.substr(at + 1), &off) || off < 0) {
            if (error)
                *error = "Spalte " + column + ": erwartet <typ>@<offset> mit typ u8, i8, u16, i16, u32, i32, f32";
            return false;
        }
        f.name = column;
        f.offset = uint16_t(off);
        f.size = type_size(f.type);
        if (uint64_t(off) + f.size > rec_size) {
            if (error)
                *error = "Spalte " + column + " liegt hinter dem Satzende (" + std::to_string(rec_size) + " Byte)";
            return false;
        }
        *out = f;
        return true;
    }
    for (const TableField& f : table_fields(table))
        if (f.name == c) {
            *out = f;
            return true;
        }
    if (error) *error = "unbekannte Spalte " + column;
    return false;
}

bool write_table_field(uint8_t* rec, const TableField& f, const std::string& value, std::string* error) {
    if (f.type == FieldType::Text) {
        std::memset(rec + f.offset, 0, f.size);
        // NOLINTNEXTLINE(bugprone-not-null-terminated-result): Feld ist genullt, ein zu langer Text endet vor size.
        std::memcpy(rec + f.offset, value.data(), value.size() < f.size ? value.size() : size_t(f.size - 1));
        return true;
    }
    if (f.type == FieldType::F32) {
        char* end = nullptr;
        const float v = std::strtof(value.c_str(), &end);
        if (!end || *end != 0 || value.empty()) {
            if (error) *error = "keine Kommazahl: " + value;
            return false;
        }
        std::memcpy(rec + f.offset, &v, 4);
        return true;
    }
    int64_t v = 0;
    if (!parse_mod_int(value, &v)) {
        if (error) *error = "keine Zahl: " + value;
        return false;
    }
    int64_t lo = 0, hi = 0;
    switch (f.type) {
        case FieldType::U8:
            hi = 0xFF;
            break;
        case FieldType::I8:
            lo = -128;
            hi = 127;
            break;
        case FieldType::U16:
            hi = 0xFFFF;
            break;
        case FieldType::I16:
            lo = -32768;
            hi = 32767;
            break;
        case FieldType::U32:
            hi = 0xFFFFFFFFll;
            break;
        default:
            lo = -2147483648ll;
            hi = 2147483647ll;
            break;
    }
    if (v < lo || v > hi) {
        if (error) *error = value + " außerhalb von " + std::to_string(lo) + ".." + std::to_string(hi);
        return false;
    }
    const uint32_t u = uint32_t(v);
    for (uint8_t i = 0; i < f.size; ++i) rec[f.offset + i] = uint8_t(u >> (8 * i));
    return true;
}

size_t apply_mod_rows_weapon(std::vector<uint8_t>& file) {
    const size_t stride = WeaponRecord::kSize;
    return apply_rows("Weapon", stride, 0x80, [&](uint32_t id) { return find_fixed(file, stride, 0x80, id); });
}

size_t apply_mod_rows_creature(std::vector<uint8_t>& file) {
    const size_t stride = CreatureRecord::kSize;
    return apply_rows("Creature", stride, 0x00, [&](uint32_t id) { return find_fixed(file, stride, 0x00, id); });
}

size_t apply_mod_rows_items(ItemTable& items) {
    return apply_rows("Items", ItemType::kSize, -1, [&](uint32_t id) -> uint8_t* {
        if (id == 0 || id >= items.size()) return nullptr;
        ItemType& t = items.at(id);
        t.used = true;
        return t.raw.data();
    });
}

}  // namespace sacred
