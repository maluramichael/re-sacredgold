// Spielstände im Format des Originals schreiben (gamedata/original_save_write.h, re/deflate.h). Ohne Spieldaten am
// künstlichen Stand aus original_save_fixture.h; mit Daten an den vom Original geschriebenen Ständen unter
// <spiel>/../oracle/saves (oder SACRED_ORACLE/saves, nie eingecheckt, ohne sie übersprungen). Geschrieben wird nur in
// den Speicher, nie in einen Ordner des Spiels.
#include "platform/clock.h"
#include "platform/os.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "core/file.h"
#include "game/hero_character.h"
#include "game/original_export.h"
#include "game/original_load.h"
#include "game/session.h"
#include "gamedata/am_container.h"
#include "gamedata/original_save.h"
#include "gamedata/original_save_write.h"
#include "oracle_path.h"
#include "original_save_fixture.h"
#include "re/deflate.h"
#include "re/inflate.h"
#include "script/interpreter.h"

using namespace sacred;
using sacred::test::check;

namespace {

using namespace sacred::test::fixture;

std::string saves_dir(const std::string& game_dir) {
    return sacred::test::oracle_saves_dir(game_dir);
}

uint32_t xorshift(uint32_t& s) {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
}

// Entpackter Abschnitt nach Kennung (gepackte und ungepackte Form zählen gleich).
Bytes section(ByteView file, uint32_t tag, uint32_t packed_tag = 0) {
    const AmDirectory dir = am_directory(file);
    for (const AmEntry& e : dir.entries)
        if (e.tag == tag || (packed_tag && e.tag == packed_tag)) return am_unpack(file, e);
    return Bytes();
}

// Stellen, an denen zwei gleich lange Puffer abweichen: erste, letzte und Anzahl.
struct Diff {
    size_t count = 0, first = 0, last = 0;
};
Diff diff(const Bytes& a, const Bytes& b) {
    Diff d;
    if (a.size() != b.size()) {
        d.count = size_t(-1);
        return d;
    }
    for (size_t i = 0; i < a.size(); ++i)
        if (a[i] != b[i]) {
            if (!d.count) d.first = i;
            d.last = i;
            ++d.count;
        }
    return d;
}

bool round_trips(const Bytes& raw) {
    const Bytes z = re::zlib_compress(view(raw));
    const Bytes back = re::zlib_decompress(view(z), raw.size(), raw.size());
    return back == raw;
}

// Alle Felder, die der Leser liefert und die ein Schreiber ohne Änderung nicht berühren darf.
bool same_world(const OriginalSave& a, const OriginalSave& b) {
    return a.world.creatures.size() == b.world.creatures.size() &&
           a.world.containers.size() == b.world.containers.size() && a.world.ground.size() == b.world.ground.size() &&
           a.world.doors.size() == b.world.doors.size() && a.world.trigger_states == b.world.trigger_states &&
           a.world.boxes.size() == b.world.boxes.size() && a.world.init_sectors == b.world.init_sectors &&
           a.world.active_sectors == b.world.active_sectors && a.quests.variables.size() == b.quests.variables.size() &&
           a.quests.book.size() == b.quests.book.size() && a.quests.dialogs.size() == b.quests.dialogs.size() &&
           a.quests.functions.size() == b.quests.functions.size() &&
           a.hero.data.items.size() == b.hero.data.items.size() &&
           a.hero.data.backpack.cells.size() == b.hero.data.backpack.cells.size() &&
           a.hero.data.stats.equipment[13] == b.hero.data.stats.equipment[13] &&
           a.hero.data.stats.arts.size() == b.hero.data.stats.arts.size();
}

// Eine Änderung an jedem Feld, das der Schreiber kennt.
OriginalSaveEdit full_edit(const OriginalSave& base) {
    OriginalSaveEdit e;
    e.name = "Sp\xc3\xa4ter \xe2\x82\xac";  // UTF-8: "Später" und das Eurozeichen
    e.calendar = OriginalGameDate{1370, 3, 21, 17, 5};
    e.written = OriginalSaveDate{2027, 1, 15, 9, 7, 33};
    e.picture = Image(128, 96, 0xFF00FF00u);  // ganz grün
    e.hero.x = base.hero.x + 2000.0;
    e.hero.y = base.hero.y + 1000.0;
    e.hero.floor = base.hero.floor == 0 ? 1 : 0;
    e.hero.sector = 7;
    e.hero.dir_x = 0;
    e.hero.dir_y = -1;
    e.hero.health = 42;
    e.hero.max_health = 200;
    e.hero.experience = 123456;
    e.hero.gold = 7777;
    e.hero.level = 17;
    e.hero.attribute_points = 5;
    e.hero.skill_points = 6;
    e.hero.skills_to_learn = 2;
    e.hero.attribute_spent = std::array<uint8_t, 6>{1, 2, 3, 4, 5, 6};
    if (!base.quests.variables.empty()) e.variables[base.quests.variables.front().name] = 4711;
    if (!base.quests.quests.empty()) e.quest_flags.push_back({0, 0x15u});
    if (base.quests.function_count > 0) e.functions_done.push_back(0);
    return e;
}

// Experience, gold and level stand twice in a save. The original compares them after loading and kills the hero if they
// differ (0x46A2D7); the summary of the list has the gold once more.
void check_hero_copies(ByteView file, const OriginalSave& s, const std::string& at) {
    const HeroStats& hero = s.hero.data.stats;
    const auto& copy = s.quests.hero_check;
    check(copy && copy->experience == hero.experience && copy->gold == hero.gold && copy->level == hero.level,
          at + "second copy of experience, gold and level like the hero");
    check(view(section(file, 0xC3)).read<uint32_t>(256) == hero.gold, at + "gold in the summary like the hero");
}

void check_full_edit(const OriginalSave& base, const OriginalSave& s, const OriginalSaveEdit& e,
                     const std::string& at) {
    check(s.info.name == *e.name, at + "Name über Windows-1252 (Umlaut und Eurozeichen bei 0x80)");
    check(s.info.calendar.year == 1370 && s.info.calendar.month == 3 && s.info.calendar.day == 21 &&
              s.info.calendar.hour == 17 && s.info.calendar.minute == 5,
          at + "Spielkalender");
    check(s.info.written.year == 2027 && s.info.written.month == 1 && s.info.written.day == 15 &&
              s.info.written.hour == 9 && s.info.written.minute == 7 && s.info.written.second == 33,
          at + "Uhr des Rechners");
    check(
        !s.info.picture.empty() && s.info.picture.at(5, 5) == 0xFF00FF00u && s.info.picture.at(127, 95) == 0xFF00FF00u,
        at + "Bild");
    const OriginalHero& h = s.hero;
    check(std::fabs(h.x - *e.hero.x) < 1 && std::fabs(h.y - *e.hero.y) < 1 && h.floor == *e.hero.floor, at + "Lage");
    check(std::fabs(h.dir_x) < 1e-3 && std::fabs(h.dir_y + 1) < 1e-3, at + "Richtung");
    check(h.health == 42 && h.max_health == 200, at + "Leben");
    check(h.data.stats.experience == 123456 && h.data.stats.gold == 7777 && h.data.stats.level == 17, at + "Werte");
    check(h.data.stats.attribute_points == 5 && h.data.stats.skill_points == 6 && h.data.stats.skills_to_learn == 2,
          at + "Punkte");
    check(h.data.stats.attribute_spent[0] == 1 && h.data.stats.attribute_spent[5] == 6, at + "verteilte Punkte");
    check(s.info.summary.level == 17, at + "Übersicht der Liste");
    check(same_world(base, s), at + "Welt, Quests und Gegenstände unverändert");
    if (!e.variables.empty()) {
        bool found = false;
        for (const auto& v : s.quests.variables)
            if (v.name == e.variables.begin()->first) found = v.value == 4711;
        check(found, at + "Variable");
    }
    if (!e.quest_flags.empty()) check(s.quests.quests[0].flags == 0x15u, at + "Questflags");
    if (!e.functions_done.empty()) {
        bool done0 = false;
        for (const auto& d : s.quests.done) done0 = done0 || d.index == 0;
        check(done0, at + "erledigte Funktion");
    }
    check(s.hero.object_id == base.hero.object_id, at + "Kennung des Helden");
}

}  // namespace

