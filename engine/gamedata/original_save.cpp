#include "gamedata/original_save.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <stdexcept>

#include "gamedata/am_container.h"
#include "gamedata/text.h"

namespace sacred {
namespace {

// Abschnitte (Kennungen aus cEngine::save 0x619BF0; 0xA0 und 0xA1 sind die gepackten Formen von 0x8E und 0x91).
constexpr uint32_t kSecName = 0x83;
constexpr uint32_t kSecEngine = 0x80;
constexpr uint32_t kSecSectors = 0x81;
constexpr uint32_t kSecContainers = 0x8D;
constexpr uint32_t kSecPicture = 0x93;
constexpr uint32_t kSecCursor = 0x98;
constexpr uint32_t kSecObjects = 0xA0;
constexpr uint32_t kSecQuests = 0xA1;
constexpr uint32_t kSecSummary = 0xC3;
constexpr uint32_t kSecStatistics = 0x9B;

constexpr uint32_t kHeaderMarker = 0xBAADF00Du;
constexpr uint32_t kRecordMarker = 0xBAADBEEFu;  // vor jedem Objekt (0x602300)
constexpr uint32_t kObjectMarker = 0xFEEDF00Du;  // Anfang des Objekts (0x449AA0)
constexpr uint32_t kCreatureMarker = 0xC0DEF00Du;
constexpr uint32_t kStatsMarker = 0xDEADBEEFu;  // vor den Werten (0x585260)
constexpr uint32_t kBlockMarker = 0xDEADC0DEu;
constexpr uint32_t kQuestMarker = 0x12341234u;  // zwischen den Teilen des Queststands (0x465690)
constexpr uint32_t kCheaterMarker = 0xFEA4FEA4u;

constexpr double kUnitsPerCell = 53.66563;
constexpr int kBackpackContainer = 1;  // wie 0xCA der Heldendateien
constexpr int kSecondContainer = 17;   // wie 0xCB
constexpr size_t kPictureBytes = 128 * 96 * 2;

ByteView view(const std::vector<uint8_t>& v) {
    return ByteView(v.data(), v.size());
}

// Windows-1252 nach UTF-8; die fünf unbelegten Codes werden zu '?'.
std::string from_cp1252(const std::string& s) {
    static const uint16_t high[32] = {0x20AC, 0,      0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
                                      0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0,      0x017D, 0,
                                      0,      0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
                                      0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0,      0x017E, 0x0178};
    std::string out;
    for (const char c : s) {
        uint32_t u = static_cast<unsigned char>(c);
        if (u >= 0x80 && u < 0xA0) u = high[u - 0x80] ? high[u - 0x80] : uint32_t('?');
        if (u < 0x80) {
            out += char(u);
        } else if (u < 0x800) {
            out += char(0xC0 | (u >> 6));
            out += char(0x80 | (u & 0x3F));
        } else {
            out += char(0xE0 | (u >> 12));
            out += char(0x80 | ((u >> 6) & 0x3F));
            out += char(0x80 | (u & 0x3F));
        }
    }
    return out;
}

std::string raw_string(ByteView v, size_t offset, size_t max_len) {
    return v.read_string(offset, std::min(max_len, offset <= v.size ? v.size - offset : 0));
}

std::vector<uint8_t> section(ByteView file, const AmDirectory& dir, uint32_t tag) {
    const AmEntry* e = dir.find(tag);
    return e ? am_unpack(file, *e) : std::vector<uint8_t>();
}

AmDirectory open_save(ByteView file) {
    AmDirectory dir = am_directory(file);
    if (dir.magic != "AMS") throw std::runtime_error("Kein Spielstand des Originals (Kennung AMS fehlt)");
    if (dir.version != kOriginalSaveVersion)
        throw std::runtime_error("Spielstand der Version " + std::to_string(dir.version) + ", gelesen wird nur " +
                                 std::to_string(kOriginalSaveVersion));
    return dir;
}

// Bild des Fensters: 128 x 96 Worte A4R4G4B4, Zeilen von oben (cEngine_captureInternal 0x613670).
Image decode_picture(ByteView v) {
    if (v.size < kPictureBytes) return Image();
    Image img(128, 96);
    for (size_t i = 0; i < img.pixels.size(); ++i) {
        const uint32_t w = v.read<uint16_t>(2 * i);
        const uint32_t r = ((w >> 8) & 15) * 17, g = ((w >> 4) & 15) * 17, b = (w & 15) * 17;
        img.pixels[i] = 0xFF000000u | (r << 16) | (g << 8) | b;
    }
    return img;
}

uint32_t day_class(uint32_t c) {
    return c == 7 ? 6 : c;
}

// Kopf nach dem Schreiber 0x61A495 bis 0x61A7CF.
OriginalSaveInfo read_info(ByteView file, const AmDirectory& dir) {
    if (file.read<uint32_t>(0x7C) != kHeaderMarker) throw std::runtime_error("Spielstand: Kopfmarke fehlt");
    OriginalSaveInfo s;
    // Der Kopf nennt den Typ des Helden (0x61A4D7). Die Vampirin dürfte nachts als 7 darin stehen (vermutet).
    s.hero_class = day_class(file.read<uint32_t>(0x14));
    const uint32_t campaign = file.read<uint32_t>(0x24);
    if (s.hero_class < 1 || s.hero_class > 9 || (campaign != 2 && campaign != 3))
        throw std::runtime_error("Spielstand: unbekannte Heldenklasse oder unbekannter Feldzug");
    s.underworld = campaign == 3;
    s.network = file.read<uint32_t>(0x2C) != 0;
    const uint32_t difficulty = file.read<uint32_t>(0x84);
    if (difficulty > 5) throw std::runtime_error("Spielstand: unbekannte Schwierigkeit");
    s.difficulty = int(difficulty);
    auto word = [&](size_t off) { return int(file.read<uint32_t>(off) & 0xFFFF); };
    s.calendar = {word(0x48), word(0x4C), word(0x50), word(0x54), word(0x58)};
    // SYSTEMTIME, jedes Feld als u32, Tag vor dem Wochentag (0x68).
    s.written = {word(0x5C), word(0x60), word(0x64), word(0x6C), word(0x70), word(0x74)};
    const std::vector<uint8_t> name = section(file, dir, kSecName);
    s.name = from_cp1252(raw_string(view(name), 0, 64));
    const std::vector<uint8_t> picture = section(file, dir, kSecPicture);
    s.picture = decode_picture(view(picture));
    const std::vector<uint8_t> summary = section(file, dir, kSecSummary);
    if (!summary.empty()) s.summary = parse_hero_summary(view(summary));
    return s;
}

// Objektkennung -> Stelle der Marke 0xFEEDF00D im Abschnitt der Objekte. Die Sätze sind unterschiedlich lang, ihre
// Länge steht nicht dabei; gesucht wird deshalb das Markenpaar am Anfang jedes Satzes.
std::map<uint32_t, size_t> index_objects(ByteView v) {
    std::map<uint32_t, size_t> out;
    for (size_t p = 0; p + 8 + 64 <= v.size; ++p) {
        if (v.read<uint32_t>(p) != kRecordMarker || v.read<uint32_t>(p + 4) != kObjectMarker) continue;
        const size_t m = p + 4;
        out.emplace(v.read<uint32_t>(m + 10), m);
        p += 7;
    }
    return out;
}

// Der Kreaturstrom eines Objekts im Aufbau von 0xC7 (die Marke bei 16), oder leer.
ByteView creature_stream(ByteView objects, size_t marker) {
    if (marker < 16 || marker + 1229 > objects.size) return ByteView();
    const ByteView c = objects.from(marker - 16);
    if (c.read<uint32_t>(263) != kCreatureMarker || c.read<uint32_t>(961) != kStatsMarker) return ByteView();
    return c;
}

// Grunddaten ab der Marke 0xFEEDF00D (0x449AA0): +10 Kennung, +14 Typ, +18 Flags (+0x14), +22 Sektor (u16), +24 x,
// +28 y, +32 Ebene, +45 Auslöser (+0x34), +51 Namensschlüssel. Davor stehen 0xBAADBEEF und die Kategorie (0x602300).
OriginalObject read_object(ByteView v, size_t m) {
    OriginalObject o;
    o.id = v.read<uint32_t>(m + 10);
    o.category = m >= 8 ? v.read<uint32_t>(m - 8) : 0;
    o.type = v.read<uint32_t>(m + 14);
    o.flags = v.read<uint32_t>(m + 18);
    o.sector = v.read<uint16_t>(m + 22);
    o.x = v.read<int32_t>(m + 24);
    o.y = v.read<int32_t>(m + 28);
    o.floor = v.read<uint8_t>(m + 32);
    o.trigger = v.read<uint32_t>(m + 45);
    o.name_key = v.read<uint32_t>(m + 51);
    return o;
}

bool in_world(const OriginalObject& o) {
    const double max_unit = 6400.0 * kUnitsPerCell;  // 100 Sektoren zu 64 Zellen
    return (o.x != 0 || o.y != 0) && o.x >= 0 && o.y >= 0 && o.x < max_unit && o.y < max_unit && o.floor <= 15;
}

constexpr uint32_t kCategoryContainer = 4;
constexpr uint32_t kCategoryDoor = 10;
constexpr uint32_t kDestroyed = 0x10;  // +0x14: zerstört, steht noch in der Tabelle (0x602D10)
// +0x14 eines Items: Bits 0x2, 0x200, 0x400 trägt ein getragenes, 0x1 und 0x200 ein vom Skript als Zierde gesetztes;
// aus einem Behälter geworfen oder abgelegt hat es keins davon (an den Testständen, docs/module-savegame.md).
constexpr uint32_t kNotLoose = 0x603;
constexpr uint32_t kCarried = 0x402;

// Richtungsvektor +0x70 (0x44FC50) auf Länge 1; seine Länge im Stand ist beliebig.
void read_direction(ByteView v, size_t m, double& out_x, double& out_y) {
    const double dx = m + 87 <= v.size ? v.read<float>(m + 79) : 0.0;
    const double dy = m + 87 <= v.size ? v.read<float>(m + 83) : 0.0;
    const double len = std::sqrt(dx * dx + dy * dy);
    if (std::isfinite(len) && len > 1e-6) out_x = dx / len, out_y = dy / len;
}

// Kreaturstrom wie oben: Plätze bei 435, Seite bei 511 (+0x1F0), Flagwort bei 515, Leben bei 969 und 973.
OriginalCreature read_creature(ByteView objects, const std::map<uint32_t, size_t>& index, const OriginalObject& o,
                               size_t m, ByteView c) {
    OriginalCreature r;
    r.object = o;
    r.side = c.read<uint32_t>(511);
    r.mode = c.read<uint32_t>(515);
    r.max_health = c.read<int32_t>(969);
    r.health = c.read<int32_t>(973);
    read_direction(objects, m, r.dir_x, r.dir_y);
    for (int slot = 0; slot < 18; ++slot) {  // Platz 18 ist die Verbindung zum Reittier
        const auto item = index.find(c.read<uint32_t>(435 + 4 * size_t(slot)));
        if (item != index.end() && item->first != 0) r.equipment.push_back(objects.read<uint32_t>(item->second + 14));
    }
    return r;
}

// Abschnitt 0x81 (cWorld 0x63B580): 0xFACEDEAD, 256 Byte, Auslöser (u32 Zahl, je 20 Byte mit 0xDEAFFEED), 0xDEADC0DE,
// u32 Länge der Sektortabelle, dann je Sektor in der Reihenfolge seiner Kennung ab 1 (Platz 0 ist leer und fehlt;
// 0x623240): Flags +0x30, 128 Byte, u32, u32 n, n Sätze zu 76 Byte und nur bei behaltenen Kreaturen 0x01234321, u32
// Alter, u32 k, k Sätze zu 48 Byte. Dahinter folgt der nächste Teil mit seiner Zahl 8.
void read_sectors(ByteView v, OriginalWorld& w) {
    constexpr uint32_t kWorldMarker = 0xFACEDEADu, kTriggerMarker = 0xDEAFFEEDu, kKeptMarker = 0x01234321u;
    if (v.read<uint32_t>(0) != kWorldMarker) throw std::runtime_error("Abschnitt der Sektoren ohne Marke");
    size_t p = 4 + 256;
    const uint32_t triggers = v.read<uint32_t>(p);
    p += 4;
    if (triggers > (v.size - p) / 20) throw std::runtime_error("zu viele Auslöser");
    // Satz (0x4165A0): Marke, u32 +0x00, u16 +0x04 Flags, u16 +0x0A Zustand, u32 +0x06 Objekt, u32 +0x0C Schlüssel.
    w.trigger_states.reserve(triggers);
    for (uint32_t i = 0; i < triggers; ++i, p += 20) {
        if (v.read<uint32_t>(p) != kTriggerMarker) throw std::runtime_error("Auslöser ohne Marke");
        w.trigger_states.push_back(v.read<uint16_t>(p + 10));
    }
    if (v.read<uint32_t>(p) != kBlockMarker) throw std::runtime_error("Sektoren ohne Marke");
    const uint32_t sectors = v.read<uint32_t>(p + 4);
    p += 8;
    if (!sectors || sectors - 1 > (v.size - p) / 140) throw std::runtime_error("zu viele Sektoren");
    w.sector_at.assign(size_t(sectors), size_t(0));
    for (uint32_t id = 1; id < sectors; ++id) {
        w.sector_at[id] = p;
        const uint32_t flags = v.read<uint32_t>(p);
        const uint32_t n = v.read<uint32_t>(p + 136);
        OriginalSectorMap map;
        map.id = id;
        map.entered = (flags & 0x20000) != 0;
        bool any = map.entered;
        for (size_t k = 0; k < map.bits.size(); ++k) {
            map.bits[k] = v.read<uint8_t>(p + 4 + k);
            any = any || map.bits[k] != 0;
        }
        if (any) w.maps.push_back(map);
        p += 140;
        if (n > (v.size - p) / 76) throw std::runtime_error("Sektor zu lang");
        // Die n Sätze sind die Auslöseflächen: u16 x, y, Ebene der unteren Ecke, u16 x, y der oberen (dahinter 2
        // Byte ohne Bedeutung), char[64] Name.
        for (uint32_t i = 0; i < n; ++i, p += 76) {
            OriginalBox b;
            b.x0 = v.read<uint16_t>(p);
            b.y0 = v.read<uint16_t>(p + 2);
            b.layer = v.read<uint16_t>(p + 4);
            b.x1 = v.read<uint16_t>(p + 6);
            b.y1 = v.read<uint16_t>(p + 8);
            for (size_t k = 12; k < 76 && v.read<uint8_t>(p + k); ++k) b.name += char(v.read<uint8_t>(p + k));
            w.boxes.push_back(std::move(b));
        }
        if (p + 12 <= v.size && v.read<uint32_t>(p) == kKeptMarker) {
            const uint32_t k = v.read<uint32_t>(p + 8);
            p += 12;
            if (k > (v.size - p) / 48) throw std::runtime_error("Sektor zu lang");
            p += 48 * size_t(k);
        }
        if (flags & 0x400) w.init_sectors.push_back(id);
        if (flags & 0x800) w.active_sectors.push_back(id);
    }
    if (v.read<uint32_t>(p) != 8) throw std::runtime_error("Sektoren enden an der falschen Stelle");
}

// Die Welt aus den Objekten und den Sektoren; wirft bei kaputten Längen. hero und controlled bleiben außen vor.
OriginalWorld read_world(ByteView objects, const std::map<uint32_t, size_t>& index, ByteView sectors, uint32_t hero,
                         uint32_t controlled) {
    OriginalWorld w;
    for (const auto& [id, m] : index) {
        const OriginalObject o = read_object(objects, m);
        if ((o.flags & kDestroyed) || !in_world(o)) continue;
        if (o.category == kCategoryContainer || o.category == kCategoryDoor) {
            (o.category == kCategoryDoor ? w.doors : w.containers).push_back(o);
            continue;
        }
        const ByteView c = creature_stream(objects, m);
        if (!c.empty()) {
            if (id != hero && id != controlled) w.creatures.push_back(read_creature(objects, index, o, m, c));
        } else {
            if (!(o.flags & kCarried)) w.lying.push_back(o);
            OriginalGroundItem g{o, HeroItem()};
            if (!(o.flags & kNotLoose) && read_hero_item(objects, m, g.item)) w.ground.push_back(std::move(g));
        }
    }
    read_sectors(sectors, w);
    w.valid = true;
    return w;
}

void read_hero(ByteView file, const AmDirectory& dir, ByteView objects, const std::map<uint32_t, size_t>& index,
               OriginalSave& out) {
    const std::vector<uint8_t> engine = section(file, dir, kSecEngine);
    if (engine.size() < 14) throw std::runtime_error("Spielstand: Abschnitt der Engine fehlt");
    const uint32_t controlled = view(engine).read<uint32_t>(10);  // +0x13C: Held oder sein Pferd

    OriginalHero& h = out.hero;
    auto it = index.find(controlled);
    if (it == index.end()) throw std::runtime_error("Spielstand: das gesteuerte Objekt fehlt");
    ByteView c = creature_stream(objects, it->second);
    if (c.empty()) throw std::runtime_error("Spielstand: das gesteuerte Objekt ist keine Kreatur");
    size_t marker = it->second;
    // Beritten steuert das Original das Pferd; sein Platz 18 nennt den Reiter (OpenSacred docs/re/horses.md, an keinem
    // Stand geprüft). Findet sich dort keiner, zählt die Kreatur vom Typ der Heldenklasse.
    auto is_hero = [&](size_t m) {
        return !creature_stream(objects, m).empty() && day_class(objects.read<uint32_t>(m + 14)) == out.info.hero_class;
    };
    if (!is_hero(marker)) {
        const auto rider = index.find(c.read<uint32_t>(435 + 4 * 18));
        auto found = rider != index.end() && is_hero(rider->second)
                         ? rider
                         : std::find_if(index.begin(), index.end(), [&](const auto& o) { return is_hero(o.second); });
        if (found == index.end()) throw std::runtime_error("Spielstand: der Held fehlt unter den Objekten");
        marker = found->second;
        c = creature_stream(objects, marker);
        h.riding = true;
    }
    h.object_id = objects.read<uint32_t>(marker + 10);
    h.marker = marker;
    h.control_marker = it->second;
    // Lage vom gesteuerten Objekt (beritten: vom Pferd).
    const size_t at = index.at(controlled);
    if (h.riding) h.horse_type = objects.read<uint32_t>(at + 14);  // wie der Typ des Helden bei marker + 14
    h.x = objects.read<int32_t>(at + 24);
    h.y = objects.read<int32_t>(at + 28);
    h.floor = objects.read<uint8_t>(at + 32);
    const double max_unit = 6400.0 * kUnitsPerCell;  // 100 Sektoren zu 64 Zellen
    if (h.x < 0 || h.y < 0 || h.x >= max_unit || h.y >= max_unit || h.floor > 15)
        throw std::runtime_error("Spielstand: Lage des Helden außerhalb der Welt");
    read_direction(objects, at, h.dir_x, h.dir_y);
    // Werte +0x128 bis +0x13F liegen vor dem Rest: +0x12C höchstes Leben, +0x130 Leben.
    h.max_health = c.read<int32_t>(969);
    h.health = c.read<int32_t>(973);

    h.data.magic = "AMS";
    h.data.version = kOriginalSaveVersion;
    h.data.stats = parse_hero_stats(c);
    h.data.summary = out.info.summary;
    // Stufen enden bei 216 (0x57E160); kein Held kennt auch nur annähernd 128 Künste und Zauber.
    if (h.data.stats.level < 1 || h.data.stats.level > 216 || h.data.stats.arts.size() > 128)
        throw std::runtime_error("Spielstand: unplausible Werte des Helden");
    if (day_class(h.data.stats.hero_class) != out.info.hero_class)
        throw std::runtime_error("Spielstand: Klasse der Werte passt nicht zum Kopf");
    h.data.stats.hero_class = out.info.hero_class;

    const std::vector<uint8_t> containers_data = section(file, dir, kSecContainers);
    const ByteView containers = view(containers_data);
    if (containers.size >= 4 && containers.read<uint32_t>(0) > uint32_t(kSecondContainer)) {
        size_t next = 4;  // each container is as long as its lists
        for (int number = 0; number <= kSecondContainer; ++number) {
            if (containers.read<uint32_t>(next) != kBlockMarker)
                throw std::runtime_error("Spielstand: Behälter ohne Marke");
            const ByteView rest = containers.sub(next + 4, containers.size - next - 4);
            if (number == kBackpackContainer) h.data.backpack = parse_hero_container(rest);
            if (number == kSecondContainer) h.data.second_container = parse_hero_container(rest);
            next += 4 + hero_container_size(rest);
        }
    } else {
        out.notes.push_back("Rucksack fehlt (Abschnitt 0x8D)");
    }

    // Gegenstand am Mauszeiger: u32 Art (1 Gegenstand), u32 Kategorie, u32 Objektkennung, u32 Typ.
    const std::vector<uint8_t> cursor = section(file, dir, kSecCursor);
    if (cursor.size() >= 16 && view(cursor).read<uint32_t>(0) == 1) h.held = view(cursor).read<uint32_t>(8);

    std::vector<uint32_t> ids(std::begin(h.data.stats.equipment), std::end(h.data.stats.equipment));
    for (const BackpackCell& cell : h.data.backpack.cells) ids.push_back(cell.object_id);
    ids.insert(ids.end(), h.data.backpack.weapon_sets.begin(), h.data.backpack.weapon_sets.end());
    ids.push_back(h.held);
    int missing = 0;
    for (const uint32_t id : ids) {
        if (!id) continue;
        const bool have = std::any_of(h.data.items.begin(), h.data.items.end(),
                                      [id](const HeroItem& i) { return i.object_id == id; });
        if (have) continue;
        const auto found = index.find(id);
        HeroItem item;
        if (found != index.end() && read_hero_item(objects, found->second, item))
            h.data.items.push_back(std::move(item));
        else
            ++missing;
    }
    if (missing) out.notes.push_back(std::to_string(missing) + " Gegenstände des Helden nicht gefunden");
    if (!h.data.second_container.cells.empty())
        out.notes.push_back(std::to_string(h.data.second_container.cells.size()) +
                            " Gegenstände im zweiten Behälter übersprungen");
}

// Leser mit Position für den Queststand; false, sobald etwas nicht passt.
struct Walk {
    ByteView v;
    size_t pos = 0;
    bool ok = true;
    bool skip(size_t n) {
        if (!ok || n > v.size - pos) return ok = false;
        pos += n;
        return true;
    }
    uint32_t u32() {
        const size_t at = pos;
        return skip(4) ? v.read<uint32_t>(at) : 0;
    }
    bool marker() { return u32() == kQuestMarker && ok; }
    // u32 Anzahl und so viele Sätze fester Größe; start bekommt die Stelle des ersten Satzes.
    uint32_t table(size_t record, size_t* start = nullptr) {
        const uint32_t n = u32();
        if (!ok || n > (v.size - pos) / record) {
            ok = false;
            return 0;
        }
        if (start) *start = pos;
        pos += n * record;
        return n;
    }
};

// Hinter dem Questbuch (0x46655D bis 0x466B29): Tabelle zu 24 Byte mit je zwei Listen zu 44 und 4, vier
// Zuordnungen (Schlüssel und Liste zu 8; Paare zu 8; Liste zu 4; Liste zu 32), dann höchstens 10.000 Sätze
// {u32 Objekt, char Name[64]}. Passt etwas nicht, bleibt die Liste leer.
void read_functions(Walk w, OriginalQuestState& q) {
    static constexpr uint32_t kMost = 10000;
    // u32 Anzahl und je Eintrag head Byte, dahinter die Listen dieser Satzgrößen.
    const auto nested = [&w](size_t head, std::initializer_list<size_t> lists) {
        const uint32_t n = w.u32();
        if (n > kMost) w.ok = false;
        for (uint32_t i = 0; w.ok && i < n; ++i) {
            w.skip(head);
            for (const size_t record : lists) w.table(record);
        }
    };
    nested(24, {44, 4});
    nested(4, {8});
    w.table(8);
    nested(4, {4});
    nested(4, {32});
    size_t start = 0;
    const uint32_t n = w.table(68, &start);
    if (!w.ok || n > kMost) return;
    for (uint32_t i = 0; i < n; ++i) {
        const size_t r = start + 68 * size_t(i);
        OriginalQuestState::Function f{w.v.read<uint32_t>(r), w.v.read_string(r + 4, 64)};
        if (f.name.empty() || f.name.size() > 63 || static_cast<unsigned char>(f.name[0]) < 0x20) {
            q.functions.clear();
            return;
        }
        q.functions.push_back(std::move(f));
    }
    q.functions_valid = true;
}

// Hinter den Variablen: Tabellen zu 24, 72 und 8, Marke, 0x80 Byte, Tabelle zu 4, dann das Questbuch zu 368 Byte
// (0x46632F bis 0x466557). Ein Eintrag: +0 Art (3 Hauptquest), +4 Zustand, +8 Quest, +12 zwei Wörter Kompass (das
// erste -1: auf ein Objekt), +20 x, +24 y, +28 Halbmesser, +32 Titel, +36 zehn Zeilen.
void read_book(Walk w, OriginalQuestState& q) {
    for (const size_t record : {size_t(24), size_t(72), size_t(8)}) w.table(record);
    if (!w.marker()) return;
    w.skip(0x80);
    w.table(4);
    size_t start = 0;
    const uint32_t n = w.table(368, &start);
    if (!w.ok) return;
    for (uint32_t i = 0; i < n; ++i) {
        const size_t r = start + 368 * size_t(i);
        OriginalQuestState::BookEntry e;
        e.state = w.v.read<int32_t>(r + 4);
        e.quest = w.v.read<int32_t>(r + 8);
        e.on_object = w.v.read<int32_t>(r + 12) == -1;
        e.x = w.v.read<int32_t>(r + 20);
        e.y = w.v.read<int32_t>(r + 24);
        e.radius = w.v.read<int32_t>(r + 28);
        e.title = w.v.read<uint32_t>(r + 32) & 0x7FFFFFFFu;
        for (size_t line = 0; line < 10; ++line)
            if (const uint32_t key = w.v.read<uint32_t>(r + 36 + 4 * line)) e.lines.push_back(key & 0x7FFFFFFFu);
        e.chapter = w.v.read<uint16_t>(r + 0x168);  // im Speicher +0x16C: vor dem Titel fehlen vier Byte
        q.book.push_back(std::move(e));
    }
    q.book_valid = true;
    read_functions(w, q);
}

// Hinter den Regionen (variabel lang): Marke, 0x2000 Byte, Tabelle zu 4, 0xA00 Byte, Dialoge zu 80, DefPos zu 100,
// Tabellen zu 8, 60 und 88, Marke, Tabelle zu 128, Variablen zu 36 (0x4660AD bis 0x466312).
bool read_variables(ByteView v, size_t at, OriginalQuestState& q) {
    Walk w{v, at};
    if (!w.marker()) return false;
    w.skip(0x2000);
    w.table(4);
    w.skip(0xA00);
    size_t dialogs = 0;
    const uint32_t nd = w.table(80, &dialogs);
    for (const size_t record : {size_t(100), size_t(8), size_t(60), size_t(88)}) w.table(record);
    if (!w.marker()) return false;
    w.table(128);
    size_t start = 0;
    const uint32_t n = w.table(36, &start);
    if (!w.ok) return false;
    q.variables_at = start;
    for (uint32_t i = 0; i < n; ++i) {
        const size_t r = start + 36 * size_t(i);
        q.variables.push_back({v.read_string(r, 32), v.read<int32_t>(r + 32)});
    }
    // Dialog: +4 Name, +0x48 Bild, +0x4C Kreatur (an den Testständen: wie der Dialog der Kreatur in der Sitzung).
    for (uint32_t i = 0; i < nd; ++i) {
        const size_t r = dialogs + 80 * size_t(i);
        if (const uint32_t creature = v.read<uint32_t>(r + 0x4C))
            q.dialogs.push_back({v.read_string(r + 4, 64), v.read<int32_t>(r + 0x48), creature});
    }
    read_book(w, q);
    return true;
}

// u32 key, then experience, gold and level, each xor the key, 512 words the loader skips, kHeroCheckEnd
// (0x467246 to 0x4672EF). It stands behind tables this reader does not walk, so it is searched from the end.
void read_hero_check(ByteView v, OriginalQuestState& q) {
    constexpr uint32_t kHeroCheckKey = 0xEFEFEFEFu, kHeroCheckEnd = 0xD00FD00Fu;
    constexpr size_t kEnd = 16 + 4 * 512;
    if (v.size < kEnd + 4) return;
    for (size_t p = v.size - kEnd - 4; p > 0; --p) {
        if (v.read<uint32_t>(p) != kHeroCheckKey || v.read<uint32_t>(p + kEnd) != kHeroCheckEnd) continue;
        const auto word = [&](size_t at) { return v.read<uint32_t>(p + at) ^ kHeroCheckKey; };
        q.hero_check = OriginalQuestState::HeroCheck{word(4), word(8), word(12)};
        q.hero_check_at = p;
        return;
    }
}

}  // namespace

OriginalQuestState read_original_quest_state(ByteView v) {
    OriginalQuestState q;
    Walk w{v};
    const uint32_t head = w.u32();
    if (head != kObjectMarker && head != kCheaterMarker) return q;
    if (!w.marker()) return q;
    w.skip(12);
    if (!w.marker()) return q;
    // Die Tabellen von Vectoren.bin mit ihrem Laufzeitstand: Funktionen zu 84, Quests zu 292 Byte.
    size_t functions = 0, quests = 0;
    const uint32_t nf = w.table(84, &functions);
    if (!w.marker()) return q;
    const uint32_t nq = w.table(292, &quests);
    if (!w.marker() || !w.ok) return q;
    for (size_t p = w.pos; p + 4 <= v.size; ++p) {
        if (v.read<uint32_t>(p) != kQuestMarker) continue;
        q = OriginalQuestState();
        if (!read_variables(v, p, q)) continue;
        q.valid = true;
        break;
    }
    if (!q.valid) return q;
    q.function_count = nf;
    q.functions_at = functions;
    q.quests_at = quests;
    read_hero_check(v, q);
    for (uint32_t i = 0; i < nf; ++i) {
        const size_t r = functions + 84 * size_t(i);
        if (v.read<uint32_t>(r + 80)) q.done.push_back({i, v.read_string(r, 64)});
    }
    q.quests.reserve(nq);
    for (uint32_t i = 0; i < nq; ++i) {
        const size_t r = quests + 292 * size_t(i);
        q.quests.push_back({v.read<uint32_t>(r), v.read<uint32_t>(r + 0x120)});
    }
    return q;
}

// The statistics (0x424E10) begin with the 16 latest kills, records of 0x24 bytes, the newest last.
static LastFoe read_last_foe(ByteView statistics) {
    constexpr size_t kNewest = 15 * 0x24;
    return {statistics.read<uint32_t>(kNewest), statistics.read<uint16_t>(kNewest + 0x1E)};
}

OriginalSaveInfo read_original_save_info(ByteView file) {
    return read_info(file, open_save(file));
}

OriginalSave read_original_save(ByteView file) {
    const AmDirectory dir = open_save(file);
    OriginalSave s;
    s.info = read_info(file, dir);
    {
        const std::vector<uint8_t> objects_data = section(file, dir, kSecObjects);
        const ByteView objects = view(objects_data);
        const std::map<uint32_t, size_t> index = index_objects(objects);
        read_hero(file, dir, objects, index, s);
        try {
            const std::vector<uint8_t> engine = section(file, dir, kSecEngine);
            const std::vector<uint8_t> sectors = section(file, dir, kSecSectors);
            s.world = read_world(objects, index, view(sectors), s.hero.object_id, view(engine).read<uint32_t>(10));
        } catch (const std::exception& e) {
            s.notes.push_back(std::string("Welt: ") + e.what());
        }
    }
    if (!s.world.valid) s.notes.push_back("Welt nicht gelesen");
    try {
        const std::vector<uint8_t> statistics = section(file, dir, kSecStatistics);
        s.hero.last_foe = read_last_foe(view(statistics));
    } catch (const std::exception& e) {
        s.notes.push_back(std::string("statistics: ") + e.what());
    }
    try {
        const std::vector<uint8_t> quests = section(file, dir, kSecQuests);
        s.quests = read_original_quest_state(view(quests));
    } catch (const std::exception& e) {
        s.notes.push_back(std::string("Queststand: ") + e.what());
    }
    if (!s.quests.valid) s.notes.push_back("Queststand nicht gelesen");
    return s;
}

}  // namespace sacred
