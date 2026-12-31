#include "gamedata/original_save_write.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>

#include "gamedata/am_container.h"
#include "re/deflate.h"
#include "re/inflate.h"

namespace sacred {
namespace {

using Bytes = std::vector<uint8_t>;

// Abschnitte (Kennungen wie in gamedata/original_save.cpp, Schreiber cEngine::save 0x619BF0).
constexpr uint32_t kSecDescriptor = 0x95;
constexpr uint32_t kSecName = 0x83;
constexpr uint32_t kSecSectors = 0x81;
constexpr uint32_t kSecCalendar = 0x8B;
constexpr uint32_t kSecPicture = 0x93;
constexpr uint32_t kSecObjects = 0xA0;
constexpr uint32_t kSecQuests = 0xA1;
constexpr uint32_t kSecSummary = 0xC3;
constexpr uint32_t kSecContainers = 0x8D;
constexpr uint32_t kSecCursor = 0x98;

constexpr size_t kDirectory = 0x100, kSlots = 64, kFirstSection = kDirectory + 12 * kSlots;
constexpr size_t kPictureBytes = 128 * 96 * 2;
constexpr size_t kCreatureStream = 1229;  // wie creature_stream() im Leser: so viele Byte ab der Marke - 16
constexpr uint32_t kSectorEntered = 0x20000;
constexpr uint32_t kRecordMarker = 0xBAADBEEFu;
constexpr uint32_t kObjectMarker = 0xFEEDF00Du;
constexpr uint32_t kCarriedFlags = 0x402;
constexpr size_t kContainerStride = 4448;

template <typename T>
void poke(Bytes& b, size_t at, T v) {
    if (at > b.size() || sizeof(T) > b.size() - at) throw std::runtime_error("Spielstand schreiben: Stelle außerhalb");
    std::memcpy(b.data() + at, &v, sizeof(T));
}

template <typename T>
T peek(const Bytes& b, size_t at) {
    return ByteView(b.data(), b.size()).read<T>(at);
}

// UTF-8 nach Windows-1252 (Gegenstück zu from_cp1252 im Leser); was nicht darstellbar ist, wird zu '?'.
std::string to_cp1252(const std::string& s) {
    static const uint16_t high[32] = {0x20AC, 0,      0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
                                      0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0,      0x017D, 0,
                                      0,      0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
                                      0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0,      0x017E, 0x0178};
    std::string out;
    for (size_t i = 0; i < s.size();) {
        const uint8_t c = uint8_t(s[i]);
        uint32_t u = c;
        size_t len = 1;
        if (c >= 0xF0)
            u = c & 7, len = 4;
        else if (c >= 0xE0)
            u = c & 15, len = 3;
        else if (c >= 0xC0)
            u = c & 31, len = 2;
        else if (c >= 0x80)
            u = 0xFFFD;  // Folgebyte ohne Anfang
        bool good = i + len <= s.size();
        for (size_t k = 1; good && k < len; ++k) {
            const uint8_t f = uint8_t(s[i + k]);
            good = (f & 0xC0) == 0x80;
            u = (u << 6) | (f & 0x3F);
        }
        i += good ? len : 1;
        if (!good) u = 0xFFFD;
        if (u < 0x80 || (u >= 0xA0 && u <= 0xFF)) {
            out += char(u);
            continue;
        }
        char mapped = '?';
        for (uint32_t k = 0; k < 32; ++k)
            if (high[k] == u && u != 0) mapped = char(0x80 + k);
        out += mapped;
    }
    return out;
}

// Wochentag nach SYSTEMTIME (0 Sonntag), Verfahren von Sakamoto.
int weekday(int y, int m, int d) {
    static const int t[12] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    if (m < 3) --y;
    return (y + y / 4 - y / 100 + y / 400 + t[(m - 1) % 12] + d) % 7;
}

// "Date[%2d/%2d/%4d] Time[%2d.%2d]\n" als UTF-16 (0x95F550) in 256 Byte, Rest Nullen.
Bytes descriptor_text(const OriginalGameDate& c) {
    char text[64];
    std::snprintf(text, sizeof(text), "Date[%2d/%2d/%4d] Time[%2d.%2d]\n", c.day, c.month, c.year, c.hour, c.minute);
    Bytes out(256, 0);
    for (size_t i = 0; text[i] && 2 * i + 1 < out.size(); ++i) out[2 * i] = uint8_t(text[i]);
    return out;
}

struct Part {
    uint32_t tag = 0;
    uint32_t size = 0;  // laut Verzeichnis
    bool packed = false;
    bool edited = false;
    Bytes disk;  // so, wie der Abschnitt auf der Platte steht
    Bytes data;  // entpackt (bei ungepackten Abschnitten gleich disk)
};

// Brauchbare Zahl: x und y der Welt (Welteinheiten) als i32 gerundet.
int32_t to_unit(double v) {
    return int32_t(std::lround(v));
}

uint16_t stored_level(int level) {
    return uint16_t(std::clamp(level, 1, 216));
}

void edit_hero(Bytes& objects, const OriginalHero& h, const OriginalSaveEdit::Hero& e) {
    // Werte im Kreaturstrom (16 Byte vor der Marke, Stellen wie parse_hero_stats).
    if (h.marker < 16 || h.marker - 16 + kCreatureStream > objects.size())
        throw std::runtime_error("Spielstand schreiben: Strom des Helden außerhalb");
    const size_t c = h.marker - 16;
    if (e.max_health) poke<int32_t>(objects, c + 969, *e.max_health);
    if (e.health) poke<int32_t>(objects, c + 973, *e.health);
    if (e.experience) poke<uint32_t>(objects, c + 993, *e.experience);
    if (e.attribute_spent)
        for (size_t i = 0; i < 6; ++i) poke<uint8_t>(objects, c + 1009 + i, (*e.attribute_spent)[i]);
    if (e.attribute_points) poke<uint8_t>(objects, c + 1016, uint8_t(std::clamp(*e.attribute_points, 0, 255)));
    if (e.skill_points) poke<uint16_t>(objects, c + 1047, uint16_t(std::clamp(*e.skill_points, 0, 65535)));
    if (e.skills_to_learn) poke<uint16_t>(objects, c + 1049, uint16_t(std::clamp(*e.skills_to_learn, 0, 65535)));
    if (e.gold) poke<uint32_t>(objects, c + 1051, *e.gold);
    if (e.level) poke<uint16_t>(objects, c + 1067, stored_level(*e.level));
    if (e.combos) {
        // Behind the arts of the base save; the ids stay.
        const size_t at = c + 1229 + 22 * size_t(peek<uint16_t>(objects, c + 1227));
        if (peek<uint16_t>(objects, at) == e.combos->size())
            for (size_t k = 0; k < e.combos->size(); ++k) {
                const size_t r = at + 2 + k * kHeroComboBytes;
                const HeroCombo& combo = (*e.combos)[k];
                for (size_t i = 0; i < 4; ++i) {
                    poke<uint32_t>(objects, r + 2 + 4 * i, combo.arts[i]);
                    poke<uint16_t>(objects, r + 18 + 2 * i, combo.levels[i]);
                }
                poke<float>(objects, r + 26, combo.wait);
                poke<float>(objects, r + 30, combo.speed);
                poke<float>(objects, r + 34, combo.done);
            }
    }

    // Lage am Held und am gesteuerten Objekt (beritten dem Pferd): +22 Sektor, +24 x, +28 y, +32 Ebene, +79 Richtung.
    std::vector<size_t> at = {h.marker};
    if (h.control_marker != h.marker) at.push_back(h.control_marker);
    for (const size_t m : at) {
        if (e.sector) poke<uint16_t>(objects, m + 22, uint16_t(*e.sector));
        if (e.x) poke<int32_t>(objects, m + 24, to_unit(*e.x));
        if (e.y) poke<int32_t>(objects, m + 28, to_unit(*e.y));
        if (e.floor) poke<uint8_t>(objects, m + 32, uint8_t(std::clamp(*e.floor, 0, 15)));
        if (e.dir_x && e.dir_y) {
            double len = std::hypot(double(peek<float>(objects, m + 79)), double(peek<float>(objects, m + 83)));
            if (!std::isfinite(len) || len < 1e-6) len = 1;
            const double dl = std::hypot(*e.dir_x, *e.dir_y);
            if (dl > 1e-9) {
                poke<float>(objects, m + 79, float(*e.dir_x / dl * len));
                poke<float>(objects, m + 83, float(*e.dir_y / dl * len));
            }
        }
    }
}

// The second copy of experience, gold and level (OriginalQuestState::HeroCheck). All three follow the hero, so that a
// base save whose copy is already wrong is repaired too.
void edit_hero_check(Bytes& quests, const OriginalSave& base, const OriginalSaveEdit::Hero& e) {
    const size_t at = base.quests.hero_check_at;
    const HeroStats& was = base.hero.data.stats;
    const uint32_t key = peek<uint32_t>(quests, at);
    poke<uint32_t>(quests, at + 4, e.experience.value_or(was.experience) ^ key);
    poke<uint32_t>(quests, at + 8, e.gold.value_or(was.gold) ^ key);
    poke<uint32_t>(quests, at + 12, (e.level ? stored_level(*e.level) : was.level) ^ key);
}

void write_values(Bytes& bytes, size_t at, const ItemValues& v) {
    size_t p = at;
    auto u8 = [&](uint8_t x) { poke<uint8_t>(bytes, p++, x); };
    auto u16 = [&](uint16_t x) {
        poke<uint16_t>(bytes, p, x);
        p += 2;
    };
    auto u32 = [&](uint32_t x) {
        poke<uint32_t>(bytes, p, x);
        p += 4;
    };
    u32(v.type);
    u32(v.flags);
    u32(v.price);
    for (const uint8_t x : v.sockets) u8(x);
    u8(v.required_level);
    for (const uint8_t x : v.required) u8(x);
    u8(v.level);
    u8(v.skill);
    u8(v.skill_level);
    for (const uint16_t x : v.damage_min) u16(x);
    for (const uint16_t x : v.damage_max) u16(x);
    u16(uint16_t(v.attack));
    u16(uint16_t(v.defense));
    u16(uint16_t(v.value_30));
    for (const int16_t x : v.resist) u16(uint16_t(x));
    for (const uint16_t x : v.bonus_condition) u16(x);
    for (const uint32_t x : v.bonus_effect) u32(x);
    for (const int16_t x : v.bonus_value) u16(uint16_t(x));
    for (const uint8_t x : v.legacy) u8(x);
    u8(v.smith_level);
    if (p - at != ItemValues::kSize) throw std::runtime_error("Spielstand schreiben: Wertesatz hat falsche Länge");
}

using InventoryItems = std::map<uint32_t, const HeroItem*>;

InventoryItems inventory_items(const OriginalSaveEdit::Inventory& inventory) {
    InventoryItems items;
    for (const HeroItem& item : inventory.items)
        if (!item.object_id || !items.emplace(item.object_id, &item).second)
            throw std::runtime_error("Spielstand schreiben: doppelte oder leere Itemkennung");
    return items;
}

std::map<uint32_t, size_t> item_markers(const Bytes& objects) {
    std::map<uint32_t, size_t> markers;
    for (size_t p = 4; p + 64 <= objects.size(); ++p) {
        if (peek<uint32_t>(objects, p - 4) == kRecordMarker && peek<uint32_t>(objects, p) == kObjectMarker) {
            markers.emplace(peek<uint32_t>(objects, p + 10), p);
            p += 7;
        }
    }
    return markers;
}

void edit_item_records(Bytes& objects, const OriginalSave& base, const OriginalSaveEdit::Inventory& inventory,
                       const InventoryItems& items) {
    const auto markers = item_markers(objects);
    for (const auto& [id, item] : items) {
        const auto found = markers.find(id);
        if (found == markers.end()) throw std::runtime_error("Spielstand schreiben: Item fehlt im Grundstand");
        const size_t m = found->second;
        HeroItem original;
        size_t end = 0;
        if (!read_hero_item(ByteView(objects.data(), objects.size()), m, original, &end) ||
            original.socketed.size() != item->socketed.size())
            throw std::runtime_error("Spielstand schreiben: Itemrecord oder Sockelzahl passt nicht zum Grundstand");
        poke<uint32_t>(objects, m + 10, id);
        poke<uint32_t>(objects, m + 14, item->type);
        poke<uint32_t>(objects, m + 18, kCarriedFlags);
        poke<int32_t>(objects, m + 24, 0);
        poke<int32_t>(objects, m + 28, 0);
        poke<uint32_t>(objects, m + 51, item->name_key);
        for (size_t s = 0; s < item->socketed.size(); ++s)
            write_values(objects, m + 252 + s * ItemValues::kSize, item->socketed[s]);
        write_values(objects, m + 252 + item->socketed.size() * ItemValues::kSize, item->values);
    }
    if (base.hero.marker < 16 || base.hero.marker - 16 + kCreatureStream > objects.size())
        throw std::runtime_error("Spielstand schreiben: Heldenstrom außerhalb");
    const size_t hero = base.hero.marker - 16;
    for (size_t slot = 0; slot < inventory.worn.size(); ++slot)
        poke<uint32_t>(objects, hero + 435 + slot * 4, inventory.worn[slot]);
}

void edit_backpack(Bytes& containers, const HeroContainer& backpack, const InventoryItems& items) {
    const size_t container_at = 4 + kContainerStride;
    if (containers.size() < container_at + kContainerStride || peek<uint32_t>(containers, container_at) != 0xDEADC0DEu)
        throw std::runtime_error("Spielstand schreiben: Rucksackabschnitt fehlt");
    const size_t grid = container_at + 4 + 12 + 0x400;
    for (size_t i = 0; i < 256; ++i)
        std::fill(containers.begin() + std::ptrdiff_t(grid + 12 * i),
                  containers.begin() + std::ptrdiff_t(grid + 12 * (i + 1)), uint8_t(0));
    const uint16_t width = backpack.width();
    const uint16_t height = backpack.height();
    if (!width || !height || uint32_t(width) * height > 256)
        throw std::runtime_error("Spielstand schreiben: Rucksackgröße ungültig");
    for (const BackpackCell& cell : backpack.cells) {
        if (cell.index >= uint32_t(width) * height || !items.count(cell.object_id))
            throw std::runtime_error("Spielstand schreiben: Rucksackzelle ungültig");
        const size_t at = grid + 12 * cell.index;
        poke<uint32_t>(containers, at, cell.object_id);
        poke<uint8_t>(containers, at + 5, cell.width);
        poke<uint8_t>(containers, at + 6, cell.height);
        poke<uint32_t>(containers, at + 8, cell.type);
    }
}

void edit_inventory_summary(Bytes& summary, const OriginalSaveEdit::Inventory& inventory, const InventoryItems& items) {
    for (size_t slot = 0; slot < inventory.worn.size(); ++slot)
        poke<uint32_t>(summary, 0x8C + 4 * slot, inventory.worn[slot] ? items.at(inventory.worn[slot])->type : 0);
}

void edit_inventory_cursor(Bytes& cursor, uint32_t held, const InventoryItems& items) {
    if (held) {
        if (!items.count(held) || cursor.size() < 16)
            throw std::runtime_error("Spielstand schreiben: gehaltener Gegenstand fehlt");
        poke<uint32_t>(cursor, 0, 1);
        poke<uint32_t>(cursor, 8, held);
        poke<uint32_t>(cursor, 12, items.at(held)->type);
    } else if (cursor.size() >= 16) {
        poke<uint32_t>(cursor, 0, 0);
        poke<uint32_t>(cursor, 8, 0);
        poke<uint32_t>(cursor, 12, 0);
    }
}

Part* find_part(std::vector<Part>& parts, uint32_t tag) {
    for (Part& p : parts)
        if (p.tag == tag) return &p;
    return nullptr;
}

Part* need_part(std::vector<Part>& parts, uint32_t tag, const char* name, std::vector<std::string>* notes) {
    Part* p = find_part(parts, tag);
    if (!p) {
        if (notes) notes->push_back(std::string("Abschnitt fehlt, nicht geschrieben: ") + name);
    } else {
        p->edited = true;
    }
    return p;
}

void edit_inventory_parts(std::vector<Part>& parts, const OriginalSave& base,
                          const OriginalSaveEdit::Inventory& inventory, std::vector<std::string>* notes) {
    Part* objects = need_part(parts, kSecObjects, "Objekte (0xA0)", notes);
    Part* containers = need_part(parts, kSecContainers, "Behälter (0x8D)", notes);
    Part* cursor = find_part(parts, kSecCursor);
    Part* summary = need_part(parts, kSecSummary, "Übersicht (0xC3)", notes);
    if (!cursor && notes) notes->push_back("Abschnitt fehlt, nicht geschrieben: gehaltener Gegenstand (0x98)");
    if (!objects || !containers || !summary || !cursor) return;

    cursor->edited = true;
    const InventoryItems items = inventory_items(inventory);
    edit_item_records(objects->data, base, inventory, items);
    edit_backpack(containers->data, inventory.backpack, items);
    edit_inventory_summary(summary->data, inventory, items);
    edit_inventory_cursor(cursor->data, inventory.held, items);
    objects->disk = objects->data;
    containers->disk = containers->data;
    cursor->disk = cursor->data;
    summary->disk = summary->data;
}

}  // namespace

Bytes pack_original_section(ByteView raw) {
    const Bytes z = re::zlib_compress(raw);
    // Gegenprobe: was der Entpacker bekommt, muss die Eingabe ergeben.
    const Bytes back = re::zlib_decompress(ByteView(z.data(), z.size()), raw.size, raw.size);
    if (back.size() != raw.size || !std::equal(raw.begin(), raw.end(), back.begin()))
        throw std::runtime_error("Spielstand schreiben: Abschnitt lässt sich nicht verlustfrei packen");
    Bytes out(32, 0);
    poke<uint32_t>(out, 0, kAmCompressed);
    poke<uint32_t>(out, 4, uint32_t(z.size()));
    out.insert(out.end(), z.begin(), z.end());
    return out;
}

void update_original_save_sums(Bytes& f) {
    if (f.size() < kDirectory) throw std::runtime_error("Spielstand schreiben: Datei zu klein");
    // Schreiber 0x61B2D8 bis 0x61B37D: Bytes ab 0x100; 0xE8 Xor der vierfach wiederholten Bytes ab 0xABCD1234, 0xEC
    // Xor, 0xF0 Summe ab 0x1234ABCD, 0xF4 deren Xor, 0xFC das Xor von 0xF8 (einer Zufallszahl) mit 0xEC.
    uint32_t sum = 0x1234ABCDu, x = 0, rep = 0xABCD1234u;
    for (size_t i = kDirectory; i < f.size(); ++i) {
        const uint32_t b = f[i];
        x ^= b;
        sum += b;
        rep ^= b * 0x01010101u;
    }
    poke<uint32_t>(f, 0xE8, rep);
    poke<uint32_t>(f, 0xEC, x);
    poke<uint32_t>(f, 0xF0, sum);
    poke<uint32_t>(f, 0xF4, sum ^ x);
    poke<uint32_t>(f, 0xFC, peek<uint32_t>(f, 0xF8) ^ x);
}

bool original_save_sums_valid(ByteView file) {
    if (file.size < kDirectory) return false;
    Bytes copy(file.begin(), file.end());
    update_original_save_sums(copy);
    return std::memcmp(copy.data() + 0xE8, file.data + 0xE8, 20) == 0;
}

Bytes write_original_save(ByteView base, const OriginalSaveEdit& edit, std::vector<std::string>* notes) {
    auto note = [notes](const std::string& s) {
        if (notes) notes->push_back(s);
    };
    // Der Grundstand muss ein Stand sein, den der Leser versteht: mit seinen Stellen für Held, Quests und Sektoren.
    const OriginalSave parsed = read_original_save(base);
    const AmDirectory dir = am_directory(base);

    std::vector<Part> parts;
    for (const AmEntry& e : dir.entries) {
        Part p;
        p.tag = e.tag;
        p.size = e.size;
        const ByteView disk = base.sub(e.offset, e.disk);
        p.disk.assign(disk.begin(), disk.end());
        p.data = am_unpack(base, e, &p.packed);
        parts.push_back(std::move(p));
    }
    auto find = [&parts](uint32_t tag, uint32_t packed_tag) -> Part* {
        for (Part& p : parts)
            if (p.tag == tag || p.tag == packed_tag) return &p;
        return nullptr;
    };
    auto need = [&](uint32_t tag, uint32_t packed_tag, const char* what) -> Part* {
        Part* p = find(tag, packed_tag);
        if (!p)
            note(std::string("Abschnitt fehlt, nicht geschrieben: ") + what);
        else
            p->edited = true;
        return p;
    };

    // Kopf: Spielkalender 0x48 bis 0x58, Uhr des Rechners 0x5C bis 0x78 (alles u32, SYSTEMTIME mit Wochentag bei 0x68).
    Bytes header(base.begin(), base.begin() + std::ptrdiff_t(kDirectory));
    if (edit.calendar) {
        const OriginalGameDate& c = *edit.calendar;
        poke<uint32_t>(header, 0x48, uint32_t(c.year));
        poke<uint32_t>(header, 0x4C, uint32_t(c.month));
        poke<uint32_t>(header, 0x50, uint32_t(c.day));
        poke<uint32_t>(header, 0x54, uint32_t(c.hour));
        poke<uint32_t>(header, 0x58, uint32_t(c.minute));
        // Abschnitt 0x8B (0x417850): u32 Jahr bei +8, dann u16 Monat, Tag, Stunde, Minute, Sekunde. Das Wort davor und
        // die Zahl dahinter (24,0 und ein Bruchteil) sind nicht gedeutet und bleiben.
        if (Part* p = need(kSecCalendar, 0, "Kalender (0x8B)")) {
            if (p->data.size() < 22) throw std::runtime_error("Spielstand schreiben: Kalender zu kurz");
            poke<uint32_t>(p->data, 8, uint32_t(c.year));
            poke<uint16_t>(p->data, 12, uint16_t(c.month));
            poke<uint16_t>(p->data, 14, uint16_t(c.day));
            poke<uint16_t>(p->data, 16, uint16_t(c.hour));
            poke<uint16_t>(p->data, 18, uint16_t(c.minute));
            poke<uint16_t>(p->data, 20, 0);
            p->disk = p->data;
        }
        if (Part* p = need(kSecDescriptor, 0, "Beschreibung (0x95)")) {
            const Bytes text = descriptor_text(c);
            if (p->data.size() < text.size()) throw std::runtime_error("Spielstand schreiben: Beschreibung zu kurz");
            std::copy(text.begin(), text.end(), p->data.begin());
            p->disk = p->data;
        }
    }
    if (edit.written) {
        const OriginalSaveDate& t = *edit.written;
        poke<uint32_t>(header, 0x5C, uint32_t(t.year));
        poke<uint32_t>(header, 0x60, uint32_t(t.month));
        poke<uint32_t>(header, 0x64, uint32_t(t.day));
        poke<uint32_t>(header, 0x68, uint32_t(weekday(t.year, t.month, t.day)));
        poke<uint32_t>(header, 0x6C, uint32_t(t.hour));
        poke<uint32_t>(header, 0x70, uint32_t(t.minute));
        poke<uint32_t>(header, 0x74, uint32_t(t.second));
        poke<uint32_t>(header, 0x78, 0);
    }

    // Name: 64 Byte, Windows-1252, nullterminiert.
    if (edit.name) {
        if (Part* p = need(kSecName, 0, "Name (0x83)")) {
            std::string n = to_cp1252(*edit.name);
            if (n.size() > 63) n.resize(63);
            if (p->data.size() < 64) throw std::runtime_error("Spielstand schreiben: Name zu kurz");
            std::fill(p->data.begin(), p->data.begin() + 64, uint8_t(0));
            std::copy(n.begin(), n.end(), p->data.begin());
            p->disk = p->data;
        }
    }

    // Bild: 128 x 96 Worte A4R4G4B4, Zeilen von oben (0x613670); das Ende des Abschnitts bleibt.
    if (!edit.picture.empty()) {
        if (edit.picture.width != 128 || edit.picture.height != 96)
            throw std::runtime_error("Spielstand schreiben: Bild muss 128 x 96 sein");
        if (Part* p = need(kSecPicture, 0, "Bild (0x93)")) {
            if (p->data.size() < kPictureBytes) throw std::runtime_error("Spielstand schreiben: Bild zu kurz");
            for (size_t i = 0; i < edit.picture.pixels.size(); ++i) {
                const uint32_t c = edit.picture.pixels[i];
                const uint16_t w =
                    uint16_t(0xF000u | (((c >> 20) & 15) << 8) | (((c >> 12) & 15) << 4) | ((c >> 4) & 15));
                poke<uint16_t>(p->data, 2 * i, w);
            }
            p->disk = p->data;
        }
    }

    // Summary of the hero (0xC3): level at +0, gold at +256.
    if (edit.hero.level || edit.hero.gold) {
        if (Part* p = need(kSecSummary, 0, "Übersicht (0xC3)")) {
            if (edit.hero.level) poke<uint32_t>(p->data, 0, stored_level(*edit.hero.level));
            if (edit.hero.gold) poke<uint32_t>(p->data, 256, *edit.hero.gold);
            p->disk = p->data;
        }
    }

    if (edit.inventory) edit_inventory_parts(parts, parsed, *edit.inventory, notes);

    // Held und seine Lage im Objektabschnitt.
    const OriginalSaveEdit::Hero& he = edit.hero;
    const bool hero_edit = he.x || he.y || he.floor || he.sector || he.dir_x || he.dir_y || he.health ||
                           he.max_health || he.experience || he.gold || he.level || he.attribute_points ||
                           he.skill_points || he.skills_to_learn || he.attribute_spent || he.combos;
    if (hero_edit)
        if (Part* p = need(kSecObjects, kSecObjects, "Objekte (0xA0)")) edit_hero(p->data, parsed.hero, he);
    if ((he.experience || he.gold || he.level) && parsed.quests.hero_check)
        if (Part* p = need(kSecQuests, kSecQuests, "Queststand (0xA1)")) edit_hero_check(p->data, parsed, he);

    // Queststand: Variablen, Questflags, erledigte Funktionen.
    if (!edit.variables.empty() || !edit.quest_flags.empty() || !edit.functions_done.empty()) {
        const OriginalQuestState& q = parsed.quests;
        Part* p = q.valid ? need(kSecQuests, kSecQuests, "Queststand (0xA1)") : nullptr;
        if (!q.valid) note("Queststand des Grundstands nicht gelesen, nichts geschrieben");
        if (p) {
            for (const auto& [name, value] : edit.variables) {
                bool found = false;
                for (size_t i = 0; i < q.variables.size() && !found; ++i)
                    if (q.variables[i].name == name) {
                        poke<int32_t>(p->data, q.variables_at + 36 * i + 32, value);
                        found = true;
                    }
                if (!found) note("Variable fehlt im Grundstand: " + name);
            }
            for (const auto& [index, flags] : edit.quest_flags) {
                if (index >= q.quests.size()) {
                    note("Quest " + std::to_string(index) + " fehlt im Grundstand");
                    continue;
                }
                poke<uint32_t>(p->data, q.quests_at + 292 * size_t(index) + 0x120, flags);
            }
            for (const uint32_t index : edit.functions_done) {
                if (index >= q.function_count) {
                    note("Funktion " + std::to_string(index) + " fehlt im Grundstand");
                    continue;
                }
                poke<uint32_t>(p->data, q.functions_at + 84 * size_t(index) + 0x50, 1);
            }
        }
    }

    // Aufgedeckte Karte: 128 Byte hinter dem Flagwort des Sektors, dazu das Bit "betreten".
    if (!edit.maps.empty()) {
        const OriginalWorld& w = parsed.world;
        Part* p = w.valid ? need(kSecSectors, 0, "Sektoren (0x81)") : nullptr;
        if (!w.valid) note("Welt des Grundstands nicht gelesen, Karte nicht geschrieben");
        if (p) {
            for (const OriginalSectorMap& m : edit.maps) {
                if (m.id == 0 || m.id >= w.sector_at.size() || !w.sector_at[m.id]) {
                    note("Sektor " + std::to_string(m.id) + " fehlt im Grundstand");
                    continue;
                }
                const size_t at = w.sector_at[m.id];
                if (m.entered) poke<uint32_t>(p->data, at, peek<uint32_t>(p->data, at) | kSectorEntered);
                if (at + 4 + m.bits.size() > p->data.size())
                    throw std::runtime_error("Spielstand schreiben: Sektor außerhalb");
                std::copy(m.bits.begin(), m.bits.end(), p->data.begin() + std::ptrdiff_t(at + 4));
            }
            p->disk = p->data;
        }
    }

    // Zusammensetzen: Kopf, Verzeichnis (Plätze wie im Grundstand), Abschnitte lückenlos ab 0x400.
    Bytes file = header;
    file.resize(kFirstSection, 0);
    std::memcpy(file.data() + kDirectory, base.data + kDirectory, 12 * kSlots);
    size_t slot = 0, next = kFirstSection;
    for (Part& p : parts) {
        if (p.edited && p.packed) {
            p.disk = pack_original_section(ByteView(p.data.data(), p.data.size()));
            p.size = uint32_t(p.data.size());
        } else if (p.edited) {
            p.disk = p.data;  // ungepackt: gleiche Länge wie zuvor, das Verzeichnis behält seine Größe
        }
        while (slot < kSlots && peek<uint32_t>(file, kDirectory + 12 * slot) != p.tag) ++slot;
        if (slot >= kSlots) throw std::runtime_error("Spielstand schreiben: Verzeichnis passt nicht");
        poke<uint32_t>(file, kDirectory + 12 * slot + 4, uint32_t(next));
        poke<uint32_t>(file, kDirectory + 12 * slot + 8, p.size);
        file.insert(file.end(), p.disk.begin(), p.disk.end());
        next += p.disk.size();
        ++slot;
    }
    update_original_save_sums(file);
    // Was entsteht, muss der Leser verstehen (Kopf, Behälter, Held, Queststand).
    (void)read_original_save(ByteView(file.data(), file.size()));
    return file;
}

}  // namespace sacred