SACRED_TEST(deflate_roundtrip) {
    check(round_trips(Bytes()), "leer");
    check(round_trips(Bytes(1, 0x41)), "ein Byte");
    check(round_trips(Bytes(2, 0)) && round_trips(Bytes(3, 0)) && round_trips(Bytes(4, 7)), "wenige Bytes");
    Bytes zeros(3 << 20, 0);
    check(round_trips(zeros), "3 MiB Nullen");
    check(re::zlib_compress(view(zeros)).size() < zeros.size() / 100, "Nullen packen auf unter 1 Prozent");
    Bytes noise(300000);
    uint32_t s = 12345;
    for (uint8_t& b : noise) b = uint8_t(xorshift(s) >> 11);
    check(round_trips(noise), "Rauschen");
    // Wiederholungen in jedem Abstand bis zum Fenster und darüber, Längen bis 258 und darüber.
    Bytes mixed;
    for (const size_t gap : {1u, 2u, 3u, 5u, 100u, 4097u, 32767u, 32768u, 40000u}) {
        Bytes block(gap + 300);
        for (uint8_t& b : block) b = uint8_t(xorshift(s) >> 9);
        for (size_t i = 0; i < 300; ++i) block[gap + i] = block[i];  // vorwärts: überlappt bei kleinem Abstand
        mixed.insert(mixed.end(), block.begin(), block.end());
    }
    check(round_trips(mixed), "Wiederholungen in jedem Abstand");
    std::string text;
    for (int i = 0; i < 4000; ++i) text += "Date[14/ 2/1370] Time[ 8.30] " + std::to_string(i % 17) + "\n";
    const Bytes tb(text.begin(), text.end());
    check(round_trips(tb) && re::zlib_compress(view(tb)).size() < tb.size() / 4, "Text");
    // Kopf und Prüfsumme: so, wie das Original sie liest (zlib, Kopf 0x78 0xDA).
    const Bytes z = re::zlib_compress(view(tb));
    check(z.size() > 6 && z[0] == 0x78 && z[1] == 0xDA && ((z[0] << 8) | z[1]) % 31 == 0, "zlib-Kopf");
    Bytes bad = z;
    bad.back() ^= 1;
    bool refused = false;
    try {
        re::zlib_decompress(view(bad));
    } catch (const std::exception&) {
        refused = true;
    }
    check(refused, "gekippte Adler-Summe wird erkannt");
}

