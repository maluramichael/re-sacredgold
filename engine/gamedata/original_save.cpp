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
constexpr uint32_t kSecContainers = 0x8D;
constexpr uint32_t kSecPicture = 0x93;
constexpr uint32_t kSecCursor = 0x98;
constexpr uint32_t kSecObjects = 0xA0;
constexpr uint32_t kSecQuests = 0xA1;
constexpr uint32_t kSecSummary = 0xC3;

constexpr uint32_t kHeaderMarker = 0xBAADF00Du;
constexpr uint32_t kRecordMarker = 0xBAADBEEFu;  // vor jedem Objekt (0x602300)
constexpr uint32_t kObjectMarker = 0xFEEDF00Du;  // Anfang des Objekts (0x449AA0)
constexpr uint32_t kCreatureMarker = 0xC0DEF00Du;
constexpr uint32_t kStatsMarker = 0xDEADBEEFu;  // vor den Werten (0x585260)
constexpr uint32_t kBlockMarker = 0xDEADC0DEu;
constexpr uint32_t kQuestMarker = 0x12341234u;  // zwischen den Teilen des Queststands (0x465690)
constexpr uint32_t kCheaterMarker = 0xFEA4FEA4u;

constexpr double kUnitsPerCell = 53.66563;
constexpr size_t kContainerStride = 4 + 4444;  // Marke und ein Behälter wie 0xCA
constexpr int kBackpackContainer = 1;          // wie 0xCA der Heldendateien
constexpr int kSecondContainer = 17;           // wie 0xCB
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
constexpr uint32_t kDestroyed = 0x10;  // +0x14: zerstört, steht noch in der Tabelle (0x602D10)

// Die Welt aus den Objekten; wirft bei kaputten Längen.
OriginalWorld read_world(ByteView objects, const std::map<uint32_t, size_t>& index) {
    OriginalWorld w;
    for (const auto& [id, m] : index) {
        const OriginalObject o = read_object(objects, m);
        if ((o.flags & kDestroyed) || !in_world(o)) continue;
        if (o.category == kCategoryContainer) w.containers.push_back(o);
    }
    w.valid = !index.empty();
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
    // Lage vom gesteuerten Objekt (beritten: vom Pferd).
    const size_t at = index.at(controlled);
    h.x = objects.read<int32_t>(at + 24);
    h.y = objects.read<int32_t>(at + 28);
    h.floor = objects.read<uint8_t>(at + 32);
    const double max_unit = 6400.0 * kUnitsPerCell;  // 100 Sektoren zu 64 Zellen
    if (h.x < 0 || h.y < 0 || h.x >= max_unit || h.y >= max_unit || h.floor > 15)
        throw std::runtime_error("Spielstand: Lage des Helden außerhalb der Welt");
    // Richtungsvektor +0x70 (0x44FC50), seine Länge ist beliebig.
    const double dx = at + 87 <= objects.size ? objects.read<float>(at + 79) : 0.0;
    const double dy = at + 87 <= objects.size ? objects.read<float>(at + 83) : 0.0;
    const double len = std::sqrt(dx * dx + dy * dy);
    if (std::isfinite(len) && len > 1e-6) h.dir_x = dx / len, h.dir_y = dy / len;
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
    auto container = [&](int number) {
        const size_t at_marker = 4 + kContainerStride * size_t(number);
        if (containers.read<uint32_t>(at_marker) != kBlockMarker)
            throw std::runtime_error("Spielstand: Behälter ohne Marke");
        return parse_hero_container(containers.sub(at_marker + 4, kContainerStride - 4));
    };
    if (containers.size >= 4 && containers.read<uint32_t>(0) > uint32_t(kSecondContainer)) {
        h.data.backpack = container(kBackpackContainer);
        h.data.second_container = container(kSecondContainer);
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

// Hinter den Regionen (variabel lang): Marke, 0x2000 Byte, Tabelle zu 4, 0xA00 Byte, Dialoge zu 80, DefPos zu 100,
// Tabellen zu 8, 60 und 88, Marke, Tabelle zu 128, Variablen zu 36 (0x4660AD bis 0x466312).
bool read_variables(ByteView v, size_t at, std::vector<OriginalQuestState::Variable>& out) {
    Walk w{v, at};
    if (!w.marker()) return false;
    w.skip(0x2000);
    w.table(4);
    w.skip(0xA00);
    for (const size_t record : {size_t(80), size_t(100), size_t(8), size_t(60), size_t(88)}) w.table(record);
    if (!w.marker()) return false;
    w.table(128);
    size_t start = 0;
    const uint32_t n = w.table(36, &start);
    if (!w.ok) return false;
    for (uint32_t i = 0; i < n; ++i) {
        const size_t r = start + 36 * size_t(i);
        out.push_back({v.read_string(r, 32), v.read<int32_t>(r + 32)});
    }
    return true;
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
        q.variables.clear();
        if (!read_variables(v, p, q.variables)) continue;
        q.valid = true;
        break;
    }
    if (!q.valid) return q;
    q.function_count = nf;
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
            s.world = read_world(objects, index);
        } catch (const std::exception& e) {
            s.notes.push_back(std::string("Welt: ") + e.what());
        }
    }
    if (!s.world.valid) s.notes.push_back("Welt nicht gelesen");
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
