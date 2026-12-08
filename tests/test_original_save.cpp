// Spielstände des Originals (gamedata/original_save.h, game/original_load.h). Ohne Spieldaten ein künstlicher
// Behälter im Aufbau des Originals; mit Daten die vom Original geschriebenen Stände unter <spiel>/../oracle/saves
// (oder SACRED_ORACLE/saves; nie eingecheckt, ohne sie übersprungen). Was in ihnen steht, ist an den Bildern der
// Läufe abgelesen (docs/module-savegame.md "Die Teststände").
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "core/file.h"
#include "game/hero_character.h"
#include "game/original_load.h"
#include "game/savegame.h"
#include "game/session.h"
#include "gamedata/am_container.h"
#include "gamedata/original_save.h"
#include "script/interpreter.h"
#include "script/script_tree.h"
#include "ui/frontend.h"

using namespace sacred;
using sacred::test::check;

namespace {

using Bytes = std::vector<uint8_t>;

void set16(Bytes& b, size_t at, uint16_t v) {
    std::memcpy(b.data() + at, &v, 2);
}
void set32(Bytes& b, size_t at, uint32_t v) {
    std::memcpy(b.data() + at, &v, 4);
}
void setf(Bytes& b, size_t at, float v) {
    std::memcpy(b.data() + at, &v, 4);
}
void add32(Bytes& b, uint32_t v) {
    b.resize(b.size() + 4);
    set32(b, b.size() - 4, v);
}
void append(Bytes& b, const Bytes& more) {
    b.insert(b.end(), more.begin(), more.end());
}

// Gepackter Abschnitt: Vorspann des Originals und ein zlib-Strom aus gespeicherten Blöcken.
Bytes packed(const Bytes& raw) {
    Bytes z = {0x78, 0x01};
    size_t at = 0;
    do {
        const size_t n = raw.size() - at < 0xFFFF ? raw.size() - at : 0xFFFF;
        z.push_back(at + n == raw.size() ? 1 : 0);
        z.push_back(uint8_t(n));
        z.push_back(uint8_t(n >> 8));
        z.push_back(uint8_t(~n));
        z.push_back(uint8_t(~n >> 8));
        z.insert(z.end(), raw.begin() + std::ptrdiff_t(at), raw.begin() + std::ptrdiff_t(at + n));
        at += n;
    } while (at < raw.size());
    uint32_t a = 1, b = 0;
    for (const uint8_t c : raw) a = (a + c) % 65521, b = (b + a) % 65521;
    const uint32_t adler = (b << 16) | a;
    for (int i = 3; i >= 0; --i) z.push_back(uint8_t(adler >> (8 * i)));
    Bytes out;
    add32(out, 0xBAADC0DEu);
    add32(out, uint32_t(z.size()));
    out.resize(32);
    append(out, z);
    return out;
}

struct Part {
    uint32_t tag;
    Bytes data;     // auf der Platte
    uint32_t size;  // im Verzeichnis
};

Bytes container(const std::vector<Part>& parts) {
    Bytes f(0x400, 0);
    std::memcpy(f.data(), "AMS\x1b", 4);
    set32(f, 4, 64);
    set32(f, 0x14, 1);  // Seraphim
    set32(f, 0x24, 2);  // Ancaria
    set32(f, 0x48, 1370);
    set32(f, 0x54, 9);
    set32(f, 0x58, 45);
    set32(f, 0x5C, 2026);
    set32(f, 0x60, 12);
    set32(f, 0x64, 6);
    set32(f, 0x6C, 21);
    set32(f, 0x70, 5);
    set32(f, 0x7C, 0xBAADF00Du);
    set32(f, 0x84, 1);  // Silber
    for (size_t i = 0; i < parts.size(); ++i) {
        set32(f, 0x100 + 12 * i, parts[i].tag);
        set32(f, 0x104 + 12 * i, uint32_t(f.size()));
        set32(f, 0x108 + 12 * i, parts[i].size);
        append(f, parts[i].data);
    }
    return f;
}

// Satz eines Gegenstands wie im Objektabschnitt: Kategorie, Marke, Objekt.
Bytes item_record(uint32_t id, uint32_t type) {
    Bytes obj(252 + 130, 0);
    set32(obj, 0, 0xFEEDF00Du);
    set32(obj, 10, id);
    set32(obj, 14, type);
    set32(obj, 51, 0x80001234u);
    set32(obj, 247, 0xBAADC0DEu);
    set32(obj, 252, type);
    Bytes r;
    add32(r, 5);
    add32(r, 0xBAADBEEFu);
    append(r, obj);
    add32(r, 0xDEADC0DEu);
    return r;
}

Bytes hero_record() {
    Bytes c(1400, 0);  // Kreaturstrom wie 0xC7: die Marke bei 16
    set32(c, 16, 0xFEEDF00Du);
    set32(c, 16 + 10, 1);                 // Objektkennung
    set32(c, 16 + 14, 1);                 // Typ Seraphim
    set32(c, 16 + 24, 3240 * 53 + 2000);  // x
    set32(c, 16 + 28, 2510 * 53 + 1500);  // y
    c[16 + 32] = 1;                       // Ebene
    setf(c, 16 + 79, 3.0f);               // Richtung
    setf(c, 16 + 83, -4.0f);
    set32(c, 263, 0xC0DEF00Du);
    set32(c, 435 + 4 * 13, 18);  // Waffe in der rechten Hand
    set32(c, 961, 0xDEADBEEFu);
    set32(c, 969, 130);    // höchstes Leben
    set32(c, 973, 77);     // Leben
    set32(c, 989, 1);      // Klasse
    set32(c, 993, 450);    // Erfahrung
    c[1009] = 2;           // verteilte Punkte auf Stärke
    c[1016] = 3;           // freie Attributpunkte
    set16(c, 1047, 2);     // Fertigkeitspunkte
    set16(c, 1049, 1);     // noch zu lernende Fertigkeiten
    set32(c, 1051, 1234);  // Gold
    set16(c, 1067, 2);     // Stufe
    Bytes r;
    add32(r, 3);
    add32(r, 0xBAADBEEFu);
    r.insert(r.end(), c.begin() + 16, c.end());
    add32(r, 0xDEADC0DEu);
    // Der Strom beginnt 16 Byte vor der Marke: Kopf des Abschnitts (Version, Zahl, leerer Platz, Kategorie, Marke).
    return r;
}

Bytes containers_part() {
    Bytes v;
    add32(v, 32);
    for (uint32_t k = 0; k < 32; ++k) {
        add32(v, 0xDEADC0DEu);
        Bytes c(4444, 0);
        set16(c, 0, uint16_t(k));
        set16(c, 8, 20);
        set16(c, 10, 8);
        if (k == 1) {  // ein Trank an (6, 3)
            const size_t cell = 12 + 0x400 + 12 * (3 * 20 + 6);
            set32(c, cell, 19);
            c[cell + 5] = c[cell + 6] = 1;
            set32(c, cell + 8, 5171);
        }
        append(v, c);
    }
    return v;
}

Bytes quest_part() {
    Bytes q;
    add32(q, 0xFEEDF00Du);
    add32(q, 0x12341234u);
    add32(q, 1), add32(q, 0xFFFFFFFFu), add32(q, 8);
    add32(q, 0x12341234u);
    add32(q, 2);  // zwei Funktionen, die zweite erledigt
    Bytes f(2 * 84, 0);
    std::memcpy(f.data() + 84, "einmal", 6);
    set32(f, 84 + 80, 1);
    append(q, f);
    add32(q, 0x12341234u);
    add32(q, 1);
    Bytes quest(292, 0);
    set32(quest, 0, 42);
    set32(quest, 0x120, 5);
    append(q, quest);
    add32(q, 0x12341234u);
    add32(q, 0);  // keine Regionen
    add32(q, 0x12341234u);
    q.resize(q.size() + 0x2000);
    add32(q, 0);
    q.resize(q.size() + 0xA00);
    for (int i = 0; i < 5; ++i) add32(q, 0);
    add32(q, 0x12341234u);
    add32(q, 0);
    add32(q, 1);
    Bytes var(36, 0);
    std::memcpy(var.data(), "zaehler", 7);
    set32(var, 32, 7);
    append(q, var);
    return q;
}

// Satz eines Objekts in der Welt: ein Gegenstandssatz mit anderer Kategorie, Flags, Lage und Auslöser.
Bytes world_record(uint32_t id, uint32_t type, uint32_t category, uint32_t flags, uint32_t trigger) {
    Bytes r = item_record(id, type);
    set32(r, 0, category);
    set32(r, 8 + 18, flags);
    set32(r, 8 + 24, 3225 * 54);
    set32(r, 8 + 28, 2522 * 54);
    set32(r, 8 + 45, trigger);
    return r;
}

Bytes creature_record(uint32_t id, int32_t health) {
    Bytes c(1400, 0);
    set32(c, 16, 0xFEEDF00Du);
    set32(c, 16 + 10, id);
    set32(c, 16 + 14, 313);
    set32(c, 16 + 24, 3250 * 54);
    set32(c, 16 + 28, 2515 * 54);
    set32(c, 263, 0xC0DEF00Du);
    set32(c, 511, 14);  // Seite
    set32(c, 515, 1);   // Flagwort
    set32(c, 961, 0xDEADBEEFu);
    set32(c, 973, uint32_t(health));
    Bytes r;
    add32(r, 3);
    add32(r, 0xBAADBEEFu);
    r.insert(r.end(), c.begin() + 16, c.end());
    add32(r, 0xDEADC0DEu);
    return r;
}

// Abschnitt 0x81: zwei Auslöser (der zweite offen) und drei Sektoren, der mittlere mit behaltenen Kreaturen.
Bytes sectors_part() {
    Bytes v;
    add32(v, 0xFACEDEADu);
    v.resize(v.size() + 256);
    add32(v, 2);
    for (uint32_t i = 0; i < 2; ++i) {
        Bytes t(20, 0);
        set32(t, 0, 0xDEAFFEEDu);
        set16(t, 10, uint16_t(i));
        append(v, t);
    }
    add32(v, 0xDEADC0DEu);
    add32(v, 4);  // Platz 0 fehlt, Sätze der Sektoren 1 bis 3
    for (const uint32_t flags : {0x18c00u, 0x18400u, 0u}) {
        Bytes s(140, 0);
        set32(s, 0, flags);
        set32(s, 136, flags == 0x18c00u ? 1 : 0);
        append(v, s);
        if (flags == 0x18c00u) v.resize(v.size() + 76);
        if (flags == 0x18400u) {
            add32(v, 0x01234321u), add32(v, 100), add32(v, 2);
            v.resize(v.size() + 2 * 48);
        }
    }
    add32(v, 8);  // der nächste Teil
    return v;
}

// Hinter den Variablen des Queststands: leere Tabellen und ein Eintrag im Questbuch.
Bytes book_part() {
    Bytes v;
    for (int i = 0; i < 3; ++i) add32(v, 0);
    add32(v, 0x12341234u);
    v.resize(v.size() + 0x80);
    add32(v, 0);
    add32(v, 1);
    Bytes e(368, 0);
    set32(e, 0, 3), set32(e, 4, 100), set32(e, 8, 42), set32(e, 12, 3201);
    set32(e, 20, 3201), set32(e, 24, 2473), set32(e, 28, 1200);
    set32(e, 32, 0x80000011u), set32(e, 36, 0x80000022u);
    set32(e, 0x168, 2);  // Kapitel
    append(v, e);
    return v;
}

Bytes synthetic_save() {
    Bytes name(64, 0);
    std::memcpy(name.data(), "Pr\xfc\x66ung", 7);  // Windows-1252
    Bytes engine(14, 0);
    set32(engine, 10, 1);
    Bytes cursor(32, 0);
    set32(cursor, 0, 1);
    set32(cursor, 8, 20);
    Bytes picture(0x8004, 0);
    set16(picture, 0, 0xFF00);  // erstes Pixel rot
    Bytes summary(556, 0);
    set32(summary, 0, 2);
    set32(summary, 4, 1);
    set16(summary, 8, 'S');
    Bytes objects;
    add32(objects, 0x80);
    add32(objects, 30);
    add32(objects, 0);  // Platz 0 leer
    append(objects, hero_record());
    append(objects, item_record(18, 7901));
    append(objects, item_record(19, 5171));
    append(objects, item_record(20, 5171));
    append(objects, world_record(21, 5201, 4, 0x4001, 1));  // geleerte Truhe
    append(objects, world_record(22, 2149, 25, 0, 0));      // liegende Flügel
    append(objects, world_record(23, 5171, 9, 0x202, 0));   // getragener Trank
    append(objects, world_record(24, 5672, 10, 0, 1));      // Tür
    append(objects, world_record(25, 5171, 9, 0x10, 0));    // zerstört
    append(objects, creature_record(26, 50));
    Bytes quests = quest_part();
    append(quests, book_part());
    return container({{0x83, name, 64},
                      {0x80, engine, 64},
                      {0x81, sectors_part(), 0},
                      {0x8D, containers_part(), 0},
                      {0x98, cursor, 32},
                      {0xA0, packed(objects), uint32_t(objects.size())},
                      {0xA1, packed(quests), uint32_t(quests.size())},
                      {0x93, picture, 0x6000},
                      {0xC3, summary, 556}});
}

ByteView view(const Bytes& b) {
    return ByteView(b.data(), b.size());
}

std::string saves_dir(const std::string& game_dir) {
    const char* env = std::getenv("SACRED_ORACLE");
    return path_join(env && *env ? std::string(env) : path_join(game_dir, "../oracle"), "saves");
}

bool near(double a, double b) {
    return std::fabs(a - b) < 0.002;
}

uint32_t cell_type(const OriginalHero& h, int x, int y) {
    for (const BackpackCell& c : h.data.backpack.cells)
        if (int(c.index) == y * h.data.backpack.width() + x) return c.type;
    return 0;
}

uint32_t worn_type(const OriginalHero& h, int slot) {
    for (const HeroItem& i : h.data.items)
        if (i.object_id == h.data.stats.equipment[slot]) return i.type;
    return 0;
}

struct Expected {
    const char* file;
    const char* name;
    int cell_x, cell_y;
    double dir_x, dir_y;
    int minute;      // Spielkalender 08:mm
    uint32_t wings;  // Typ in Platz 17
    uint32_t held;   // Typ am Mauszeiger
    int potion_x;    // Spalte des verschobenen Tranks in Zeile 3, 0: nicht verschoben
};

const Expected kExpected[] = {
    {"GAME01.PAK", "Chapel Test", 3236, 2511, 0.7071, 0.7071, 30, 0, 0, 0},
    {"GAME01-szenario.PAK", "Chapel Test", 3236, 2511, 0.7071, 0.7071, 18, 0, 0, 0},
    {"GAME00-hand.PAK", "QUICKSAVE", 3233, 2511, -0.7071, -0.7071, -1, 2149, 5171, 0},
    {"GAME00-gelaufen.PAK", "QUICKSAVE", 3240, 2510, 0.8321, -0.5547, -1, 2149, 0, 6},
};

}  // namespace