SACRED_TEST(original_save_write_identity) {
    const Bytes base = synthetic_save();
    check(!original_save_sums_valid(view(base)), "der künstliche Stand hat keine Kopfsummen");
    const Bytes out = write_original_save(view(base), OriginalSaveEdit());
    check(original_save_sums_valid(view(out)), "Kopfsummen stimmen");
    // Ohne Änderung: bis auf die Kopfsummen (0xE8 bis 0xFC) dieselben Bytes.
    check(out.size() == base.size(), "gleiche Länge");
    Bytes patched = base;
    update_original_save_sums(patched);
    check(patched == out, "ohne Änderung bis auf die Kopfsummen dieselbe Datei");
    const OriginalSave a = read_original_save(view(base)), b = read_original_save(view(out));
    check(same_world(a, b) && a.info.name == b.info.name && a.hero.health == b.hero.health, "gleicher Inhalt");
}

SACRED_TEST(original_save_write_patch) {
    const Bytes base = synthetic_save();
    const OriginalSave before = read_original_save(view(base));
    OriginalSaveEdit e = full_edit(before);
    e.maps.push_back({2, true, {}});
    e.maps.back().bits[0] = 0xAB;
    e.maps.back().bits[127] = 0xCD;
    std::vector<std::string> notes;
    const Bytes out = write_original_save(view(base), e, &notes);
    check(original_save_sums_valid(view(out)), "Kopfsummen stimmen");
    const OriginalSave s = read_original_save(view(out));
    check_full_edit(before, s, e, "künstlich: ");
    check_hero_copies(view(out), s, "künstlich: ");
    bool map = false;
    for (const OriginalSectorMap& m : s.world.maps)
        if (m.id == 2) map = m.entered && m.bits[0] == 0xAB && m.bits[127] == 0xCD;
    check(map, "aufgedeckte Karte und betreten");
    // Der künstliche Stand hat weder Kalender (0x8B) noch Beschreibung (0x95): beides wird gemeldet, nichts sonst.
    check(notes.size() == 2 && notes[0].find("Abschnitt fehlt") == 0 && notes[1].find("Abschnitt fehlt") == 0,
          "fehlende Abschnitte werden gemeldet");

    // Nichts außer den Stellen des Helden ändert sich im Objektabschnitt (Gegenstände, Truhe, Tür, Kreatur).
    const Bytes ob = section(view(base), 0xA0, 0xA0), oo = section(view(out), 0xA0, 0xA0);
    const Diff d = diff(ob, oo);
    check(d.count > 0 && d.count < 60 && d.first >= before.hero.marker - 16 && d.last < before.hero.marker + 1229,
          "Objektabschnitt: nur der Strom des Helden weicht ab");
    // The quest state only at the variable, the flags and the function (12 bytes) and the hero's second copy (12).
    const Diff q = diff(section(view(base), 0xA1, 0xA1), section(view(out), 0xA1, 0xA1));
    check(q.count > 0 && q.count <= 24, "Queststand: höchstens 24 Byte");
    // Die nicht berührten Abschnitte stehen byte für byte da.
    const AmDirectory db = am_directory(view(base)), dout = am_directory(view(out));
    check(db.entries.size() == dout.entries.size(), "gleiche Abschnitte");
    int same = 0;
    for (const AmEntry& eb : db.entries) {
        const AmEntry* eo = dout.find(eb.tag);
        if (!eo) continue;
        if (eb.disk == eo->disk && std::memcmp(base.data() + eb.offset, out.data() + eo->offset, eb.disk) == 0) ++same;
    }
    check(same >= 3, "Behälter, Engine und Zeiger unverändert");
    // Ein zweites Schreiben auf das Ergebnis ändert nichts mehr (der Schreiber ist wiederholbar).
    const Bytes again = write_original_save(view(out), OriginalSaveEdit());
    check(again == out, "Schreiben ohne Änderung auf das Ergebnis gibt dieselbe Datei");
}

