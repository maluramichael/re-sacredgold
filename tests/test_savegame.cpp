// Spielstand (engine/game/savegame, engine/interact/interact_save, docs/module-savegame.md): eine Sitzung der
// Seraphim wird gespielt (Sektorwechsel, Kämpfe, Erfahrung, Gegenstände, Auslöser), gespeichert und in eine zweite,
// frisch geladene Sitzung zurückgespielt; Held, Inventar, Population, Kampf, Skriptzustand und Interaktion müssen
// Feld für Feld gleich sein, und ein zweites Speichern muss denselben Puffer ergeben. Dazu beschädigte und
// abgeschnittene Puffer: Fehler statt Absturz, die Sitzung bleibt unverändert.
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "game/combat.h"
#include "game/hero_character.h"
#include "game/save_io.h"
#include "game/savegame.h"
#include "game/session.h"
#include "gamedata/gamedata.h"
#include "interact/interact_save.h"
#include "interact/interaction.h"
#include "re/inflate.h"
#include "script/interpreter.h"

using namespace sacred;
using sacred::test::check;

namespace {

constexpr double kDt = 1.0 / 60.0;
constexpr uint32_t kSeed = 2026;

std::string fmt(const char* f, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, f);
    std::vsnprintf(buf, sizeof(buf), f, ap);
    va_end(ap);
    return buf;
}

// Eine Sitzung der Seraphim samt Interaktion.
struct Play {
    Vfs vfs;
    std::unique_ptr<game::GameSession> s;
    std::unique_ptr<interact::Interaction> in;
    explicit Play(const std::string& dir) : vfs(dir, "") {
        game::SessionConfig cfg;
        cfg.hero.hero_class = 1;
        cfg.hero.name = "Testheldin";
        cfg.seed = kSeed;
        s = std::make_unique<game::GameSession>(vfs, cfg);
        in = std::make_unique<interact::Interaction>(*s);
        s->load_all();
    }
    void step() {
        if (!in->paused()) s->update(kDt);
        in->update(kDt);
    }
    void run(double seconds) {
        for (long i = 0, n = std::lround(seconds / kDt); i < n; ++i) step();
    }
    uint32_t spawn_wolf() {
        const game::Hero& h = s->game().hero();
        game::Terrain& t = s->terrain();
        static const int dx[4] = {3, 0, -3, 0}, dy[4] = {0, 3, 0, -3};
        for (int k = 0; k < 4; ++k) {
            const int cx = h.cell_x() + dx[k], cy = h.cell_y() + dy[k];
            if (!t.walkable(cx, cy, 0)) continue;
            game::Creature c;
            c.type = 512;
            c.hostile = true;
            c.flags = 1u;
            c.flags_set = true;
            c.origin = game::Origin::Script;
            c.name = "res:777";
            c.x = c.home_x = game::cell_center_units(cx);
            c.y = c.home_y = game::cell_center_units(cy);
            return s->population().add_creature(c).id;
        }
        return 0;
    }
    void clear_around(double radius) {
        const game::Hero& h = s->game().hero();
        for (game::Creature& c : s->population().creatures())
            if (std::fabs(c.x - h.x) < radius && std::fabs(c.y - h.y) < radius) c.gone = true;
        s->population().compact();
    }
    bool alive(uint32_t id) {
        const game::CreatureFight* f = s->combat().fight(id);
        return f && f->phase != game::CreatureFight::Phase::Dying && f->phase != game::CreatureFight::Phase::Dead;
    }
};

// Was nach dem Speichern gleich sein muss, aus der ersten Sitzung herausgeschrieben (sie wird freigegeben, bevor
// die zweite lädt, damit nie zwei Sitzungen im Speicher stehen).
struct Expect {
    double time = 0;
    game::Hero hero;
    std::map<uint32_t, uint16_t> states;
    int level = 0, health = 0, attribute_points = 0, skill_points = 0;
    uint32_t experience = 0;
    LastFoe last_foe;
    game::InventorySnapshot inv;
    std::vector<game::Creature> creatures;
    std::vector<game::WorldObject> objects;
    uint32_t next_id = 0;
    std::vector<script::ScriptVariable> vars;
    game::HostSnapshot host;
    game::CombatSnapshot combat;
    game::RunnerSnapshot runner;
    game::CreatureBrain::Snapshot brain;
    uint32_t wolf_dead = 0, wolf_hurt = 0;
    int wolf_hurt_health = 0;
    size_t ground = 0;
    bool trigger_barred = false;
    size_t quests = 0;
};

