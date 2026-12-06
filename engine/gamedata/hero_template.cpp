#include "gamedata/hero_template.h"

#include <algorithm>
#include <stdexcept>

#include "core/file.h"
#include "core/inflate.h"
#include "gamedata/text.h"

namespace sacred {

namespace {

constexpr uint32_t kCompressed = 0xBAADC0DEu;
constexpr uint32_t kObjectMarker = 0xFEEDF00Du;

HeroSummary parse_summary(ByteView v) {
    HeroSummary s;
    s.level = v.read<uint32_t>(0);
    s.hero_class = v.read<uint32_t>(4);
    ByteView name = v.sub(8, 64);
    size_t n = 0;
    while (n + 1 < name.size && (name.data[n] | name.data[n + 1])) n += 2;
    s.name = utf16le_to_utf8(name.data, n);
    const uint32_t count = v.read<uint32_t>(0x88);
    if (count > 64) throw std::runtime_error("AMH: unplausible Zahl der Ausrüstungsplätze");
    for (uint32_t i = 0; i < count; ++i) s.equipment.push_back(v.read<uint32_t>(0x8C + 4 * size_t(i)));
    for (int i = 0; i < 6; ++i) s.wins[i] = v.read<uint8_t>(0xED + i);
    return s;
}

HeroStats parse_stats(ByteView v) {
    HeroStats s;
    s.marker_object = v.read<uint32_t>(16);
    s.marker_creature = v.read<uint32_t>(263);
    for (int i = 0; i < 19; ++i) s.equipment[i] = v.read<uint32_t>(435 + 4 * size_t(i));
    s.marker_stats = v.read<uint32_t>(961);
    s.hero_class = v.read<uint32_t>(989);
    s.experience = v.read<uint32_t>(993);
    for (int i = 0; i < 6; ++i) {
        s.attributes[i] = v.read<uint16_t>(997 + 2 * size_t(i));
        s.attribute_spent[i] = v.read<uint8_t>(1009 + i);
        s.base_attributes[i] = v.read<uint16_t>(1055 + 2 * size_t(i));
    }
    s.attribute_item_bits = v.read<uint8_t>(1015);
    s.attribute_points = v.read<uint8_t>(1016);
    for (int i = 0; i < 8; ++i) {
        s.skills[i] = v.read<uint8_t>(1017 + i);
        s.skill_base[i] = v.read<uint8_t>(1025 + i);
        s.skill_bonus[i] = v.read<uint8_t>(1033 + i);
    }
    for (int i = 0; i < 3; ++i) s.words_1041[i] = v.read<uint16_t>(1041 + 2 * size_t(i));
    s.skill_points = v.read<uint16_t>(1047);
    s.skills_to_learn = v.read<uint16_t>(1049);
    s.gold = v.read<uint32_t>(1051);
    s.level = v.read<uint16_t>(1067);
    const uint16_t arts = v.read<uint16_t>(1227);
    for (uint16_t i = 0; i < arts; ++i) {
        ByteView a = v.sub(1229 + 22 * size_t(i), 22);
        HeroArt art;
        art.kind = a.read<uint32_t>(0);
        art.id = a.read<uint16_t>(4);
        art.level = a.read<uint8_t>(6);
        art.temp_level = a.read<uint8_t>(7);
        art.flags = a.read<uint16_t>(8);
        art.regeneration = a.read<float>(10);
        art.factor = a.read<float>(14);
        art.remaining = a.read<float>(18);
        s.arts.push_back(art);
    }
    return s;
}

// Sucht die Item-Blöcke über ihre Marken: Typ vor der Marke, derselbe Typ bei Marke+14 und 0xBAADC0DE bei
// Marke+247 (die Blocklänge selbst ist veränderlich, 398 bis 486 Byte plus 130 je Sockel).
std::vector<HeroItem> parse_items(ByteView v) {
    std::vector<HeroItem> items;
    for (size_t m = 4; m + 252 <= v.size; ++m) {
        if (v.read<uint32_t>(m) != kObjectMarker) continue;
        const uint32_t type = v.read<uint32_t>(m - 4);
        if (v.read<uint32_t>(m + 14) != type || v.read<uint32_t>(m + 247) != kCompressed) continue;
        HeroItem it;
        it.type = type;
        it.object_id = v.read<uint16_t>(m + 10);
        it.name_key = v.read<uint32_t>(m + 51);
        const uint8_t sockets = v.read<uint8_t>(m + 251);
        size_t p = m + 252;
        for (uint8_t s = 0; s < sockets; ++s, p += ItemValues::kSize)
            it.socketed.push_back(ItemValues::parse(v.sub(p, ItemValues::kSize)));
        it.values = ItemValues::parse(v.sub(p, ItemValues::kSize));
        items.push_back(std::move(it));
        m = p + ItemValues::kSize - 1;
    }
    return items;
}

HeroContainer parse_container(ByteView v) {
    HeroContainer c;
    for (int i = 0; i < 6; ++i) c.header[i] = v.read<uint16_t>(2 * size_t(i));
    const size_t grid = 12 + 0x400;
    const uint32_t cells = uint32_t(c.width()) * c.height();
    if (cells > 256) throw std::runtime_error("AMH: Rucksackraster größer als 256 Zellen");
    for (uint32_t i = 0; i < cells; ++i) {
        ByteView cell = v.sub(grid + 12 * size_t(i), 12);
        const uint32_t ref = cell.read<uint32_t>(0);
        if (!ref) continue;
        BackpackCell b;
        b.index = i;
        b.object_id = ref;
        b.width = cell.read<uint8_t>(5);
        b.height = cell.read<uint8_t>(6);
        b.type = cell.read<uint32_t>(8);
        c.cells.push_back(b);
    }
    const size_t sets = grid + 12 * 256;
    if (v.size >= sets + 10 * 12)
        for (int half = 0; half < 10; ++half)
            if (const uint32_t ref = v.read<uint32_t>(sets + 12 * size_t(half))) c.weapon_sets.push_back(ref);
    return c;
}

}  // namespace

HeroTemplate HeroTemplate::load(const std::string& path) {
    std::vector<uint8_t> data = read_file(path);
    return parse({data.data(), data.size()});
}

HeroTemplate HeroTemplate::parse(ByteView file) {
    if (file.size < 0x1C0) throw std::runtime_error("AMH: Datei zu klein");
    HeroTemplate h;
    h.magic = std::string(reinterpret_cast<const char*>(file.data), 3);
    h.version = file.read<uint8_t>(3);
    if (h.magic != "AMH") throw std::runtime_error("AMH: Kennung fehlt");
    for (int i = 0; i < 10; ++i) h.header_words[i] = file.read<uint32_t>(4 + 4 * size_t(i));

    for (int slot = 0; slot < 16; ++slot) {
        AmhSection s;
        s.tag = file.read<uint32_t>(0x100 + 12 * size_t(slot));
        s.offset = file.read<uint32_t>(0x104 + 12 * size_t(slot));
        s.size = file.read<uint32_t>(0x108 + 12 * size_t(slot));
        if (s.tag == 0) continue;
        h.sections.push_back(std::move(s));
    }
    for (size_t i = 0; i < h.sections.size(); ++i) {
        AmhSection& s = h.sections[i];
        const size_t end = i + 1 < h.sections.size() ? h.sections[i + 1].offset : file.size;
        if (s.offset > end || end > file.size) throw std::runtime_error("AMH: Abschnitte nicht in Reihenfolge");
        ByteView disk = file.sub(s.offset, end - s.offset);
        if (disk.size >= 32 && disk.read<uint32_t>(0) == kCompressed) {
            const uint32_t csize = disk.read<uint32_t>(4);
            s.compressed = true;
            s.data = zlib_decompress(disk.sub(32, csize), s.size);
            if (s.data.size() != s.size) throw std::runtime_error("AMH: entpackte Größe stimmt nicht");
        } else {
            s.data.assign(disk.data, disk.data + std::min<size_t>(disk.size, s.size));
        }
    }
    if (const AmhSection* c3 = h.section(0xC3)) h.summary = parse_summary({c3->data.data(), c3->data.size()});
    if (const AmhSection* c7 = h.section(0xC7)) h.stats = parse_stats({c7->data.data(), c7->data.size()});
    if (const AmhSection* c8 = h.section(0xC8)) h.items = parse_items({c8->data.data(), c8->data.size()});
    if (const AmhSection* ca = h.section(0xCA)) h.backpack = parse_container({ca->data.data(), ca->data.size()});
    if (const AmhSection* cb = h.section(0xCB))
        h.second_container = parse_container({cb->data.data(), cb->data.size()});
    return h;
}

const AmhSection* HeroTemplate::section(uint32_t tag) const {
    for (const AmhSection& s : sections)
        if (s.tag == tag) return &s;
    return nullptr;
}

}  // namespace sacred