SACRED_TEST(original_save_write_inventory) {
    const Bytes base = synthetic_save();
    const OriginalSave before = read_original_save(view(base));
    OriginalSaveEdit edit;
    OriginalSaveEdit::Inventory inventory;
    inventory.items = before.hero.data.items;
    inventory.items.push_back(before.world.ground.front().item);
    inventory.held = before.hero.held;
    inventory.backpack = before.hero.data.backpack;
    inventory.worn[13] = 0;
    inventory.backpack.cells.push_back({67, 18, 1, 1, 7901});
    inventory.backpack.cells.push_back({68, 22, 1, 1, 2149});
    edit.inventory = inventory;

    const Bytes out = write_original_save(view(base), edit);
    const OriginalSave after = read_original_save(view(out));
    check(after.hero.data.stats.equipment[13] == 0, "worn item removed from its old slot");
    check(after.info.summary.equipment[13] == 0, "save-list equipment summary follows the hero");
    check(after.hero.data.backpack.cells.size() == 3 && after.hero.data.backpack.cells[1].object_id == 18 &&
              after.hero.data.backpack.cells[1].index == 67 && after.hero.data.backpack.cells[2].object_id == 22 &&
              after.hero.data.backpack.cells[2].index == 68,
          "worn item and picked up ground item keep their backpack cells");
    check(after.hero.held == before.hero.held, "held item stays held");
    const auto item = [&](uint32_t id) -> const HeroItem* {
        for (const HeroItem& value : after.hero.data.items)
            if (value.object_id == id) return &value;
        return nullptr;
    };
    check(item(18) && item(18)->socketed.size() == 1 && item(18)->socketed[0].type == 9999,
          "socketed item values survive the export");
    check(item(22) && item(22)->type == before.world.ground.front().item.type &&
              item(22)->values.type == before.world.ground.front().item.values.type,
          "picked up item record survives the export");
    check(after.world.ground.size() + 1 == before.world.ground.size(), "picked up item is no longer on the ground");

    const AmDirectory db = am_directory(view(base)), dout = am_directory(view(out));
    for (const AmEntry& entry : db.entries) {
        if (entry.tag == 0x8D || entry.tag == 0x98 || entry.tag == 0xA0 || entry.tag == 0xC3) continue;
        const AmEntry* result = dout.find(entry.tag);
        check(result && entry.disk == result->disk &&
                  std::memcmp(base.data() + entry.offset, out.data() + result->offset, entry.disk) == 0,
              "inventory export changes zero bytes outside its four save sections");
    }
}