SACRED_TEST(original_save_synthetic) {
    const Bytes file = synthetic_save();
    const OriginalSave s = read_original_save(view(file));
    check(s.info.name == "Pr\xc3\xbc\x66ung", "Name aus Windows-1252");
    check(s.info.hero_class == 1 && !s.info.underworld && s.info.difficulty == 1, "Klasse, Feldzug, Schwierigkeit");
    check(s.info.written.year == 2026 && s.info.written.day == 6 && s.info.written.hour == 21 &&
              s.info.written.minute == 5,
          "Datum des Rechners");
    check(s.info.calendar.year == 1370 && s.info.calendar.hour == 9 && s.info.calendar.minute == 45, "Spielkalender");
    check(s.info.picture.width == 128 && s.info.picture.at(0, 0) == 0xFFFF0000u, "Bild aus A4R4G4B4");
    const OriginalHero& h = s.hero;
    check(h.object_id == 1 && h.floor == 1 && near(h.dir_x, 0.6) && near(h.dir_y, -0.8), "Lage und Richtung");
    check(h.health == 77 && h.max_health == 130, "Leben");
    check(h.data.stats.level == 2 && h.data.stats.experience == 450 && h.data.stats.gold == 1234 &&
              h.data.stats.skill_points == 2,
          "Werte");
    check(
        h.data.stats.attribute_spent[0] == 2 && h.data.stats.attribute_points == 3 && h.data.stats.skills_to_learn == 1,
        "verteilte und freie Punkte, offene Wahl");
    check(worn_type(h, 13) == 7901 && cell_type(h, 6, 3) == 5171, "Ausrüstung und Rucksack");
    check(h.held == 20 && h.data.items.size() == 3, "Gegenstand am Zeiger, nur die Items des Helden");
    check(s.quests.valid && s.quests.function_count == 2 && s.quests.done.size() == 1 &&
              s.quests.done[0].name == "einmal",
          "erledigte Funktion");
    check(s.quests.quests.size() == 1 && s.quests.quests[0].id == 42 && s.quests.quests[0].flags == 5, "Questflags");
    check(s.quests.variables.size() == 1 && s.quests.variables[0].name == "zaehler" && s.quests.variables[0].value == 7,
          "Variable");
    check(read_original_save_info(view(file)).name == s.info.name, "Kopf allein");
    const OriginalWorld& w = s.world;
    check(w.valid && w.containers.size() == 1 && w.containers[0].type == 5201 &&
              (w.containers[0].flags & kOriginalContainerEmptied) && w.containers[0].trigger == 1,
          "geleerte Truhe");
    check(w.ground.size() == 1 && w.ground[0].item.type == 2149 && w.ground[0].item.name_key == 0x80001234u,
          "nur die Flügel liegen");
    check(w.doors.size() == 1 && w.trigger_states.size() == 2 && w.trigger_states[1] == 1, "Tür und Auslöser");
    check(
        w.creatures.size() == 1 && w.creatures[0].health == 50 && w.creatures[0].side == 14 && w.creatures[0].mode == 1,
        "Kreatur ohne den Helden");
    check(w.init_sectors.size() == 2 && w.active_sectors.size() == 1 && w.active_sectors[0] == 1, "Sektoren");
    check(s.quests.book_valid && s.quests.book.size() == 1 && s.quests.book[0].quest == 42 &&
              s.quests.book[0].state == 100 && !s.quests.book[0].on_object && s.quests.book[0].x == 3201 &&
              s.quests.book[0].title == 0x11 && s.quests.book[0].lines.size() == 1 && s.quests.book[0].chapter == 2,
          "Questbuch");
}

