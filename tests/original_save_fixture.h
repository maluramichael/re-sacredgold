#pragma once
// Künstlicher Spielstand im Aufbau des Originals (Container AMS, Version 27) für die Tests von gamedata/original_save.h
// und gamedata/original_save_write.h: ein Held, drei Gegenstände, eine Truhe, eine Tür, eine Kreatur, zwei Auslöser,
// drei Sektoren und ein kleiner Queststand. Braucht keine Spieldaten.
#include <cstdint>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "core/bytes.h"

namespace sacred::test::fixture {

using Bytes = std::vector<uint8_t>;

inline void set16(Bytes& b, size_t at, uint16_t v) {
    std::memcpy(b.data() + at, &v, 2);
}
inline void set32(Bytes& b, size_t at, uint32_t v) {
    std::memcpy(b.data() + at, &v, 4);
}
inline void setf(Bytes& b, size_t at, float v) {
    std::memcpy(b.data() + at, &v, 4);
}
inline void add32(Bytes& b, uint32_t v) {
    b.resize(b.size() + 4);
    set32(b, b.size() - 4, v);
}
inline void append(Bytes& b, const Bytes& more) {
    b.insert(b.end(), more.begin(), more.end());
}

// Gepackter Abschnitt: Vorspann des Originals und ein zlib-Strom aus gespeicherten Blöcken.
inline Bytes packed(const Bytes& raw) {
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

inline Bytes container(const std::vector<Part>& parts) {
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
inline Bytes item_record(uint32_t id, uint32_t type) {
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

inline Bytes hero_record() {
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
    set16(c, 1229, 4);     // four empty combos behind the arts (none here)
    for (size_t k = 0; k < 4; ++k) {
        set16(c, 1231 + 38 * k, uint16_t(0x200 + k));
        setf(c, 1231 + 38 * k + 26, 1.0f);
        setf(c, 1231 + 38 * k + 30, 1.0f);
    }
    Bytes r;
    add32(r, 3);
    add32(r, 0xBAADBEEFu);
    r.insert(r.end(), c.begin() + 16, c.end());
    add32(r, 0xDEADC0DEu);
    // Der Strom beginnt 16 Byte vor der Marke: Kopf des Abschnitts (Version, Zahl, leerer Platz, Kategorie, Marke).
    return r;
}

using QuestItems = std::vector<std::pair<uint32_t, uint32_t>>;  // type and name key

// With quest items the hero's container 1 is longer and moves the ones behind it (0x5DDA30).
inline Bytes containers_part(const QuestItems& quest_items = {}) {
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
            set32(c, 4436, uint32_t(quest_items.size()));
            c.resize(4440);
            for (const auto& [type, key] : quest_items) add32(c, type), add32(c, key);
            add32(c, 0);  // no scrolls
        }
        append(v, c);
    }
    return v;
}

inline Bytes quest_part() {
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
inline Bytes world_record(uint32_t id, uint32_t type, uint32_t category, uint32_t flags, uint32_t trigger) {
    Bytes r = item_record(id, type);
    set32(r, 0, category);
    set32(r, 8 + 18, flags);
    set32(r, 8 + 24, 3225 * 54);
    set32(r, 8 + 28, 2522 * 54);
    set32(r, 8 + 45, trigger);
    return r;
}

inline Bytes creature_record(uint32_t id, int32_t health) {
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
inline Bytes sectors_part() {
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
inline Bytes book_part() {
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

// Behind the quest book: the second copy of the hero's experience, gold and level, as in hero_record().
inline Bytes hero_check_part() {
    constexpr uint32_t kKey = 0xEFEFEFEFu;
    Bytes v(40, 0);  // stands for the tables the reader does not walk
    for (const uint32_t word : {0u, 450u, 1234u, 2u}) add32(v, word ^ kKey);
    for (int i = 0; i < 512; ++i) add32(v, 2u ^ kKey);
    add32(v, 0xD00FD00Fu);
    v.resize(v.size() + 100);
    return v;
}

inline Bytes synthetic_save(const QuestItems& quest_items = {}) {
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
    append(quests, hero_check_part());
    return container({{0x83, name, 64},
                      {0x80, engine, 64},
                      {0x81, sectors_part(), 0},
                      {0x8D, containers_part(quest_items), 0},
                      {0x98, cursor, 32},
                      {0xA0, packed(objects), uint32_t(objects.size())},
                      {0xA1, packed(quests), uint32_t(quests.size())},
                      {0x93, picture, 0x6000},
                      {0xC3, summary, 556}});
}

inline ByteView view(const Bytes& b) {
    return ByteView(b.data(), b.size());
}

}  // namespace sacred::test::fixture