// Three saves of the original with the amount its inventory shows in the picture of the same name (scenario
// save-gold.txt): before a sale, after it, after a purchase.
SACRED_TEST_DATA(original_save_gold_samples) {
    const std::pair<const char*, uint32_t> samples[] = {
        {"gold-1-before.PAK", 52}, {"gold-2-sold.PAK", 252}, {"gold-3-bought.PAK", 121}};
    for (const auto& [name, gold] : samples) {
        const std::string path = sacred::test::native_oracle_path(game_dir, std::string("s7-gold/") + name, __func__);
        if (path.empty()) continue;
        const Bytes file = read_file(path);
        const OriginalSave s = read_original_save(view(file));
        const std::string at = std::string(name) + ": ";
        check(s.hero.data.stats.gold == gold, at + "gold as in the picture");
        check_hero_copies(view(file), s, at);
    }
}

// Any amount of gold comes back as written, in every place the original keeps it.
SACRED_TEST(original_save_write_gold) {
    const Bytes base = synthetic_save();
    for (const uint32_t gold : {0u, 1u, 19u, 52u, 5000u, 20052u, 0x7FFFFFFEu}) {
        OriginalSaveEdit e;
        e.hero.gold = gold;
        const Bytes out = write_original_save(view(base), e);
        const OriginalSave s = read_original_save(view(out));
        const std::string at = std::to_string(gold) + " gold: ";
        check(s.hero.data.stats.gold == gold && s.hero.data.stats.experience == 450, at + "read back");
        check_hero_copies(view(out), s, at);
    }
    // A base save whose copy is already wrong (exports before SAC-7767) is repaired by the next export.
    Bytes quests = section(view(base), 0xA1, 0xA1);
    set32(quests, read_original_save(view(base)).quests.hero_check_at + 4, 0);
    std::vector<Part> parts;
    for (const AmEntry& entry : am_directory(view(base)).entries) {
        const ByteView disk = view(base).sub(entry.offset, entry.disk);
        parts.push_back({entry.tag, entry.tag == 0xA1 ? packed(quests) : Bytes(disk.begin(), disk.end()), entry.size});
    }
    OriginalSaveEdit e;
    e.hero.gold = 7;
    const Bytes repaired = write_original_save(view(container(parts)), e);
    check_hero_copies(view(repaired), read_original_save(view(repaired)), "repaired: ");
}

// The combos of the hero stand behind the arts and come back as written.
SACRED_TEST(original_save_write_combos) {
    const Bytes base = synthetic_save();
    OriginalSaveEdit e;
    HeroCombos combos;
    combos[1].arts[0] = 1071;
    combos[1].levels[0] = 3;
    combos[1].arts[3] = 15;
    combos[1].levels[3] = 1;
    combos[1].wait = 58;
    combos[1].speed = 1.25f;
    combos[1].done = 12.5f;
    e.hero.combos = combos;
    const Bytes out = write_original_save(view(base), e);
    const HeroCombos read = read_original_save(view(out)).hero.data.stats.combos;
    check(read[1].arts[0] == 1071 && read[1].levels[0] == 3 && read[1].arts[3] == 15 && read[1].levels[3] == 1 &&
              read[1].wait == 58 && read[1].speed == 1.25f && read[1].done == 12.5f && read[0].wait == 1 &&
              !read[0].arts[0],
          "combos written and read back");
}