SACRED_TEST(original_save_rejects_damage) {
    const Bytes good = synthetic_save();
    auto tries = [](const Bytes& b) {
        try {
            read_original_save(view(b));
            return true;
        } catch (const std::exception&) {
            return false;
        }
    };
    check(!tries(Bytes()), "leere Datei");
    check(!tries(Bytes(5000, 0xAB)), "Müll");
    Bytes b = good;
    b[3] = 26;
    check(!tries(b), "andere Version");
    // Abgeschnitten an vielen Stellen: Fehler oder Teilstand, nie ein Absturz.
    for (size_t n = 0; n < good.size(); n += n < 0x500 ? 1 : 251)
        tries(Bytes(good.begin(), good.begin() + std::ptrdiff_t(n)));
    // Verfälschte Längen im Verzeichnis.
    for (size_t slot = 0; slot < 9; ++slot)
        for (const uint32_t v : {0u, 1u, 0x3FFu, 0x7FFFFFFFu, 0xFFFFFFFFu}) {
            Bytes c = good;
            set32(c, 0x104 + 12 * slot, v);
            tries(c);
            c = good;
            set32(c, 0x108 + 12 * slot, v);
            tries(c);
        }
    // Gepackter Abschnitt mit Größe 0 im Verzeichnis: abgelehnt, bevor irgendetwas entpackt wird.
    const Bytes bomb = container({{0xA0, packed(Bytes(200000, 0)), 0}});
    bool refused = false;
    try {
        am_unpack(view(bomb), am_directory(view(bomb)).entries.at(0));
    } catch (const std::exception& e) {
        refused = std::string(e.what()).find("Größe") != std::string::npos;
    }
    check(refused, "gepackter Abschnitt ohne Größe");
    // Zu kleine Größe: der Entpacker bricht an der Grenze ab.
    const Bytes small = container({{0xA0, packed(Bytes(200000, 0)), 16}});
    refused = false;
    try {
        am_unpack(view(small), am_directory(view(small)).entries.at(0));
    } catch (const std::exception&) {
        refused = true;
    }
    check(refused, "mehr Ausgabe als im Verzeichnis");
    // Gekippte Worte quer durch die Datei.
    for (size_t at = 4; at + 4 <= good.size(); at += 97) {
        Bytes c = good;
        set32(c, at, 0xFFFFFFFFu);
        tries(c);
    }
    check(tries(good), "der heile Stand liest danach noch");
    // Queststand: abgeschnitten gilt als nicht verstanden.
    const Bytes q = quest_part();
    int accepted = 0;
    for (size_t n = 0; n + 1 < q.size(); n += 13) accepted += read_original_quest_state(ByteView(q.data(), n)).valid;
    check(accepted == 0, "abgeschnittener Queststand");
}