bool same_creature(const game::Creature& a, const game::Creature& b) {
    return a.id == b.id && a.name == b.name && a.type == b.type && a.equipment == b.equipment && a.origin == b.origin &&
           a.origin_sx == b.origin_sx && a.origin_sy == b.origin_sy && a.hostile == b.hostile && a.flags == b.flags &&
           a.flags_set == b.flags_set && a.group == b.group && a.dialog == b.dialog && a.dialog_name == b.dialog_name &&
           a.gone == b.gone && a.x == b.x && a.y == b.y && a.floor == b.floor && a.home_x == b.home_x &&
           a.home_y == b.home_y && a.home_floor == b.home_floor && a.dir_x == b.dir_x && a.dir_y == b.dir_y &&
           a.stride == b.stride && a.way.size() == b.way.size() && a.way_floor == b.way_floor && a.next == b.next &&
           a.clip_time == b.clip_time && a.clip_phase == b.clip_phase && a.timer == b.timer && a.awake == b.awake &&
           a.goto_pending == b.goto_pending && a.goto_x == b.goto_x && a.goto_y == b.goto_y &&
           a.scripted == b.scripted && a.fighting == b.fighting && a.death_function == b.death_function &&
           a.sight_function == b.sight_function && a.sight_pending == b.sight_pending && a.dead == b.dead;
}

bool same_object(const game::WorldObject& a, const game::WorldObject& b) {
    return a.id == b.id && a.name == b.name && a.type == b.type && a.origin == b.origin && a.origin_sx == b.origin_sx &&
           a.origin_sy == b.origin_sy && a.cx == b.cx && a.cy == b.cy && a.floor == b.floor && a.x == b.x &&
           a.y == b.y && a.has_point == b.has_point && a.px == b.px && a.py == b.py && a.heading == b.heading &&
           a.trigger == b.trigger && a.contents == b.contents && a.gone == b.gone && a.pose == b.pose &&
           a.pose_time == b.pose_time;
}

// Wertesätze Feld für Feld über ihre Byte-Darstellung (die Struktur hat Füllbytes, memcmp wäre zufällig).
bool same_values(const ItemValues& a, const ItemValues& b) {
    game::SaveWriter x, y;
    game::write_values(x, a);
    game::write_values(y, b);
    return x.data() == y.data();
}

bool same_item(const game::InventoryItem& a, const game::InventoryItem& b) {
    if (a.id != b.id || a.type != b.type || a.category != b.category || a.weapon_kind != b.weapon_kind ||
        a.size.width != b.size.width || a.size.height != b.size.height || a.name_key != b.name_key ||
        a.socketed.size() != b.socketed.size() || !same_values(a.values, b.values))
        return false;
    for (size_t i = 0; i < a.socketed.size(); ++i)
        if (!same_values(a.socketed[i], b.socketed[i])) return false;
    return true;
}

// Prüfsumme am Ende neu setzen, damit Änderungen in den Abschnitten die Prüfsumme nicht vorab auslösen.
void fix_crc(std::vector<uint8_t>& b) {
    const size_t body = b.size() - 12;
    const uint32_t c = re::crc32(b.data(), body);
    std::memcpy(b.data() + body + 8, &c, 4);
}

// Ein PlayMusic (Typ 127) bzw. PlayJingle (128) wie aus einem Skript.
void script_music(game::GameSession& s, const char* name, uint16_t op = 127) {
    script::Record rec;
    rec.op = op;
    script::Operand o;
    o.tag = 0x01;
    o.s = name;
    rec.operands.push_back(o);
    s.host().world_record(rec, script::CallContext());
}

}  // namespace

// Die laufende Musik gehört zum Stand (Karte 3446 Befund 9); ältere Stände ohne Abschnitt MUSI laden weiter.
SACRED_TEST_DATA(savegame_music) {
    std::vector<uint8_t> buf;
    {
        Play p(game_dir);
        std::printf("     Musik nach dem Laden der Sitzung: \"%s\" (%u)\n", p.s->host().music().name.c_str(),
                    p.s->host().music().id);
        script_music(*p.s, "MUSIC_WOOD02");
        script_music(*p.s, "JINGLE_DANGER01", 128);
        check(p.s->host().music().name == "MUSIC_WOOD02",
              "PlayMusic ist die laufende Musik, PlayJingle ändert sie nicht");
        p.s->host().take_music();
        check(p.s->host().music().name == "MUSIC_WOOD02", "auch nachdem der Auftrag abgeholt ist");
        buf = game::save_session(*p.s);
    }
    Play q(game_dir);
    std::string err;
    script_music(*q.s, "MUSIC_FIGHT01");
    check(game::load_session_state(*q.s, ByteView(buf.data(), buf.size()), &err) &&
              q.s->host().music().name == "MUSIC_WOOD02",
          "nach dem Laden gilt die Musik des Stands " + err);

    // Stand von früher: derselbe Puffer ohne den Abschnitt MUSI.
    const ByteView body = game::find_save_section(ByteView(buf.data(), buf.size()), game::save_tag('M', 'U', 'S', 'I'));
    check(body.data != nullptr, "der Stand hat den Abschnitt MUSI");
    if (!body.data) return;
    std::vector<uint8_t> old = buf;
    const size_t at = size_t(body.data - buf.data()) - 8;
    old.erase(old.begin() + std::ptrdiff_t(at), old.begin() + std::ptrdiff_t(at + 8 + body.size));
    fix_crc(old);
    script_music(*q.s, "MUSIC_FIGHT02");  // steht für den Wunsch der frisch geladenen Sitzung
    check(game::load_session_state(*q.s, ByteView(old.data(), old.size()), &err) &&
              q.s->host().music().name == "MUSIC_FIGHT02",
          "alter Stand lädt, die Musik der frischen Sitzung bleibt " + err);
}