SACRED_TEST(original_save_write_rejects) {
    const Bytes base = synthetic_save();
    auto fails = [](const Bytes& b, const OriginalSaveEdit& e) {
        try {
            write_original_save(view(b), e);
            return false;
        } catch (const std::exception&) {
            return true;
        }
    };
    check(fails(Bytes(), OriginalSaveEdit()), "leerer Grundstand");
    check(fails(Bytes(5000, 0xAB), OriginalSaveEdit()), "Müll als Grundstand");
    Bytes v26 = base;
    v26[3] = 26;
    check(fails(v26, OriginalSaveEdit()), "andere Version");
    OriginalSaveEdit pic;
    pic.picture = Image(64, 48, 0xFF000000u);
    check(fails(base, pic), "Bild in falscher Größe");
    // Unbekannte Variable, Quest und Funktion, Sektor: gemeldet, nicht geschrieben.
    OriginalSaveEdit e;
    e.variables["gibtsnicht"] = 1;
    e.quest_flags.push_back({99, 1});
    e.functions_done.push_back(99);
    e.maps.push_back({77, false, {}});
    std::vector<std::string> notes;
    const Bytes out = write_original_save(view(base), e, &notes);
    check(notes.size() == 4, "vier Meldungen");
    Bytes expect = base;
    update_original_save_sums(expect);
    check(section(view(out), 0xA1, 0xA1) == section(view(expect), 0xA1, 0xA1), "Queststand unverändert");
    // Ein sehr langer Name wird gekürzt, nie über 63 Zeichen geschrieben.
    OriginalSaveEdit n;
    n.name = std::string(300, 'x');
    check(read_original_save(view(write_original_save(view(base), n))).info.name.size() == 63, "Name auf 63 Zeichen");
}