SACRED_TEST(original_save_rows_are_read_only) {
    FontCache cache;
    FrontendData data;
    Frontend fe(Look::Underworld, cache, data);
    auto press = [&](const RectF& v) {
        UiInput in;
        in.mouse_x = v.x + v.w / 2;
        in.mouse_y = v.y + v.h / 2;
        in.dt = 0.02;
        fe.frame(nullptr, 1024, 768, in);
        in.mouse_down = in.mouse_pressed = true;
        fe.frame(nullptr, 1024, 768, in);
        in.mouse_down = in.mouse_pressed = false;
        in.mouse_released = true;
        fe.frame(nullptr, 1024, 768, in);
    };
    fe.open_saves(true);
    SaveInfo original;
    original.slot = 1001;
    original.name = "Chapel Test";
    original.read_only = true;
    fe.set_saves({original});
    fe.take_events();
    press(RectF{820, 416, 92, 32});  // Löschen
    check(fe.take_events().empty() && fe.screen() == Screen::Saves, "Stand des Originals: Löschen ohne Wirkung");
    press(Frontend::saves_save_rect());
    bool saved = false;
    for (const FrontendEvent& e : fe.take_events())
        saved = saved || (e.kind == FrontendEvent::Kind::SaveGame && e.id == uint32_t(-1));
    check(saved, "Speichern auf seiner Zeile: erster freier Platz, ohne Frage nach dem Überschreiben");
}