SACRED_TEST(savegame_header_rejects) {
    // Ohne Spieldaten: Müll, zu kurze und falsche Köpfe werden abgewiesen, ohne zu stürzen.
    const std::vector<uint8_t> empty;
    check(!game::read_save_header(ByteView(empty.data(), 0)).valid, "leerer Puffer ist kein Kopf");
    std::vector<uint8_t> junk(64, 0xAB);
    const game::SaveHeader hj = game::read_save_header(ByteView(junk.data(), junk.size()));
    check(!hj.valid && !hj.error.empty(), "Müll ohne Kennung RSG1 wird abgewiesen, mit Meldung");
    game::SaveWriter w;
    w.u32(game::kSaveMagic);
    w.u32(game::kSaveVersion);
    w.u32(1);
    w.u32(0);
    w.boolean(false);
    w.u8(2);
    w.u32(5);
    w.u32(17);
    w.f64(123.5);
    w.str("Anna");
    const game::SaveHeader ok = game::read_save_header(ByteView(w.data().data(), w.size()));
    check(ok.valid && ok.hero_class == 1 && ok.difficulty == 2 && ok.level == 17 && ok.play_time == 123.5 &&
              ok.name == "Anna" && ok.seed == 5 && !ok.underworld,
          "gültiger Kopf: Klasse, Schwierigkeit, Stufe, Spielzeit, Name");
    bool all_cut = true;
    for (size_t n = 0; n < w.size(); ++n)
        all_cut = all_cut && !game::read_save_header(ByteView(w.data().data(), n)).valid;
    check(all_cut, "jeder abgeschnittene Kopf (0 bis " + std::to_string(w.size() - 1) + " Byte) wird abgewiesen");
    std::vector<uint8_t> v2 = w.data();
    v2[4] = 9;
    const game::SaveHeader hv = game::read_save_header(ByteView(v2.data(), v2.size()));
    check(!hv.valid && hv.error.find("version") != std::string::npos, "fremde Version wird gemeldet");
    // Name mit gewaltiger Länge: Fehler, keine Anforderung von Speicher.
    std::vector<uint8_t> big = w.data();
    const uint32_t huge = 0x7FFFFFFFu;
    std::memcpy(big.data() + big.size() - 4 - 4, &huge, 4);
    check(!game::read_save_header(ByteView(big.data(), big.size())).valid, "überlanger Name wird abgewiesen");
}