SACRED_TEST_DATA(original_save_write_files) {
    const std::string dir = saves_dir(game_dir);
    const char* const names[] = {"GAME01.PAK",          "GAME01-szenario.PAK", "GAME00-hand.PAK",
                                 "GAME00-gelaufen.PAK", "GAME00-boden.PAK",    "GAME00-quest.PAK",
                                 "GAME00-kampf.PAK",    "GAME00-gold.PAK",     "GAME00-tuer.PAK"};
    int seen = 0, patched = 0;
    for (const char* name : names) {
        const std::string path = path_join(dir, name);
        if (!file_exists(path)) {
            std::printf("     übersprungen, Spielstand fehlt: %s\n", path.c_str());
            continue;
        }
        ++seen;
        const Bytes file = read_file(path);
        const std::string at = std::string(name) + ": ";
        // Die Kopfsummen des Originals rechnet der Schreiber genau so (an jedem Stand belegt).
        check(original_save_sums_valid(view(file)), at + "Kopfsummen wie im Original");
        // Erfahrung und Gold an den Feldern, die der Schreiber ersetzt: 50 nach dem getöteten Räuber (kampf, gold,
        // tuer), 52 Gold nach dem Aufheben des Haufens (tuer), vorher 0.
        const OriginalSave live = read_original_save(view(file));
        const bool killed = std::strcmp(name, "GAME00-kampf.PAK") == 0 || std::strcmp(name, "GAME00-gold.PAK") == 0 ||
                            std::strcmp(name, "GAME00-tuer.PAK") == 0;
        check(live.hero.data.stats.experience == (killed ? 50u : 0u), at + "Erfahrung des Helden im Stand");
        check(live.hero.data.stats.gold == (std::strcmp(name, "GAME00-tuer.PAK") == 0 ? 52u : 0u),
              at + "Gold des Helden im Stand");
        check_hero_copies(view(file), live, at);
        // Ohne Änderung kommt dieselbe Datei heraus: Behälter, Plätze, Größen und Summen.
        const Bytes same = write_original_save(view(file), OriginalSaveEdit());
        check(same == file, at + "ohne Änderung byte für byte dieselbe Datei");
        if (patched >= 2) continue;
        ++patched;
        const OriginalSave before = read_original_save(view(file));
        OriginalSaveEdit e = full_edit(before);
        for (const OriginalSectorMap& m : before.world.maps)
            if (m.id != 0) {
                OriginalSectorMap n = m;
                n.entered = true;
                n.bits[3] ^= 0x55;
                e.maps.push_back(n);
                break;
            }
        std::vector<std::string> notes;
        const DWORD t0 = tick_ms();
        const Bytes out = write_original_save(view(file), e, &notes);
        std::printf("     %s: %zu Byte statt %zu, %lu ms\n", name, out.size(), file.size(),
                    static_cast<unsigned long>(tick_ms() - t0));
        check(notes.empty(), at + "alles geschrieben, nichts gemeldet");
        check(original_save_sums_valid(view(out)), at + "Kopfsummen stimmen");
        const OriginalSave s = read_original_save(view(out));
        check_full_edit(before, s, e, at);
        check_hero_copies(view(out), s, at);
        if (!e.maps.empty()) {
            bool map = false;
            for (const OriginalSectorMap& m : s.world.maps)
                if (m.id == e.maps[0].id) map = m.bits[3] == e.maps[0].bits[3] && m.entered;
            check(map, at + "Karte");
        }
        // Gepackte Abschnitte: neu gepackt, aber entpackt nur an den Stellen des Helden und der Quests anders.
        const Bytes o0 = section(view(file), 0xA0, 0xA0), n0 = section(view(out), 0xA0, 0xA0);
        const Diff d = diff(o0, n0);
        check(d.count > 0 && d.count < 60 && d.first >= before.hero.marker - 16 && d.last < before.hero.marker + 1229,
              at + "Objekte: nur der Strom des Helden weicht ab");
        const Diff q = diff(section(view(file), 0xA1, 0xA1), section(view(out), 0xA1, 0xA1));
        check(q.count > 0 && q.count <= 24, at + "Queststand: höchstens 24 Byte");
        // Alles Übrige (Behälter 0x8D, Engine, Welt der Sektoren bis auf die Karte, Blut, Regionen, Seiten, Partikel
        // 0xA2, Ansichten, Wetter, Statistik) steht unverändert da.
        const AmDirectory db = am_directory(view(file)), dout = am_directory(view(out));
        check(db.entries.size() == dout.entries.size(), at + "gleiche Abschnitte");
        for (const AmEntry& eb : db.entries) {
            if (eb.tag == 0xA0 || eb.tag == 0xA1 || eb.tag == 0x81 || eb.tag == 0x83 || eb.tag == 0x8B ||
                eb.tag == 0x93 || eb.tag == 0x95 || eb.tag == 0xC3)
                continue;
            const AmEntry* eo = dout.find(eb.tag);
            check(eo && eo->disk == eb.disk && eo->size == eb.size &&
                      std::memcmp(file.data() + eb.offset, out.data() + eo->offset, eb.disk) == 0,
                  at + "Abschnitt unverändert");
        }
        // Der Kopf ändert sich nur in Kalender, Uhr und Summen: Klasse, Feldzug, Schwierigkeit bleiben.
        check(std::memcmp(file.data(), out.data(), 0x48) == 0 &&
                  std::memcmp(file.data() + 0x7C, out.data() + 0x7C, 0x6C) == 0,
              at + "Kopf bis auf Kalender, Uhr und Summen gleich");
    }
    if (!seen) std::printf("     keine Teststände des Originals gefunden, nichts geprüft\n");
}