SACRED_TEST_DATA(original_save_files) {
    const std::string dir = saves_dir(game_dir);
    int seen = 0;
    for (const Expected& e : kExpected) {
        const std::string path = path_join(dir, e.file);
        if (!file_exists(path)) {
            std::printf("     übersprungen, Spielstand fehlt: %s\n", path.c_str());
            continue;
        }
        ++seen;
        const Bytes file = read_file(path);
        const OriginalSave s = read_original_save(view(file));
        for (const std::string& n : s.notes) std::printf("     %s: %s\n", e.file, n.c_str());
        const std::string at = std::string(e.file) + ": ";
        check(s.info.name == e.name, at + "Name " + s.info.name);
        check(s.info.hero_class == 1 && !s.info.underworld && s.info.difficulty == 0, at + "Seraphim, Ancaria, Bronze");
        check(s.info.summary.name == "Seraphim" && s.info.summary.level == 1, at + "Übersicht");
        check(!s.info.picture.empty() && s.info.written.year == 2026 && s.info.calendar.year == 1370, at + "Kopf");
        if (e.minute >= 0) check(s.info.calendar.hour == 8 && s.info.calendar.minute == e.minute, at + "Spielkalender");
        const OriginalHero& h = s.hero;
        check(int(h.x / 53.66563) == e.cell_x && int(h.y / 53.66563) == e.cell_y && h.floor == 1, at + "Lage");
        check(near(h.dir_x, e.dir_x) && near(h.dir_y, e.dir_y), at + "Richtung");
        check(h.health == 119 && h.max_health == 119, at + "Leben");
        check(h.data.stats.level == 1 && h.data.stats.experience == 0 && h.data.stats.gold == 0, at + "Werte");
        check(worn_type(h, 13) == 7901 && worn_type(h, 17) == e.wings, at + "Ausrüstung");
        check(cell_type(h, 0, 3) == 5633 && cell_type(h, 0, 1) == 5171, at + "Rucksack");
        check(cell_type(h, 6, 3) == (e.potion_x ? 5171u : 0u), at + "verschobener Trank");
        uint32_t held = 0;
        for (const HeroItem& i : h.data.items)
            if (i.object_id == h.held) held = i.type;
        check(held == e.held, at + "am Zeiger");
        check(s.quests.valid && s.quests.quests.size() == 602 && s.quests.function_count == 23494, at + "Queststand");
    }
    std::printf("     %d Spielstände des Originals gelesen\n", seen);
}