SACRED_TEST_DATA(savegame_roundtrip) {
    Expect ex;
    std::vector<uint8_t> buf;
    std::string text_of_quest = "res:4242";
    {
        Play p(game_dir);
        game::GameSession& s = *p.s;
        // Sektorwechsel: Held in den Nachbarsektor und zurück, damit Enter-Kreaturen entstehen und wieder gehen,
        // Kennungen und Läufer sich vom frischen Zustand unterscheiden.
        s.game().place_hero(game::CellPos{3237 + 70, 2527, 0});
        for (int i = 0; i < 3; ++i) s.update(kDt);
        s.run_pending_sectors();
        s.game().place_hero(game::CellPos{3237, 2527, 0});
        for (int i = 0; i < 3; ++i) s.update(kDt);
        s.run_pending_sectors();
        p.clear_around(1500);
        game::Combat& cb = s.combat();
        // Zwei Wölfe: einer wird getötet (Leiche, Erfahrung, Beute), einer verwundet.
        const uint32_t w1 = p.spawn_wolf();
        check(w1 != 0, "Wolf 1 neben der Heldin");
        s.population().creatures().back().fighting = true;
        cb.ensure(w1);
        cb.attack_until_dead(w1);
        for (int i = 0; i < 40 * 60 && p.alive(w1) && !cb.hero_dead(); ++i) p.step();
        check(!p.alive(w1), "Wolf 1 ist tot");
        p.run(1.0);
        const uint32_t w2 = p.spawn_wolf();
        check(w2 != 0 && w2 != w1, "Wolf 2 neben der Heldin");
        for (game::Creature& c : s.population().creatures())
            if (c.id == w2) c.fighting = true;
        game::CreatureFight* f2 = cb.ensure(w2);
        check(f2 != nullptr, "Kampfzustand des Wolfs 2");
        f2->health = std::max(1, f2->health / 2 - 1);
        ex.wolf_dead = w1;
        ex.wolf_hurt = w2;
        ex.wolf_hurt_health = f2->health;
        // Erfahrung (Stufenaufstieg), Gold, Gegenstände mit eigenen Werten, gesockelt, einer am Zeiger.
        cb.add_experience(7000);
        game::HeroCharacter& ch = s.character();
        check(ch.level() > 1, "Heldin ist aufgestiegen");
        ch.inventory().add_gold(1234);
        game::InventoryItem sword = game::make_inventory_item(s.data(), 7901);
        sword.values.price = 777;
        sword.values.bonus_effect[2] = 0x00030005u;
        sword.values.bonus_value[2] = -5;
        ItemValues rune;
        rune.type = 6203;
        rune.bonus_value[0] = 12;
        sword.socketed.push_back(rune);
        sword.name_key = 0x80000123u;
        const uint32_t sid = ch.inventory().add_item(sword);
        check(sid != 0, "Schwert mit Sockel liegt im Rucksack");
        check(ch.give_item(1712) != 0, "Dolch im Rucksack");
        const uint32_t held = ch.give_item(7902);
        check(held != 0 && ch.inventory().pick_up(held) == game::InventoryResult::Ok, "ein Gegenstand am Zeiger");
        ch.refresh();
        ch.set_health(std::max(1, ch.max_health() - 11));
        // Beute am Boden mit Wertesatz, Auslöser gesperrt, Questbuch, Skriptvariable.
        interact::LootItem li;
        li.type = 7901;
        li.level = 12;
        li.made = true;
        li.values.type = 7901;
        li.values.price = 4321;
        li.values.damage_max[1] = 99;
        const game::Hero& h0 = s.game().hero();
        p.in->drop_loot({li}, h0.x + 40, h0.y + 40, h0.floor);
        p.in->triggers().set_barred("SaveTestDoor", true);
        p.in->hook_quest_event(9001, script::QuestEvent::Entered);
        p.in->hook_quest_log(9001, 0, text_of_quest);
        s.interpreter().set_var("SaveTestVar", 4242);
        s.interpreter().set_var("SaveTestZwei", -7);
        // Ein Stück laufen, mitten im Weg speichern.
        bool walking = false;
        for (int d = 12; d >= 6 && !walking; --d)
            walking = s.game().walk_to_cell(game::CellPos{h0.cell_x() + d, h0.cell_y(), 0}) ||
                      s.game().walk_to_cell(game::CellPos{h0.cell_x(), h0.cell_y() + d, 0});
        p.run(0.7);
        check(walking && s.game().hero().next < s.game().hero().way.size() && s.game().hero().distance > 50,
              "die Heldin läuft noch, als gespeichert wird");

        // Erwartete Werte herausschreiben.
        ex.time = s.time();
        ex.hero = s.game().hero();
        ex.states = s.game().building_states();
        ex.level = ch.level();
        ex.experience = ch.experience();
        ex.health = ch.health();
        ex.attribute_points = ch.attribute_points();
        ex.skill_points = ch.skill_points();
        ex.last_foe = ch.last_foe();
        const auto dead = std::find_if(s.population().creatures().begin(), s.population().creatures().end(),
                                       [w1](const game::Creature& c) { return c.id == w1; });
        check(dead != s.population().creatures().end() && ex.last_foe.type == uint32_t(dead->type) &&
                  ex.last_foe.defense > 0,
              "the wolf is the foe killed last");
        ex.inv = ch.inventory().snapshot();
        ex.creatures = s.population().creatures();
        ex.objects = s.population().objects();
        ex.next_id = s.population().next_id();
        ex.vars = s.interpreter().variables();
        ex.host = s.host().snapshot();
        ex.combat = cb.snapshot();
        ex.runner = s.sectors().snapshot();
        ex.brain = s.brain().snapshot();
        ex.ground = p.in->ground_items().size();
        ex.trigger_barred = p.in->triggers().find("SaveTestDoor") && p.in->triggers().find("SaveTestDoor")->barred();
        ex.quests = p.in->journal().all().size();
        std::printf(
            "     gespeichert: Stufe %d, %zu Kreaturen, %zu Objekte, %zu Variablen, %zu Bodengegenstände, "
            "Kampfzustände %zu, "
            "Läufer aktiv %zu, Init gelaufen %zu\n",
            ex.level, ex.creatures.size(), ex.objects.size(), ex.vars.size(), ex.ground, ex.combat.fights.size(),
            ex.runner.active.size(), ex.runner.init_done.size());
        check(ex.ground >= 1 && ex.trigger_barred && ex.quests >= 1, "Interaktion hat Zustand zum Speichern");
        buf = interact::save_game(s, *p.in);
        std::printf("     Spielstand: %zu Byte\n", buf.size());
    }
    check(buf.size() > 1000, "Spielstand ist nicht leer");

    const game::SaveHeader hd = game::read_save_header(ByteView(buf.data(), buf.size()));
    check(hd.valid && hd.hero_class == 1 && hd.name == "Testheldin" && hd.level == ex.level &&
              hd.play_time == ex.time && hd.seed == kSeed && !hd.underworld && hd.difficulty == 0,
          "Kopf: Klasse, Name, Stufe, Spielzeit, Startwert");

    Play q(game_dir);
    game::GameSession& s = *q.s;
    const size_t fresh_creatures = s.population().creatures().size();
    check(s.time() == 0 && s.character().level() == 1, "die zweite Sitzung ist frisch");
    std::string err;

    // ---- Kaputte Puffer: Fehler, Sitzung bleibt wie sie ist ------------------------------------------------------
    const std::vector<uint8_t> before = game::save_session(s);
    auto unchanged = [&](const char* what) {
        check(game::save_session(s) == before, std::string("Sitzung unverändert nach: ") + what);
    };
    {
        const size_t lens[] = {0,
                               1,
                               3,
                               4,
                               7,
                               8,
                               31,
                               32,
                               40,
                               100,
                               1000,
                               buf.size() / 2,
                               buf.size() - 13,
                               buf.size() - 12,
                               buf.size() - 8,
                               buf.size() - 4,
                               buf.size() - 1};
        int rejected = 0;
        for (size_t n : lens) {
            err.clear();
            const bool ok = game::load_session_state(s, ByteView(buf.data(), n), &err);
            if (!ok && !err.empty()) ++rejected;
        }
        check(rejected == int(sizeof(lens) / sizeof(lens[0])), "abgeschnittene Puffer: jedes Mal false mit Meldung");
        unchanged("Abschneiden");
        // Jede dritte Länge im Kopf und am Ende dicht, sonst grob.
        int ok_count = 0;
        for (size_t n = 0; n < buf.size(); n += (n < 200 || n + 200 > buf.size()) ? 1 : 997) {
            err.clear();
            if (game::load_session_state(s, ByteView(buf.data(), n), &err)) ++ok_count;
        }
        check(ok_count == 0, "kein abgeschnittener Puffer wird angenommen");
        unchanged("Abschneiden, viele Längen");
    }
    {
        // Einzelne Bytes kippen: die Prüfsumme muss es erkennen.
        int detected = 0, tries = 0;
        for (size_t pos = 0; pos < buf.size(); pos += buf.size() / 61 + 1) {
            std::vector<uint8_t> b = buf;
            b[pos] ^= 0x5A;
            ++tries;
            err.clear();
            if (!game::load_session_state(s, ByteView(b.data(), b.size()), &err) && !err.empty()) ++detected;
        }
        check(detected == tries, fmt("gekippte Bytes: %d von %d erkannt", detected, tries));
        unchanged("gekippte Bytes");
    }
    {
        // Mit neu gerechneter Prüfsumme: Längen und Zahlen im Inneren verfälscht. Ob ein Wert noch gültig ist, hängt
        // vom Wert ab; verlangt wird: kein Absturz, kein Speicherfressen, und bei false bleibt die Sitzung wie sie war.
        uint32_t rnd = 12345;
        int failed = 0, accepted = 0, reload_failed = 0, no_message = 0, changed = 0;
        std::vector<uint8_t> ref = game::save_session(s);
        for (int k = 0; k < 60; ++k) {
            std::vector<uint8_t> b = buf;
            rnd = rnd * 214013u + 2531011u;
            const size_t pos = 40 + (rnd >> 8) % (b.size() - 12 - 40);
            rnd = rnd * 214013u + 2531011u;
            b[pos] = (k % 3 == 0) ? 0xFF : uint8_t(rnd >> 16);
            if (k % 3 == 0 && pos + 1 < b.size() - 12) b[pos + 1] = 0xFF;
            fix_crc(b);
            err.clear();
            if (game::load_session_state(s, ByteView(b.data(), b.size()), &err)) {
                ++accepted;
                if (!game::load_session_state(s, ByteView(buf.data(), buf.size()), &err)) ++reload_failed;
                ref = game::save_session(s);
            } else {
                ++failed;
                if (err.empty()) ++no_message;
                if (game::save_session(s) != ref) ++changed;
            }
        }
        std::printf("     verfälschte Puffer mit Prüfsumme: %d abgelehnt, %d als gültiger Wert gelesen\n", failed,
                    accepted);
        check(failed > 0, "verfälschte Längen und Aufzählungen werden abgelehnt");
        check(no_message == 0 && changed == 0 && reload_failed == 0,
              fmt("abgelehnte Puffer: immer mit Meldung (%d ohne), Sitzung unverändert (%d verändert), Original lädt "
                  "wieder (%d Fehler)",
                  no_message, changed, reload_failed));
        // Original wieder in den Ausgangszustand bringen: die Sitzung ist jetzt auf dem Stand des Originals.
        check(game::load_session_state(s, ByteView(buf.data(), buf.size()), &err), "Original lädt: " + err);
    }
    {
        // Andere Heldenwahl im Kopf (Klasse 2 statt 1), Prüfsumme stimmt.
        std::vector<uint8_t> b = buf;
        b[8] = 2;
        fix_crc(b);
        err.clear();
        check(!game::load_session_state(s, ByteView(b.data(), b.size()), &err) &&
                  err.find("Heldenwahl") != std::string::npos,
              "Spielstand einer anderen Klasse wird abgelehnt");
    }

    // ---- Laden --------------------------------------------------------------------------------------------------
    err.clear();
    check(interact::load_game(s, *q.in, ByteView(buf.data(), buf.size()), &err), "Spielstand lädt: " + err);

    // Held
    const game::Hero& h = s.game().hero();
    check(h.x == ex.hero.x && h.y == ex.hero.y && h.floor == ex.hero.floor && h.on_stairs == ex.hero.on_stairs &&
              h.dir_x == ex.hero.dir_x && h.dir_y == ex.hero.dir_y && h.gait == ex.hero.gait &&
              h.way.size() == ex.hero.way.size() && h.next == ex.hero.next && h.clip_time == ex.hero.clip_time &&
              h.distance == ex.hero.distance && h.building == ex.hero.building,
          "Held: Lage, Ebene, Richtung, Gangart, Weg und Schritt gleich");
    check(s.game().building_states() == ex.states, "Gebäudezustände gleich");
    check(s.time() == ex.time, "Spielzeit gleich");
    check(s.host().has_start() == ex.host.start_found, "Startposition gleich");

    // Charakter und Inventar
    game::HeroCharacter& ch = s.character();
    check(ch.level() == ex.level && ch.experience() == ex.experience && ch.health() == ex.health &&
              ch.attribute_points() == ex.attribute_points && ch.skill_points() == ex.skill_points,
          "Charakter: Stufe, Erfahrung, Leben, Punkte gleich");
    check(ch.last_foe().type == ex.last_foe.type && ch.last_foe().defense == ex.last_foe.defense,
          "the foe killed last is kept");
    const game::InventorySnapshot inv = ch.inventory().snapshot();
    bool items_ok = inv.gold == ex.inv.gold && inv.next_id == ex.inv.next_id &&
                    inv.backpack.size() == ex.inv.backpack.size() && inv.worn.size() == ex.inv.worn.size() &&
                    inv.has_held == ex.inv.has_held;
    for (size_t i = 0; items_ok && i < inv.backpack.size(); ++i)
        items_ok = inv.backpack[i].x == ex.inv.backpack[i].x && inv.backpack[i].y == ex.inv.backpack[i].y &&
                   same_item(inv.backpack[i].item, ex.inv.backpack[i].item);
    for (size_t i = 0; items_ok && i < inv.worn.size(); ++i)
        items_ok = inv.worn[i].slot == ex.inv.worn[i].slot && same_item(inv.worn[i].item, ex.inv.worn[i].item);
    if (items_ok && inv.has_held) items_ok = same_item(inv.held, ex.inv.held);
    check(items_ok, "Inventar: Gold, Rucksack mit Zellen, Ausrüstung, gehaltener Gegenstand mit allen Werten gleich");
    check(inv.gold >= 1234, "Gold bleibt erhalten (mindestens die 1.234 des Tests)");
    check(ch.inventory().held() != 0 && ch.max_health() > 0, "Gegenstand am Zeiger, Kampfwerte neu gerechnet");
    bool found_socket = false;
    for (const auto& pi : inv.backpack)
        if (pi.item.name_key == 0x80000123u && pi.item.socketed.size() == 1 &&
            pi.item.socketed[0].bonus_value[0] == 12 && pi.item.values.bonus_value[2] == -5 &&
            pi.item.values.price == 777)
            found_socket = true;
    check(found_socket, "Schwert mit Sockel, Namensschlüssel und Bonus kommt unverändert zurück");

    // Population
    const game::Population& pop = s.population();
    check(pop.next_id() == ex.next_id, "nächste Kennung gleich");
    check(pop.creatures().size() == ex.creatures.size() && pop.objects().size() == ex.objects.size(),
          fmt("Population: %zu Kreaturen und %zu Objekte (frische Sitzung hatte %zu Kreaturen)", pop.creatures().size(),
              pop.objects().size(), fresh_creatures));
    bool pop_ok = pop.creatures().size() == ex.creatures.size();
    for (size_t i = 0; pop_ok && i < ex.creatures.size(); ++i)
        pop_ok = same_creature(pop.creatures()[i], ex.creatures[i]);
    check(pop_ok, "alle Kreaturen Feld für Feld gleich (Kennung, Lage, Ziel, Weg, Zustand)");
    bool obj_ok = pop.objects().size() == ex.objects.size();
    for (size_t i = 0; obj_ok && i < ex.objects.size(); ++i) obj_ok = same_object(pop.objects()[i], ex.objects[i]);
    check(obj_ok, "alle Objekte Feld für Feld gleich");
    check(ex.creatures.size() != fresh_creatures || ex.next_id != 0, "Zustand unterscheidet sich vom frischen Laden");

    // Kampf
    const game::CombatSnapshot cs = s.combat().snapshot();
    check(cs.fights.size() == ex.combat.fights.size() && cs.random_state == ex.combat.random_state &&
              cs.time == ex.combat.time && cs.hero.phase == ex.combat.hero.phase &&
              cs.hero.deaths == ex.combat.hero.deaths && cs.hero.weapon_type == ex.combat.hero.weapon_type &&
              cs.stats.kills == ex.combat.stats.kills && cs.stats.hero_hits == ex.combat.stats.hero_hits &&
              cs.stats.damage_dealt == ex.combat.stats.damage_dealt,
          "Kampf: Zufall, Zeit, Zähler, Ablauf des Helden gleich");
    check(cs.hero.survived > 0 && cs.hero.survived == ex.combat.hero.survived, "time in combat stance (SURV)");
    bool fights_ok = cs.fights.size() == ex.combat.fights.size();
    for (size_t i = 0; fights_ok && i < cs.fights.size(); ++i) {
        const game::CreatureFight& a = cs.fights[i];
        const game::CreatureFight& b = ex.combat.fights[i];
        fights_ok = a.id == b.id && a.level == b.level && a.health == b.health && a.phase == b.phase &&
                    a.phase_time == b.phase_time && a.block.max_health == b.block.max_health &&
                    a.block.attack == b.block.attack && a.block.defense == b.block.defense &&
                    a.block.damage_max == b.block.damage_max && a.block.champion == b.block.champion &&
                    a.regen.acc == b.regen.acc && a.fled == b.fled && a.hostile == b.hostile &&
                    a.attackable == b.attackable && a.voice == b.voice && a.size == b.size;
    }
    check(fights_ok, "Kampfzustand jeder Kreatur (Stufe, Leben, Phase, Block) gleich");
    const game::CreatureFight* fd = s.combat().fight(ex.wolf_dead);
    const game::CreatureFight* fh = s.combat().fight(ex.wolf_hurt);
    check(fd && (fd->phase == game::CreatureFight::Phase::Dying || fd->phase == game::CreatureFight::Phase::Dead),
          "der getötete Wolf ist nach dem Laden noch tot");
    check(fh && fh->health == ex.wolf_hurt_health && fh->phase != game::CreatureFight::Phase::Dead,
          "der verwundete Wolf behält sein Leben");

    // Skript und Host
    const auto& vars = s.interpreter().variables();
    bool vars_ok = vars.size() == ex.vars.size();
    for (size_t i = 0; vars_ok && i < vars.size(); ++i)
        vars_ok = vars[i].name == ex.vars[i].name && vars[i].value == ex.vars[i].value;
    check(vars_ok && !vars.empty(), fmt("Skriptvariablen gleich (%zu)", vars.size()));
    int32_t v = 0;
    check(
        s.interpreter().get_var("savetestvar", v) && v == 4242 && s.interpreter().get_var("SaveTestZwei", v) && v == -7,
        "eigene Skriptvariablen mit Namen abfragbar");
    const game::HostSnapshot hs = s.host().snapshot();
    check(hs.seed == ex.host.seed && hs.gold == ex.host.gold && hs.experience == ex.host.experience &&
              hs.log == ex.host.log && hs.quest_states == ex.host.quest_states &&
              hs.spawn_values.size() == ex.host.spawn_values.size() && hs.origin == ex.host.origin &&
              hs.sx == ex.host.sx && hs.sy == ex.host.sy && hs.start.x == ex.host.start.x,
          "Host: Zufall, Zähler, Questlog, Questzustände, Spawnwerte gleich");
    const game::RunnerSnapshot rs = s.sectors().snapshot();
    check(rs.cx == ex.runner.cx && rs.cy == ex.runner.cy && rs.active == ex.runner.active &&
              rs.pending == ex.runner.pending && rs.init_done == ex.runner.init_done,
          "Sektorläufer: Mitte, betretene, ausstehende und initialisierte Sektoren gleich");
    const game::CreatureBrain::Snapshot bs = s.brain().snapshot();
    check(bs.seed == ex.brain.seed && bs.tick_acc == ex.brain.tick_acc && bs.look_acc == ex.brain.look_acc,
          "Zufall und Takte der Kreaturen-KI gleich");

    // Interaktion
    check(q.in->ground_items().size() == ex.ground, "Bodengegenstände gleich in der Zahl");
    bool ground_ok = false;
    for (const interact::GroundItem& g : q.in->ground_items())
        if (g.item.values.price == 4321 && g.item.values.damage_max[1] == 99 && g.item.level == 12 && g.item.made)
            ground_ok = true;
    check(ground_ok, "Beute am Boden mit ihrem Wertesatz");
    const interact::ScriptTrigger* tr = q.in->triggers().find("SaveTestDoor");
    check(tr && tr->barred(), "Auslöser bleibt gesperrt");
    check(q.in->journal().all().size() == ex.quests && q.in->journal().find(9001) &&
              q.in->journal().find(9001)->title_key == text_of_quest && q.in->journal().find(9001)->entered(),
          "Questbuch: Quest 9001 angenommen mit Titel");

    // Zweites Speichern ergibt denselben Puffer: kein Feld wird vergessen.
    const std::vector<uint8_t> again = interact::save_game(s, *q.in);
    check(again == buf, fmt("zweites Speichern gleich dem ersten (%zu zu %zu Byte)", again.size(), buf.size()));
    if (again != buf) {
        size_t d = 0;
        while (d < again.size() && d < buf.size() && again[d] == buf[d]) ++d;
        std::printf("     erster Unterschied bei Byte %zu\n", d);
    }

    // Zusatzabschnitte: unbekannte werden übersprungen oder zurückgegeben.
    {
        game::SaveSection z;
        z.tag = game::save_tag('Z', 'Z', 'Z', 'Z');
        z.data = {1, 2, 3};
        const std::vector<uint8_t> withz = game::save_session(s, {z});
        std::vector<game::SaveSection> got;
        check(game::load_session_state(s, ByteView(withz.data(), withz.size()), &err, &got) && got.size() == 1 &&
                  got[0].tag == z.tag && got[0].data == z.data,
              "unbekannter Abschnitt wird zurückgegeben");
        check(game::load_session_state(s, ByteView(withz.data(), withz.size()), &err),
              "unbekannter Abschnitt wird übersprungen");
    }

    // Weiterspielen: keine neuen Kennungen, keine doppelten, die Sektorfunktionen laufen nicht noch einmal.
    const size_t living = s.population().living_creatures();
    const uint32_t next_before = s.population().next_id();
    q.run(2.0);
    std::set<uint32_t> ids;
    bool dup = false;
    for (const game::Creature& c : s.population().creatures()) dup = dup || !ids.insert(c.id).second;
    for (const game::WorldObject& o : s.population().objects()) dup = dup || !ids.insert(o.id).second;
    check(!dup, "nach dem Laden und Weiterspielen keine doppelte Kennung");
    check(s.population().next_id() == next_before && s.population().living_creatures() <= living,
          fmt("Weiterspielen erzeugt nichts Neues (Kreaturen %zu -> %zu)", living, s.population().living_creatures()));
    check(s.sectors().snapshot().init_done == ex.runner.init_done,
          "Init-Funktionen laufen nach dem Laden nicht noch einmal");
}
