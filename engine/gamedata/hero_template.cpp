#include "gamedata/hero_template.h"

#include <algorithm>
#include <stdexcept>

#include "core/file.h"
#include "gamedata/am_container.h"
#include "gamedata/text.h"

namespace sacred {

namespace {

constexpr uint32_t kObjectMarker = 0xFEEDF00Du;

}  // namespace

HeroSummary parse_hero_summary(ByteView v) {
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
    s.hardcore = v.read<uint8_t>(0xF3) != 0;
    return s;
}

// A file may hold anything: a value outside lowest..a million (NaN too) is the fallback.
static float within(float value, float lowest, float fallback) {
    return value >= lowest && value < 1e6f ? value : fallback;
}

HeroStats parse_hero_stats(ByteView v) {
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
    const size_t at = 1229 + 22 * size_t(arts);
    if (at + 2 + s.combos.size() * kHeroComboBytes <= v.size && v.read<uint16_t>(at) == s.combos.size())
        for (size_t k = 0; k < s.combos.size(); ++k) {
            const ByteView c = v.sub(at + 2 + k * kHeroComboBytes, kHeroComboBytes);
            if (c.read<uint16_t>(0) != kComboId + k) {
                s.combos = {};
                break;
            }
            HeroCombo& combo = s.combos[k];
            for (size_t i = 0; i < 4; ++i) {
                combo.arts[i] = c.read<uint32_t>(2 + 4 * i);
                combo.levels[i] = c.read<uint16_t>(18 + 2 * i);
            }
            combo.wait = within(c.read<float>(26), 1, 1);
            combo.speed = within(c.read<float>(30), 0, 1);
            combo.done = within(c.read<float>(34), 0, 0);
        }
    return s;
}

bool read_hero_item(ByteView v, size_t m, HeroItem& it, size_t* end) {
    if (m > v.size || v.size - m < 252 || v.read<uint32_t>(m) != kObjectMarker) return false;
    const uint32_t type = v.read<uint32_t>(m + 14);
    if (v.read<uint32_t>(m + 247) != kAmCompressed) return false;
    const uint8_t sockets = v.read<uint8_t>(m + 251);
    if ((size_t(sockets) + 1) * ItemValues::kSize > v.size - m - 252) return false;
    it = HeroItem();
    it.type = type;
    it.object_id = v.read<uint32_t>(m + 10);
    it.name_key = v.read<uint32_t>(m + 51);
    size_t p = m + 252;
    for (uint8_t s = 0; s < sockets; ++s, p += ItemValues::kSize)
        it.socketed.push_back(ItemValues::parse(v.sub(p, ItemValues::kSize)));
    it.values = ItemValues::parse(v.sub(p, ItemValues::kSize));
    if (end) *end = p + ItemValues::kSize;
    return true;
}

namespace {

// Sucht die Item-Blöcke des Inventars 0xC8 über ihre Marken: Typ vor der Marke, derselbe Typ bei Marke+14 und
// 0xBAADC0DE bei Marke+247 (die Blocklänge selbst ist veränderlich, 398 bis 486 Byte plus 130 je Sockel).
std::vector<HeroItem> parse_items(ByteView v) {
    std::vector<HeroItem> items;
    for (size_t m = 4; m + 252 <= v.size; ++m) {
        if (v.read<uint32_t>(m) != kObjectMarker) continue;
        if (v.read<uint32_t>(m - 4) != v.read<uint32_t>(m + 14)) continue;
        HeroItem it;
        size_t end = 0;
        if (!read_hero_item(v, m, it, &end)) continue;
        items.push_back(std::move(it));
        m = end - 1;
    }
    return items;
}

}  // namespace

namespace {

// A record: kind u16 (0 and 2 a spell, 3 a weapon art, 4 a combo), id at +4 (a combo's is 0x200 + index).
void read_art_slots(ByteView v, size_t at, HeroContainer& c) {
    constexpr size_t kRecord = 20, kSelected = 10 * kRecord + 2;
    if (v.size < at + kSelected + 2) return;
    for (size_t s = 0; s < 5; ++s) {
        c.art_slots[s] = uint16_t(v.read<uint32_t>(at + kRecord * 2 * s + 4));
        c.night_art_slots[s] = uint16_t(v.read<uint32_t>(at + kRecord * (2 * s + 1) + 4));
    }
    c.art_selected = v.read<uint16_t>(at + kSelected);
}

constexpr size_t kContainerLists = 4436;  // u32 count and {type, name key} each, then u32 count and u32 scrolls
constexpr size_t kQuestItemBytes = 8;

// Entries of the list whose count stands at `at`.
size_t list_length(ByteView v, size_t at, size_t entry) {
    const size_t n = v.read<uint32_t>(at);
    if (n > (v.size - at - 4) / entry) throw std::runtime_error("AMH: container with a list beyond its end");
    return n;
}

}  // namespace

size_t hero_container_size(ByteView v) {
    const size_t scrolls = kContainerLists + 4 + kQuestItemBytes * list_length(v, kContainerLists, kQuestItemBytes);
    return scrolls + 4 + 4 * list_length(v, scrolls, 4);
}

HeroContainer parse_hero_container(ByteView v) {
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
    read_art_slots(v, sets + 10 * 12, c);
    if (v.size < kContainerLists + 4) return c;
    const size_t items = list_length(v, kContainerLists, kQuestItemBytes);
    for (size_t i = 0; i < items; ++i) {
        const size_t at = kContainerLists + 4 + kQuestItemBytes * i;
        c.quest_items.push_back({v.read<uint32_t>(at), v.read<uint32_t>(at + 4)});
    }
    return c;
}

HeroTemplate HeroTemplate::load(const std::string& path) {
    std::vector<uint8_t> data = read_file(path);
    return parse({data.data(), data.size()});
}

HeroTemplate HeroTemplate::parse(ByteView file) {
    const AmDirectory dir = am_directory(file);
    if (dir.magic != "AMH") throw std::runtime_error("AMH: Kennung fehlt");
    HeroTemplate h;
    h.magic = dir.magic;
    h.version = dir.version;
    for (int i = 0; i < 10; ++i) h.header_words[i] = file.read<uint32_t>(4 + 4 * size_t(i));

    for (const AmEntry& e : dir.entries) {
        AmhSection s;
        s.tag = e.tag;
        s.offset = e.offset;
        s.size = e.size;
        s.data = am_unpack(file, e, &s.compressed);
        if (!s.compressed && s.data.size() > e.size) s.data.resize(e.size);
        h.sections.push_back(std::move(s));
    }
    auto view = [](const AmhSection& s) { return ByteView(s.data.data(), s.data.size()); };
    if (const AmhSection* c3 = h.section(0xC3)) h.summary = parse_hero_summary(view(*c3));
    if (const AmhSection* c7 = h.section(0xC7)) h.stats = parse_hero_stats(view(*c7));
    if (const AmhSection* c8 = h.section(0xC8)) h.items = parse_items(view(*c8));
    if (const AmhSection* ca = h.section(0xCA)) h.backpack = parse_hero_container(view(*ca));
    if (const AmhSection* cb = h.section(0xCB)) h.second_container = parse_hero_container(view(*cb));
    return h;
}

const AmhSection* HeroTemplate::section(uint32_t tag) const {
    for (const AmhSection& s : sections)
        if (s.tag == tag) return &s;
    return nullptr;
}

}  // namespace sacred