SACRED_TEST_DATA(original_save_into_session) {
    const std::string path = path_join(saves_dir(game_dir), "GAME00-gelaufen.PAK");
    const std::string hand = path_join(saves_dir(game_dir), "GAME00-hand.PAK");
    if (!file_exists(path) || !file_exists(hand)) {
        std::printf("     übersprungen, Spielstände fehlen: %s\n", path.c_str());
        return;
    }
    Vfs vfs(game_dir, "");
    for (const std::string& p : {path, hand}) {
        const Bytes file = read_file(p);
        const OriginalSave save = read_original_save(view(file));
        game::SessionConfig cfg;
        cfg.hero.hero_class = save.info.hero_class;
        cfg.hero.name = save.info.summary.name;
        auto session = std::make_unique<game::GameSession>(vfs, cfg);
        session->load_all();

        // Gegenprobe: die frische Sitzung der Engine und das Original kommen fast auf denselben Stand. Beim Lauf des
        // Originals wurde das Tutorial übersprungen und Pools sind gewürfelt, daher wenige Unterschiede.
        size_t differ = 0;
        const auto& quests = session->tree().vectoren().quests;
        for (size_t i = 0; i < quests.size() && i < save.quests.quests.size(); ++i)
            if (session->interpreter().quest_flags(int32_t(quests[i].id)) != save.quests.quests[i].flags) ++differ;
        size_t same_vars = 0, other_vars = 0, new_vars = 0;
        for (const auto& v : save.quests.variables) {
            int32_t value = 0;
            if (!session->interpreter().get_var(v.name, value))
                ++new_vars;
            else if (value == v.value)
                ++same_vars;
            else
                ++other_vars;
        }
        std::printf(
            "     frische Sitzung gegen Stand: %zu Questflags anders; Variablen %zu gleich, %zu anders, %zu neu\n",
            differ, same_vars, other_vars, new_vars);
        check(save.quests.variables.size() > 600 && other_vars < 10 && new_vars == 0 && differ < 10,
              "Variablen und Questflags wie in der frischen Sitzung");

        std::vector<std::string> notes;
        std::string error;
        check(game::apply_original_save(*session, save, notes, &error), "angewendet: " + error);
        for (const std::string& n : notes) std::printf("     %s\n", n.c_str());
        const game::HeroCharacter& c = session->character();
        const game::Hero& h = session->game().hero();
        const bool walked = p == path;
        check(h.cell_x() == (walked ? 3240 : 3233) && h.cell_y() == (walked ? 2510 : 2511) && h.floor == 1, "Lage");
        check(near(h.x, save.hero.x) && near(h.dir_x, save.hero.dir_x) && near(h.dir_y, save.hero.dir_y),
              "Punkt und Richtung");
        check(c.level() == 1 && c.experience() == 0 && c.health() == 119 && c.max_health() == 119, "Werte");
        check(c.inventory().gold() == 0, "Gold des Stands, nicht das der Vorlage");
        check(c.sheet().skills.size() == 2 && c.arts().size() == 1 && c.arts()[0].id == 1071, "Fertigkeiten, Künste");
        const game::InventoryItem* wings = c.inventory().item(c.inventory().equipped(17));
        const game::InventoryItem* weapon = c.inventory().item(c.inventory().equipped(13));
        check(wings && wings->type == 2149 && wings->name_key == 0x9797AEA0u, "Flügel mit Namen");
        check(weapon && weapon->type == 7901, "Waffe");
        const game::InventoryItem* moved = c.inventory().item(c.inventory().at_cell(6, 3));
        const game::InventoryItem* held = c.inventory().held_item();
        if (walked)
            check(moved && moved->type == 5171 && !held, "Trank an (6, 3)");
        else
            check(!moved && held && held->type == 5171, "Trank am Zeiger");
        check(session->interpreter().quest_flags(1) == 5, "erste Quest läuft");

        // Danach im eigenen Format speichern.
        const Bytes own = game::save_session(*session, {});
        check(game::verify_save(view(own)).empty(), "eigener Spielstand heil");
    }
}
