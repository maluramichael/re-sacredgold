// Spieldaten-Tabellen und Texte gegen die echten Dateien (GOG 2.28), Meilenstein 5.
// Erwartete Zahlen aus OpenSacred docs/02-data-formats.md (§6, §8, §9, §10.1) und openheilig formats/*.md,
// hier am Datensatz nachgeprüft; was nur hier gezählt wurde, steht in docs/module-gamedata.md als "belegt".
// Texte des Spiels stehen nicht im Quelltext (nur Kennungen, Zählungen und Namen); die Übersicht druckt
// Beispiele zur Laufzeit.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <set>
#include <string>

#include "assets/vfs.h"
#include "check.h"
#include "core/file.h"
#include "gamedata/gamedata.h"

using namespace sacred;
using sacred::test::check;

namespace {

bool near(float a, float b, float eps = 1e-5f) { return std::fabs(a - b) <= eps; }

std::string num(size_t v) { return std::to_string(v); }

// Alle Tabellen einmal laden (jeder Fall nutzt dieselben Daten).
const GameData& data(const std::string& game_dir) {
    static std::unique_ptr<GameData> g;
    static std::string loaded_from;
    if (!g || loaded_from != game_dir) {
        const auto t0 = std::chrono::steady_clock::now();
        Vfs vfs(game_dir, "");
        g = std::make_unique<GameData>(GameData::load(vfs));
        loaded_from = game_dir;
        std::printf("     alle Tabellen geladen in %.2f s\n",
                    std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
    }
    return *g;
}

bool same_values(const ItemValues& a, const ItemValues& b) {
    if (a.type != b.type || a.flags != b.flags || a.price != b.price || a.level != b.level ||
        a.required_level != b.required_level || a.attack != b.attack || a.defense != b.defense)
        return false;
    for (int i = 0; i < 4; ++i)
        if (a.damage_min[i] != b.damage_min[i] || a.damage_max[i] != b.damage_max[i] || a.resist[i] != b.resist[i])
            return false;
    for (int i = 0; i < 8; ++i)
        if (a.bonus_condition[i] != b.bonus_condition[i] || a.bonus_effect[i] != b.bonus_effect[i] ||
            a.bonus_value[i] != b.bonus_value[i] || a.sockets[i] != b.sockets[i])
            return false;
    return true;
}

}  // namespace

// ----- ohne Spieldaten ----------------------------------------------------------------------------------

SACRED_TEST(gamedata_hash) {
    // Paare aus den Quellen: OpenSacred §8 ("res:1" -> 49, "res:1024" -> 71.320.567, Kreaturtyp 37 -> 5818),
    // openheilig global-res.md ("EWT_Schwert" == "ewt_schwert" == 444.989.805).
    check(sacred_hash("1") == 49, "Hash \"1\" = 49");
    check(sacred_hash("1024") == 71320567, "Hash \"1024\" = 71.320.567 (Überlauf ab dem 5. Zeichen)");
    check(sacred_hash("37") == 5818 && sacred_hash_number(37) == 5818, "Hash \"37\" = 5818");
    check(sacred_hash("EWT_Schwert") == 444989805 && sacred_hash("ewt_schwert") == 444989805,
          "Hash EWT_Schwert = 444.989.805, Groß/Klein egal");
    check(sacred_hash("") == 0, "Hash des leeren Namens = 0");
    // Ohne 32-Bit-Überlauf käme für lange Namen etwas anderes heraus (openheilig "How this was got wrong").
    uint64_t wide = 0;
    for (char c : std::string("INVENTAR_RES_PHYSICAL")) wide = (wide * 113 + uint8_t(c)) % 999999991;
    check(sacred_hash("INVENTAR_RES_PHYSICAL") != uint32_t(wide & 0x7fffffff),
          "64-Bit-Rechnung ohne Überlauf weicht bei langen Namen ab");

    // UTF-16LE nach UTF-8: ASCII, Umlaut, Ersatzpaar, ungepaartes Ersatzzeichen.
    const uint8_t s1[] = {'A', 0, 0xFC, 0, 0x3D, 0xD8, 0x00, 0xDE, 0x00, 0xD8, 'B', 0};
    size_t bad = 0;
    const std::string u = utf16le_to_utf8(s1, sizeof(s1), &bad);
    check(u == "A\xC3\xBC\xF0\x9F\x98\x80\xEF\xBF\xBD" "B" && bad == 1, "UTF-16LE nach UTF-8 mit Ersatzpaar");
}

// ----- global.res ---------------------------------------------------------------------------------------

SACRED_TEST_DATA(gamedata_texts) {
    const TextTable& t = data(game_dir).texts;
    check(t.size() == 23123, "global.res: " + num(t.size()) + " Texte (OpenSacred §8: 23.123)");
    const TextEntry& first = t.entries().front();
    check(first.offset + 4 == 4 + t.size() * 16, "erster Text beginnt direkt hinter dem Verzeichnis");
    size_t flagged = 0, bad = 0, chars = 0, non_ascii = 0, contiguous = 0;
    uint32_t expect = first.offset;
    for (const TextEntry& e : t.entries()) {
        flagged += e.flags ? 1 : 0;
        contiguous += e.offset == expect ? 1 : 0;
        expect = e.offset + e.length;
        size_t b = 0;
        ByteView raw = t.utf16(e);
        const std::string s = utf16le_to_utf8(raw.data, raw.size, &b);
        bad += b;
        chars += e.length / 2;
        for (char c : s)
            if (static_cast<unsigned char>(c) >= 0x80) {
                ++non_ascii;
                break;
            }
    }
    check(flagged == 4, "4 Einträge mit flags != 0");
    check(contiguous == t.size(), "Texte lückenlos in Verzeichnisreihenfolge");
    check(bad == 0, "alle Texte ohne ungepaarte Ersatzzeichen");
    std::printf("     %zu UTF-16-Zeichen, %zu Texte mit Nicht-ASCII-Zeichen\n", chars, non_ascii);

    // Zugriff nach Name und Zahl.
    check(t.text_by_number(1) == "Seraphim", "Text 1 (Kennung 49) ist der Klassenname Seraphim");
    check(t.contains(sacred_hash("EWT_Schwert")) && t.text_by_name("EWT_Schwert") == t.text_by_name("ewt_schwert"),
          "EWT_Schwert nach Name abrufbar, Groß/Klein egal");
    check(t.contains(sacred_hash("UI_QUICKSAVE")) && t.contains(sacred_hash("INVENTAR_RES_PHYSICAL")),
          "symbolische Namen UI_QUICKSAVE und INVENTAR_RES_PHYSICAL vorhanden (openheilig)");
    // openheilig: 9400..9432 ist die Fertigkeitsliste, 1078..1081 die vier Schadensarten.
    size_t skills = 0;
    for (uint32_t n = 9400; n <= 9432; ++n) skills += t.contains(sacred_hash_number(n)) ? 1 : 0;
    check(skills == 33, "Fertigkeitsnamen 9400..9432 vorhanden (" + num(skills) + " von 33)");
    size_t numeric = 0;
    for (uint32_t n = 0; n < 100000; ++n) numeric += t.contains(sacred_hash_number(n)) ? 1 : 0;
    std::printf("     %zu Texte mit Kennung einer Zahl 0..99999\n", numeric);
    check(!t.contains(sacred_hash("GIBT_ES_NICHT_12345")) && t.text_by_name("GIBT_ES_NICHT_12345").empty(),
          "unbekannter Name liefert keinen Text");
}

// ----- Items.pak ----------------------------------------------------------------------------------------

SACRED_TEST_DATA(gamedata_items) {
    const std::string pak = path_join(game_dir, "PAK\\Items.pak");
    ItemTable base = ItemTable::load(pak);
    check(base.size() == 32768 && base.used_count() == 17408,
          "Items.pak: " + num(base.size()) + " Plätze, " + num(base.used_count()) + " belegt (OpenSacred §6.1: 17.408)");
    std::map<int, size_t> kinds;
    for (const ItemType& t : base.types())
        if (t.used) ++kinds[t.kind()];
    // OpenSacred §6.1: 9.010 x 9, 4.533 x 25, 2.485 x 2, 737 x 13, 543 x 34, 38 x 12, 11 x 29, 8 x 8, 5 x 6, 2 x 1, 36 x 0.
    check(kinds[9] == 9010 && kinds[25] == 4533 && kinds[2] == 2485 && kinds[13] == 737 && kinds[34] == 543 &&
              kinds[12] == 38 && kinds[29] == 11 && kinds[8] == 8 && kinds[6] == 5 && kinds[1] == 2 && kinds[0] == 36,
          "Arten wie OpenSacred §6.1 gezählt");
    check(base[1].name() == "SERAPHIM.GRN" && base[1].category() == 3 && base[1].resource_id() == 1,
          "Typ 1 ist SERAPHIM.GRN, Kategorie 3");
    check(base[9].name() == "Daemonia.grn", "Typ 9 ist Daemonia.grn");
    check(base[1724].name() == "SWORD_BASTARD.GRN" && base[1724].category() == 5 && base[1724].sound_profile() == 500,
          "Typ 1724 SWORD_BASTARD.GRN, Kategorie 5 (Waffe), Tonprofil 500");
    check(base[5171].name() == "potion_small.grn" && base[5171].category() == 9 && base[5171].sound_profile() == 600,
          "Typ 5171 potion_small.grn, Kategorie 9 (Trank), Tonprofil 600");
    check(!base[3999].used && !base[7901].used, "Plätze 3999 und 7901 sind in Items.pak leer");
    size_t zero_index = 0;
    for (const ItemType& t : base.types())
        if (t.used && t.weapon_index() == 0 && t.creature_index() == 0) ++zero_index;
    check(zero_index == 17408, "+0x18 und +0x1A in der Datei überall 0 (füllt der Lader)");

    // Überlagerung und Vererbung, wie GameData::load sie macht.
    const GameData& g = data(game_dir);
    const ItemType& k = g.items[3999];
    check(g.item_overlays == 1 && k.used && k.name() == "Krombacher.grn" && k.texture() == 25536 && k.model_index() == 0,
          "Items03.pak legt Typ 3999 Krombacher.grn auf, Textur 1 + 25.535 = 25.536 (OpenSacred §6.1)");
    const InheritanceStats& s = g.inheritance;
    std::printf("     Vererbung: %zu Zeilen gestempelt, %zu Kennungen korrigiert, %zu kopiert, davon %zu neu\n",
                s.stamped, s.resource_fixes, s.inherited, s.created);
    check(s.stamped == 4883 && s.inherited == 2374 && s.created == 2374 && s.resource_fixes == 116,
          "Vererbung: 4.883 gestempelt, 2.374 Typen erzeugt, 116 Kennungen korrigiert");
    check(g.items.used_count() == 17408 + 1 + 2374, "belegte Typen nach Laden: " + num(g.items.used_count()));
    const ItemType& blade = g.items[7901];
    check(blade.name() == "SWORD_BASTARD.GRN" && blade.weapon_index() == 4748 && blade.resource_id() == 7901 &&
              blade.category() == 5,
          "Typ 7901 erbt von 1724 (SWORD_BASTARD.GRN), Weapon.pak-Zeile 4748 (openheilig \"Live control\")");
    check(g.items[4053].category() == 6, "Typ 4053 bekommt Kategorie 6 (openheilig)");
}

// ----- Creature.pak -------------------------------------------------------------------------------------

SACRED_TEST_DATA(gamedata_creatures) {
    const GameData& g = data(game_dir);
    const CreatureTable& c = g.creatures;
    check(c.size() == 474, "Creature.pak: " + num(c.size()) + " Sätze zu 86 Byte");
    std::set<uint32_t> ids;
    uint8_t flag_bits = 0;
    size_t named = 0, zero_pad = 0;
    for (const CreatureRecord& r : c.records()) {
        ids.insert(r.id);
        flag_bits |= r.flags;
        named += g.texts.contains(sacred_hash_number(r.id)) ? 1 : 0;
        zero_pad += (r.byte_05 == 0 && r.byte_07 == 0 && r.bytes_12[0] == 0 && r.bytes_12[1] == 0) ? 1 : 0;
    }
    check(ids.size() == 474, "Kennungen eindeutig");
    check((flag_bits & ~0xF3) == 0, "nur die sechs benannten Flag-Bits gesetzt (openheilig creature-pak.md)");
    check(zero_pad == 474, "Füllbytes +0x05, +0x07, +0x12, +0x13 überall 0");
    check(named == 449, "449 Kreaturtypen haben einen Namen in global.res (OpenSacred §8: 25 ohne)");
    const CreatureRecord* sera = c.find(1);
    check(sera && sera->creature_class == 1 && sera->base[0] == 22 && sera->base[1] == 19 && sera->base[2] == 25 &&
              sera->base[3] == 22 && sera->base[4] == 22 && sera->base[5] == 17 && sera->speed_walk == 70 &&
              sera->speed_run == 180,
          "Kreatur 1 (Seraphim): Klasse 1, Werte 22 19 25 22 22 17, Gehen 70, Laufen 180");
    const CreatureRecord* daemon = c.find(9);
    check(daemon && daemon->speed_run == 220, "Kreatur 9 (Daemon) läuft 220 (OpenSacred §6.2)");
    check(c[0].id == 0 && c[0].exp_a == 10 && c[0].exp_b == 10, "Satz 0: Kennung 0, Erfahrung 10/10 (openheilig)");
    const CreatureRecord* g36 = c.find(36);
    const CreatureRecord* g50 = c.find(50);
    check(g36 && g50 && g.items[36].name() == g.items[50].name() && g36->exp_a == 25 && g50->exp_a == 52,
          "Kreaturen 36 und 50 teilen ein Modell, Werte verschieden (openheilig \"A mesh name is not a key\")");
    check(!g.creature_name(37).empty(), "Kreatur 37 hat einen Namen (Kennung 5818)");
}

// ----- Weapon.pak ---------------------------------------------------------------------------------------

SACRED_TEST_DATA(gamedata_weapons) {
    const GameData& g = data(game_dir);
    const WeaponTable& w = g.weapons;
    check(w.size() == 4883, "Weapon.pak: " + num(w.size()) + " Sätze zu 258 + 64 Byte");
    bool ascending = true, reserve_zero = true, slots_zero = true;
    size_t named = 0, parents = 0, max_name = 0;
    for (size_t i = 0; i < w.size(); ++i) {
        const WeaponRecord& r = w[i];
        if (i && w[i - 1].id() >= r.id()) ascending = false;
        for (uint8_t b : r.reserve) reserve_zero = reserve_zero && b == 0;
        for (uint32_t v : r.slot_default) slots_zero = slots_zero && v == 0;
        named += g.texts.contains(sacred_hash_number(r.id())) ? 1 : 0;
        parents += r.parent ? 1 : 0;
        max_name = std::max(max_name, r.name.size());
    }
    check(ascending && w[0].id() == 925 && w[w.size() - 1].id() == 8047, "Kennungen streng steigend 925..8047");
    check(reserve_zero, "zweite Tabelle (64 Byte je Satz) überall 0");
    check(slots_zero && max_name <= 48, "Name höchstens 48 Zeichen, +0x68..+0x7F überall 0");
    check(named == 4317, "4.317 Sätze haben einen Namen in global.res (OpenSacred §6.2)");
    check(parents == 2374, "2.374 Sätze mit Elterntyp");
    const WeaponRecord* b = w.find(7901);
    check(b && w.index_of(7901) == 4748 && b->parent == 1724 && b->weapon_kind == 1 && b->width == 1 && b->height == 3,
          "Satz 7901: Zeile 4748, Eltern 1724, Waffenart 1, 1 x 3 Zellen");
    check(b && b->values.damage_min[0] == 21 && b->values.damage_max[0] == 23 && b->values.attack == 5 &&
              b->values.defense == 2,
          "Satz 7901: physischer Schaden 21..23, A 5, D 2 (OpenSacred §9)");
    check(b && b->values.bonus_effect[0] == 811 && b->values.bonus_value[0] == 14 && b->values.bonus_effect[1] == 812 &&
              b->values.bonus_value[1] == 2 && b->values.bonus_effect[2] == 0,
          "Satz 7901: Boni 811 (14) und 812 (2)");
    check(!g.weapon_name(7901).empty(), "Satz 7901 hat einen Namen");
}

// ----- MOTIONS.PAK --------------------------------------------------------------------------------------

SACRED_TEST_DATA(gamedata_motions) {
    const MotionTable& m = data(game_dir).motions;
    check(m.size() == 3423, "MOTIONS.PAK: " + num(m.size()) + " Sätze zu 198 Byte");
    size_t index_ok = 0, v06 = 0, wbe = 0, speed = 0, outside = 0;
    for (size_t i = 0; i < m.size(); ++i) {
        const auto& r = m[i].raw;
        for (size_t o = 8; o < MotionParams::kSize; ++o) {
            const bool field = (o >= 0x46 && o < 0x56) || (o >= 0x62 && o < 0x86) || o == 0xBE || o == 0xBF;
            if (!field && r[o]) {
                ++outside;
                break;
            }
        }
        index_ok += (m[i].index == i && m[i].index2 == i && m[i].word_02 == 0) ? 1 : 0;
        v06 += m[i].value_06 ? 1 : 0;
        wbe += m[i].word_be ? 1 : 0;
        speed += (m[i].speed_factor() != 0 && m[i].speed_factor() != 1) ? 1 : 0;
    }
    check(index_ok == 3423, "+0x00 und +0x04 sind der eigene Index");
    check(outside == 0, "außerhalb von +0x00..+0x07, +0x46 f32[4], +0x62 f32[9], +0xBE alles 0");
    check(v06 == 1 && wbe == 2, "+0x06 in einem, +0xBE in zwei Sätzen nicht 0 (OpenSacred §4.2)");
    check(near(m[0].speed_factor(), 0.6f) && near(m[0].hit_fraction(0), 0.401854f) && near(m[0].hit_fraction(1), 0.508987f),
          "Satz 0 (INVALID_MOTION): 0,6 / 0,401854 / 0,508987");
    check(speed == 29, "29 Bewegungen mit eigenem Geschwindigkeitsfaktor (OpenSacred: 29)");
}

// ----- sndProfiles.pak ----------------------------------------------------------------------------------

SACRED_TEST_DATA(gamedata_sound_profiles) {
    const SoundProfileTable& s = data(game_dir).sound_profiles;
    check(s.size() == 8192 && s.used_count() == 175, "sndProfiles.pak: " + num(s.size()) + " Plätze, " +
                                                          num(s.used_count()) + " benannt (OpenSacred §10.1: 175)");
    std::set<uint16_t> ids;
    size_t defined = 0;
    for (const SoundProfileRecord& p : s.profiles()) {
        if (!p.used()) continue;
        defined += p.defined == 1 ? 1 : 0;
        for (const auto& grp : p.groups)
            for (uint16_t v : grp)
                if (v) ids.insert(v);
    }
    check(defined == 175, "alle benannten Profile mit +0x20 = 1");
    check(ids.size() == 2355 && *ids.begin() == 100 && *ids.rbegin() == 21613,
          "2.355 verschiedene sound.pak-Nummern 100..21.613");
    const int music = s.find("MUSIC");
    size_t music_ids = 0;
    if (music >= 0)
        for (const auto& grp : s[size_t(music)].groups)
            for (uint16_t v : grp) music_ids += v ? 1 : 0;
    check(music == 1 && music_ids == 64, "Platz 1 ist music mit 64 Nummern");
    check(s.find("weapon_bow") >= 500 && s.find("weapon_bow") <= 516, "weapon_bow liegt bei den Waffen (500..516)");
}

// ----- Triggers.PAK -------------------------------------------------------------------------------------

SACRED_TEST_DATA(gamedata_triggers) {
    const TriggerTable& t = data(game_dir).triggers;
    check(t.size() == 2268 && t.used_count() == 1246,
          "Triggers.PAK: " + num(t.size()) + " Plätze, " + num(t.used_count()) + " belegt (OpenSacred §5.5)");
    check(t.dir_flags == 136 && t.dir_offset == 0x10C && t.dir_size == 36288, "ein Verzeichniseintrag {136, 0x10C, 36.288}");
    size_t ok = 0;
    uint32_t lo = 0xFFFFFFFFu, hi = 0;
    for (size_t i = 0; i < t.size(); ++i) {
        const Trigger& g = t[i];
        if (!g.used) continue;
        ok += (g.id == i && g.word_04 == 16 && g.state == 1 && g.tail == 0 && g.hi <= 15) ? 1 : 0;
        lo = std::min(lo, g.value());
        hi = std::max(hi, g.value());
    }
    check(ok == 1246, "belegte Sätze: id = Platz, +0x04 = 16, Zustand 1, +0x0C = 0");
    check(lo == 6102 && hi == 1035146, "20-Bit-Werte 6.102..1.035.146");
}

// ----- bin/*.bin ----------------------------------------------------------------------------------------

SACRED_TEST_DATA(gamedata_bin_tables) {
    const GameData& g = data(game_dir);
    const BalanceTable& b = g.balance;
    check(b.image.size() == BalanceTable::kImageSize, "Balance.bin: Abbild 4.896 Byte");
    check(near(b.f32(BalanceTable::kBalanceDmg), 1.0f) && near(b.f32(BalanceTable::kGameSpeed), 1.25f) &&
              near(b.f32(BalanceTable::kTransSize), 190.0f) && near(b.f32(BalanceTable::kTransValu), 50.0f) &&
              b.i32(BalanceTable::kSkillLearn2) == 6 && near(b.f32(BalanceTable::kDaemonDamageBonus), 2.0f),
          "BalanceDmg 1,0, GameSpeed 1,25, TransSize 190, TransValu 50, skilllearn2 6, DaemonDamageBonus 2,0");
    check(b.i32(BalanceTable::kDropSonst) == 1000 && b.i32(BalanceTable::kGoldProLevelA) == 20 &&
              b.i32(BalanceTable::kGoldProLevelB) == 2000,
          "DropSonst 1000, GoldProLevel 20 / 2000");
    const float waffen[5] = {0.6f, 0.65f, 0.75f, 0.85f, 0.95f};
    const int32_t bands[5] = {0, 4, 10, 20, 35};
    bool rows = true;
    for (uint32_t i = 0; i < 5; ++i)
        rows = rows && near(b.f32(BalanceTable::kWaffenAll + 4 * i), waffen[i]) &&
               b.i32(BalanceTable::kAllOverLv + 4 * i) == bands[i];
    check(rows, "WaffenAll 0,6..0,95 und AllOverLv 0, 4, 10, 20, 35");
    check(b.item_lists.size() == 33 && b.quality_weights.size() == 18 && b.quality_passes.size() == 16 &&
              b.horses.size() == 9 && b.effect_chances.size() == 5 && b.weapon_skill_items.size() == 6 &&
              b.regions.size() == 32,
          "Balance.bin-Schwanz: 33, 18, 16, 9, 5, 6, 32 Einträge, Datei genau verbraucht");
    check(b.quality_weights[16].value == 300 && b.quality_weights[17].value == 544, "Qualitätsgewichte 16, 17 = 300, 544");
    check(b.horses[0].key == 1 && b.horses[0].values[0] == 140 && b.horses[0].values[5] == 55,
          "HorseData Klasse 1: 140, 5, 25, 5, 15, 55, 0");
    check(b.effect_chances[1].effect == 862 && near(b.effect_chances[1].a, 300) && near(b.effect_chances[1].c, 75),
          "Effektchance 862: 300, 301, 75");
    size_t regions = 0, region_texts = 0;
    for (const BalanceRegion& r : b.regions)
        if (!r.name_key.empty()) {
            ++regions;
            region_texts += g.texts.contains(sacred_hash(r.name_key)) ? 1 : 0;
        }
    check(regions == 9 && b.regions[1].kills == 7500 && b.regions[7].kills == 3500, "9 Regionen, Region 1 7.500, Region 7 3.500");
    check(region_texts == 9, "Regionsnamen sind global.res-Schlüssel (" + num(region_texts) + " von 9)");

    check(g.world.rows.size() == 3855 && g.world.rows[0].v[0] == -1 && g.world.rows[3854].v[1] == 4096 &&
              g.world.rows[3854].v[2] == 6336,
          "World.bin: 3.855 Zeilen, erste (-1, -1, -1), letzte (3854, 4096, 6336)");
    size_t nz = 0;
    for (uint8_t v : g.world2.bytes) nz += v ? 1 : 0;
    check(g.world2.bytes.size() == 32768 && nz == 11822, "World2.bin: 32.768 Byte, " + num(nz) + " nicht 0");

    size_t sets_ok = 0, set_names = 0;
    for (size_t i = 0; i < g.sets.sets.size(); ++i) {
        const ItemSet& s = g.sets.sets[i];
        if (!s.used) continue;
        size_t pieces = 0;
        for (uint32_t it : s.items) pieces += it ? 1 : 0;
        sets_ok += (s.number == i && s.piece_count == pieces && (s.name_key >> 31)) ? 1 : 0;
        set_names += g.texts.contains(s.text_id()) ? 1 : 0;
    }
    check(g.sets.sets.size() == 66 && !g.sets.sets[0].used && sets_ok == 65,
          "sets.bin: 66 Sätze, Satz 0 unbenutzt, 65 mit Nummer = Platz und Teilezahl");
    check(set_names == 65, "alle 65 Setnamen in global.res");

    size_t bonuses = 0;
    for (const WeaponModTemplate& t : g.wpmod.templates) bonuses += t.bonuses.size();
    check(g.wpmod.templates.size() == 572, "wpmod.bin: 572 Vorlagen, " + num(bonuses) + " Boni");
    size_t wea_ids = 0;
    for (const auto& l : g.wea.lists) wea_ids += l.size();
    check(g.wea.lists.size() == 256, "wea.bin: 256 Listen, " + num(wea_ids) + " Kennungen");
    bool asc = true;
    std::set<uint32_t> targets;
    for (size_t i = 0; i < g.treppe.pairs.size(); ++i) {
        if (i && g.treppe.pairs[i - 1].from.packed >= g.treppe.pairs[i].from.packed) asc = false;
        targets.insert(g.treppe.pairs[i].to.packed);
    }
    check(g.treppe.pairs.size() == 2494 && asc && targets.size() == 661,
          "treppe.bin: 2.494 Paare, Schlüssel steigend, 661 Ziele");
    size_t unset = 0;
    for (const StaticRemapRow& r : g.static_remap.rows) unset += r.second_unset() ? 1 : 0;
    check(g.static_remap.rows.size() == 2574 && unset == 8, "static10_18.bin: 2.574 Zeilen, 8 ohne zweites Paar");
    std::map<uint32_t, size_t> merc_kinds;
    bool merc_same = g.merc.points.size() == g.merc_addon.points.size();
    for (size_t i = 0; i < g.merc.points.size(); ++i) {
        ++merc_kinds[g.merc.points[i].kind];
        if (merc_same)
            merc_same = g.merc.points[i].x == g.merc_addon.points[i].x && g.merc.points[i].y == g.merc_addon.points[i].y &&
                        g.merc.points[i].kind == g.merc_addon.points[i].kind;
    }
    check(g.merc.points.size() == 117 && merc_same, "merc.bin: 117 Punkte, gleich Addon/merc.bin");
    check(merc_kinds[0] == 46 && merc_kinds[1] == 28 && merc_kinds[2] == 23 && merc_kinds[3] == 20,
          "merc.bin: 46 Händler, 28 Schmiede, 23 Kampfmeister, 20 Pferdehändler");
    check(g.multi_start.points.size() == 48, "MultiStart.bin: 48 Startpunkte");
    size_t rust_pairs = 0;
    for (const RustEntry& e : g.rust.entries) rust_pairs += e.pairs.size();
    check(g.rust.entries.size() == 85, "Rust.bin: 85 Einträge, " + num(rust_pairs) + " Paare");
}

// ----- Templates/Hero0*.ptx -----------------------------------------------------------------------------

SACRED_TEST_DATA(gamedata_heroes) {
    const GameData& g = data(game_dir);
    check(g.heroes.size() == 8, "8 Heldenvorlagen");
    std::set<uint32_t> classes;
    size_t items = 0, arts = 0, header_ok = 0, sections_ok = 0, base_ok = 0, start_ok = 0, backpack_ok = 0;
    size_t equal_values = 0;
    for (const HeroTemplate& h : g.heroes) {
        header_ok += (h.magic == "AMH" && h.version == 0x1B && h.header_words[0] == 16 && h.header_words[1] == 556 &&
                      h.header_words[6] == 1 && h.header_words[7] == 9 && h.header_words[8] == 2 &&
                      h.header_words[9] == 20000)
                         ? 1
                         : 0;
        const uint32_t tags[8] = {0xC7, 0xCA, 0xCB, 0xC8, 0xC3, 0xC4, 0xCD, 0xCE};
        bool secs = h.sections.size() == 8;
        for (int i = 0; secs && i < 8; ++i) secs = h.sections[size_t(i)].tag == tags[i];
        const AmhSection* cd = h.section(0xCD);
        const AmhSection* c4 = h.section(0xC4);
        secs = secs && cd && cd->compressed && cd->data.size() == 822824 && c4 && c4->data.size() == 64;
        sections_ok += secs ? 1 : 0;
        classes.insert(h.summary.hero_class);
        items += h.items.size();
        arts += h.stats.arts.size();
        start_ok += (h.summary.level == 1 && h.summary.hero_class == h.stats.hero_class && h.stats.level == 1 &&
                     h.stats.gold == 5000 && h.stats.experience == 0 && h.stats.marker_object == 0xFEEDF00Du &&
                     h.stats.marker_creature == 0xC0DEF00Du && h.stats.marker_stats == 0xDEADBEEFu &&
                     h.summary.equipment.size() == 19 && h.summary.name.empty())
                        ? 1
                        : 0;
        // Klassenwerte auf Stufe 1 = Grundwerte der Kreatur gleicher Kennung.
        const CreatureRecord* c = g.creatures.find(h.stats.hero_class);
        bool same = c != nullptr;
        for (int i = 0; same && i < 6; ++i) same = h.stats.base_attributes[i] == c->base[i];
        base_ok += same ? 1 : 0;
        // Rucksack 20 x 8: drei Heiltränke 5171 und die große Fackel 5633 (1 x 2) in der ersten Spalte.
        const HeroContainer& bp = h.backpack;
        backpack_ok += (bp.width() == 20 && bp.height() == 8 && bp.cells.size() == 4 && bp.cells[0].type == 5171 &&
                        bp.cells[3].type == 5633 && bp.cells[3].height == 2 && bp.cells[3].index == 60 &&
                        h.second_container.width() == 20 && h.second_container.height() == 10 &&
                        h.second_container.cells.empty())
                           ? 1
                           : 0;
        for (const HeroItem& it : h.items) {
            const WeaponRecord* w = g.weapons.find(it.type);
            if (w && same_values(w->values, it.values)) ++equal_values;
        }
    }
    check(header_ok == 8, "AMH-Kopf: \"AMH\" 0x1B, 16, 556, 1, 9, 2, 20000");
    check(sections_ok == 8, "8 Abschnitte in Platzreihenfolge, 0xCD entpackt 822.824 Byte, 0xC4 64 Byte");
    check(classes == std::set<uint32_t>{1, 2, 3, 4, 5, 6, 8, 9}, "Klassen 1-6, 8, 9 (OpenSacred §9)");
    check(start_ok == 8, "alle Vorlagen Stufe 1, 5.000 Gold, keine Erfahrung, ohne Namen, 19 Ausrüstungsplätze");
    check(base_ok == 8, "Klassenwerte der Vorlagen = Grundwerte der Kreatur gleicher Kennung");
    check(items == 46, "46 Items in den Inventaren (OpenSacred §9)");
    check(arts == 19, "19 Kampfkünste und Zauber (openheilig pax-saves.md)");
    check(backpack_ok == 8, "Rucksack 20 x 8 mit 3 Heiltränken und Fackel, zweiter Behälter 20 x 10 leer");
    // OpenSacred §9 nennt nur den Gürtel 4054 (Stufe) als Abweichung; belegt sind zwei: dazu der Preis von 7904
    // in Hero05.ptx (um 1 höher).
    check(equal_values == 44, "44 von 46 Item-Wertesätzen gleich Weapon.pak (Ausnahmen 4054 und 7904)");
    const HeroTemplate& sera = g.heroes[1];
    size_t worn = 0;
    for (uint32_t v : sera.stats.equipment) worn += v ? 1 : 0;
    check(sera.summary.hero_class == 1 && sera.summary.equipment[13] == 7901 && sera.stats.equipment[13] == 18 &&
              worn == 1,
          "Hero01.ptx ist der Seraphim, rechte Hand Typ 7901 (Objekt 18), sonst nichts angelegt");
}

// ----- Übersicht ----------------------------------------------------------------------------------------

SACRED_TEST_DATA(gamedata_overview) {
    const GameData& g = data(game_dir);
    std::printf("     global.res      %zu Texte\n", g.texts.size());
    std::printf("     Items.pak       %zu Plätze, %zu belegt nach Überlagerung und Vererbung\n", g.items.size(),
                g.items.used_count());
    std::printf("     Creature.pak    %zu    Weapon.pak %zu    MOTIONS.PAK %zu\n", g.creatures.size(), g.weapons.size(),
                g.motions.size());
    std::printf("     sndProfiles.pak %zu benannt    Triggers.PAK %zu belegt\n", g.sound_profiles.used_count(),
                g.triggers.used_count());
    std::printf("     bin: %zu Sets, %zu Vorlagen, %zu Waffenlisten, %zu Treppen, %zu Händlerpunkte, %zu Regionen\n",
                g.sets.sets.size() - 1, g.wpmod.templates.size(), g.wea.lists.size(), g.treppe.pairs.size(),
                g.merc.points.size(), g.balance.regions.size());

    // Beispiele mit Namen aus global.res (belegte Verknüpfungen: Zahl der Kennung, Setschlüssel, Regionsschlüssel).
    const CreatureRecord* orc = g.creatures.find(37);
    if (orc)
        std::printf("     Kreatur 37: \"%s\", Modell %s, Klasse %u, Erfahrung %u + Stufe * %u, Gehen %u, Laufen %u\n",
                    g.creature_name(37).c_str(), g.items[37].name().c_str(), orc->creature_class, orc->exp_a,
                    orc->exp_b, orc->speed_walk, orc->speed_run);
    const WeaponRecord* w = g.weapons.find(7901);
    if (w)
        std::printf("     Weapon 7901: \"%s\" (intern %zu Zeichen), Modell %s, Schaden %u-%u, A %d, D %d, Preis %u\n",
                    g.weapon_name(7901).c_str(), w->name.size(), g.items[7901].name().c_str(), w->values.damage_min[0],
                    w->values.damage_max[0], w->values.attack, w->values.defense, w->values.price);
    const ItemSet& set1 = g.sets.sets[1];
    std::printf("     Set 1: \"%s\", %u Teile, erstes Teil \"%s\"\n", g.set_name(set1).c_str(), set1.piece_count,
                g.weapon_name(set1.items[0]).c_str());
    const BalanceRegion& r1 = g.balance.regions[1];
    std::printf("     Region 1: %s = \"%s\", %u Tötungen\n", r1.name_key.c_str(), g.texts.text_by_name(r1.name_key).c_str(),
                r1.kills);
    const int music = g.sound_profiles.find("music");
    if (music >= 0)
        std::printf("     Tonprofil %d \"%s\": Gruppe 0 mit %zu Varianten\n", music,
                    g.sound_profiles[size_t(music)].name.c_str(), g.sound_profiles[size_t(music)].variants(0).size());
    const MotionParams& m0 = g.motions[0];
    std::printf("     Bewegung 0: Faktor %.3f, Treffer bei %.3f und %.3f\n", m0.speed_factor(), m0.hit_fraction(0),
                m0.hit_fraction(1));
    std::printf("     Balance: GameSpeed %.2f, HorseData %zu Klassen, Effektchancen %zu\n",
                g.balance.f32(BalanceTable::kGameSpeed), g.balance.horses.size(), g.balance.effect_chances.size());
    for (size_t i = 0; i < g.heroes.size(); ++i) {
        const HeroTemplate& h = g.heroes[i];
        std::printf("     Hero%02zu.ptx: Klasse %u \"%s\", Stufe %u, Gold %u, Werte %u %u %u %u %u %u, %zu Items, %zu Künste\n",
                    i, h.summary.hero_class, g.texts.text_by_number(h.summary.hero_class).c_str(), h.stats.level,
                    h.stats.gold, h.stats.attributes[0], h.stats.attributes[1], h.stats.attributes[2],
                    h.stats.attributes[3], h.stats.attributes[4], h.stats.attributes[5], h.items.size(),
                    h.stats.arts.size());
    }
    check(true, "Übersicht gedruckt");
}