// Von der Sitzung bis in die Datei und zurück: ein Stand des Originals wird geladen, die Sitzung verändert, ihr Zustand
// in den Grundstand geschrieben (wie app/save_play), die Datei wieder gelesen und auf eine zweite Sitzung angewendet.
SACRED_TEST_DATA(original_save_export_session) {
    const std::string path = path_join(saves_dir(game_dir), "GAME00-hand.PAK");
    if (!file_exists(path)) {
        std::printf("     übersprungen, Spielstand fehlt: %s\n", path.c_str());
        return;
    }
    Vfs vfs(game_dir, "");
    const Bytes base = read_file(path);
    const OriginalSave save = read_original_save(view(base));
    game::SessionConfig cfg;
    cfg.hero.hero_class = save.info.hero_class;
    cfg.hero.name = save.info.summary.name;
    auto session = std::make_unique<game::GameSession>(vfs, cfg);
    session->load_all();
    std::vector<std::string> notes;
    std::string error;
    check(game::apply_original_save(*session, save, notes, &error), "Stand angewendet: " + error);

    // Spielen: Gold, Erfahrung, eine andere Stelle, eine Variable, Spielzeit.
    session->character().inventory().add_gold(500);
    session->character().add_experience(40);
    game::Hero hero = session->game().hero();
    hero.x += 1500;
    hero.y += 700;
    hero.dir_x = -1, hero.dir_y = 0;
    session->game().restore(hero, session->game().building_states());
    const std::string var = save.quests.variables.front().name;
    session->interpreter().set_var(var, 4711);
    session->restore_time(session->time() + 600.0);  // 600 s sind 240 Spielminuten

    const Image pic(128, 96, 0xFF224466u);  // jeder Kanal ein Vielfaches von 17: A4R4G4B4 gibt es genau zurück
    std::vector<std::string> wnotes;
    const OriginalSaveEdit edit = game::make_original_edit(*session, view(base), "Export", 1800000000, pic, &wnotes);
    // Erledigte Funktionen gibt es in keinem Teststand, die Questflags kommen mit, wenn die Tabellen passen.
    check(wnotes.empty() && edit.quest_flags.size() == save.quests.quests.size(),
          "Tabellen passen zum Skriptbaum: Questflags kommen mit");
    const Bytes out = write_original_save(view(base), edit, &wnotes);
    check(original_save_sums_valid(view(out)), "Kopfsummen");
    const OriginalSave back = read_original_save(view(out));
    const game::HeroCharacter& c = session->character();
    check(back.info.name == "Export" && back.info.picture.at(3, 3) == 0xFF224466u, "Name und Bild");
    check(back.hero.data.stats.gold == c.inventory().gold() && back.hero.data.stats.experience == c.experience() &&
              back.hero.data.stats.level == uint16_t(c.level()),
          "Gold, Erfahrung, Stufe");
    check_hero_copies(view(out), back, "export: ");
    check(back.hero.health == c.health() && back.hero.max_health == c.max_health(), "Leben");
    check(std::fabs(back.hero.x - hero.x) < 1 && std::fabs(back.hero.y - hero.y) < 1 && back.hero.floor == hero.floor,
          "Lage");
    check(back.hero.dir_x < -0.99, "Blickrichtung");
    const int minutes = (save.info.calendar.hour * 60 + save.info.calendar.minute + 240) % 1440;
    check(back.info.calendar.hour == minutes / 60 && back.info.calendar.minute == minutes % 60 &&
              back.info.calendar.year == save.info.calendar.year && back.info.calendar.day == save.info.calendar.day,
          "Uhr: Zeit des Stands plus 240 Spielminuten");
    bool var_ok = false;
    for (const auto& v : back.quests.variables)
        if (v.name == var) var_ok = v.value == 4711;
    check(var_ok, "Variable");
    check(back.quests.quests.size() == save.quests.quests.size() &&
              back.world.creatures.size() == save.world.creatures.size() &&
              back.hero.data.items.size() == save.hero.data.items.size(),
          "Quests, Kreaturen und Gegenstände des Grundstands bleiben");

    // Zweite Sitzung aus der geschriebenen Datei: derselbe Zustand.
    session.reset();  // nie zwei Sitzungen zugleich im Speicher
    auto second = std::make_unique<game::GameSession>(vfs, cfg);
    second->load_all();
    std::vector<std::string> n2;
    check(game::apply_original_save(*second, back, n2, &error), "geschriebener Stand angewendet: " + error);
    const game::HeroCharacter& c2 = second->character();
    check(c2.inventory().gold() == back.hero.data.stats.gold && c2.level() == back.hero.data.stats.level &&
              c2.experience() == back.hero.data.stats.experience,
          "zweite Sitzung: Gold, Stufe, Erfahrung");
    int32_t value = 0;
    check(second->interpreter().get_var(var, value) && value == 4711, "zweite Sitzung: Variable");
    check(std::fabs(second->game().hero().x - back.hero.x) < 1, "zweite Sitzung: Lage");
}
