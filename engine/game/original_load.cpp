#include "game/original_load.h"

#include <exception>
#include <map>
#include <set>

#include "game/combat.h"
#include "game/hero_character.h"
#include "game/horses.h"
#include "game/original_creatures.h"
#include "game/session.h"
#include "gamedata/gamedata.h"
#include "script/interpreter.h"
#include "script/script_tree.h"

namespace sacred::game {
namespace {

// Held aus den Werten und Gegenständen des Stands, wie aus einer Heldendatei gebaut; dazu der Gegenstand am Zeiger.
HeroCharacter::Restore make_character(const GameData& gd, const OriginalHero& h, std::vector<std::string>& notes) {
    const HeroCharacter made(gd, h.data, h.data.summary.name);
    HeroCharacter::Restore r;
    r.sheet = made.sheet();
    r.arts = made.arts();
    r.combos = made.combos();
    r.art_bar = made.art_bar();
    r.attribute_points = made.attribute_points();
    r.skill_points = made.skill_points();
    r.skills_to_learn = made.skills_to_learn();
    r.health = h.health;
    r.last_foe = h.last_foe;
    r.hardcore = made.hardcore();
    r.inventory = made.inventory();
    if (h.held && !r.inventory.item(h.held)) {
        for (const HeroItem& item : h.data.items) {
            if (item.object_id != h.held) continue;
            InventorySnapshot snap = r.inventory.snapshot();
            snap.held = make_inventory_item(gd, item.type, &item.values);
            snap.held.id = item.object_id;
            snap.held.name_key = item.name_key;
            snap.held.socketed = item.socketed;
            snap.has_held = true;
            HeroInventory with_held = r.inventory;
            if (with_held.restore(snap))
                r.inventory = std::move(with_held);
            else
                notes.push_back("Gegenstand am Zeiger nicht übernommen");
            break;
        }
    }
    size_t expected = 0;
    for (const uint32_t id : h.data.stats.equipment) expected += id != 0;
    expected += h.data.backpack.cells.size() + (h.held != 0);
    if (r.inventory.items().size() < expected)
        notes.push_back(std::to_string(expected - r.inventory.items().size()) + " Gegenstände nicht übernommen");
    return r;
}

// Questflags, erledigte Funktionen und Variablen; ohne Skripte auszuführen. Nur wenn die Tabellen des Stands zum
// Skriptbaum passen (Mods oder eine andere Fassung der Skripte tun das nicht).
void apply_quests(GameSession& s, const OriginalQuestState& q, std::vector<std::string>& notes) {
    if (!q.valid) return;  // schon gemeldet
    script::Interpreter& in = s.interpreter();
    const script::Vectoren& v = s.tree().vectoren();
    if (q.function_count != in.function_count() || q.quests.size() != in.quest_count()) {
        notes.push_back("Queststand passt nicht zum Skriptbaum (Zahl der Funktionen oder Quests)");
        return;
    }
    for (size_t i = 0; i < q.quests.size(); ++i)
        if (v.quests[i].id != q.quests[i].id) {
            notes.push_back("Queststand passt nicht zum Skriptbaum (andere Quests)");
            return;
        }
    for (const OriginalQuestState::Done& d : q.done)
        if (d.index >= v.functions.size() || !script::iequals(v.functions[d.index].name, d.name)) {
            notes.push_back("Queststand passt nicht zum Skriptbaum (andere Funktionen)");
            return;
        }
    for (const OriginalQuestState::Variable& var : q.variables)
        if (!var.name.empty()) in.set_var(var.name, var.value);
    script::Interpreter::StateSnapshot snap = in.snapshot();
    for (size_t i = 0; i < q.quests.size(); ++i) snap.quest_flags[i] = q.quests[i].flags;
    // Nur dazunehmen, nie zurücksetzen: was die frische Sitzung schon erledigt hat, hat der Stand auch hinter sich.
    for (const OriginalQuestState::Done& d : q.done) snap.done[d.index] = 1;
    in.restore(std::move(snap));
}

// Sektoren, deren Init im Original gelaufen ist: ihre Kreaturen, Objekte, Türen und Flächen gehören zum Stand.
void run_saved_inits(GameSession& s, const OriginalWorld& w) {
    if (!w.valid) return;
    const std::set<uint32_t> ids(w.init_sectors.begin(), w.init_sectors.end());
    const SectorArchive& archive = s.store().archive();
    for (uint32_t r = 0; r < archive.count(); ++r) {
        const SectorKey& k = archive.key(r);
        if (!ids.count(k.id)) continue;
        s.sectors().run_init(k.x, k.y);
        // Ein später Stand hat Hunderte solcher Sektoren: ihr Gelände nicht alles im Speicher halten.
        s.store().trim(k.x - 1, k.y - 1, k.x + 1, k.y + 1);
    }
}

// Aufgedeckte Karte und betretene Sektoren des Stands.
void apply_map(GameSession& s, const OriginalWorld& w) {
    if (!w.valid) return;
    std::map<uint32_t, const OriginalSectorMap*> ids;
    for (const OriginalSectorMap& m : w.maps) ids[m.id] = &m;
    s.explored().clear_sectors();
    const SectorArchive& archive = s.store().archive();
    for (uint32_t r = 0; r < archive.count(); ++r) {
        const SectorKey& k = archive.key(r);
        const auto it = ids.find(k.id);
        if (it == ids.end()) continue;
        ExploredMap::Sector sector;
        sector.bits = it->second->bits;
        sector.entered = it->second->entered;
        s.explored().set_sector(k.x, k.y, sector);
    }
}

}  // namespace

bool apply_original_save(GameSession& s, const OriginalSave& save, std::vector<std::string>& notes,
                         std::string* error) {
    auto fail = [error](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    if (!s.loaded() || !s.has_character()) return fail("Die Sitzung ist nicht geladen");
    const HeroChoice& choice = s.config().hero;
    if (choice.hero_class != save.info.hero_class || choice.underworld != save.info.underworld)
        return fail("Der Spielstand gehört zu einer anderen Heldenklasse oder einem anderen Feldzug");

    const OriginalHero& h = save.hero;
    HeroCharacter::Restore character;
    try {
        character = make_character(s.data(), h, notes);
    } catch (const std::exception& e) {
        return fail(e.what());
    }
    s.character().restore(std::move(character));
    apply_map(s, save.world);
    if (s.character().max_health() != h.max_health)
        notes.push_back("Höchstes Leben " + std::to_string(s.character().max_health()) + " statt " +
                        std::to_string(h.max_health) + " wie im Original");

    // Quests vor den Sektoren: deren Funktionen lesen Variablen und Flags.
    apply_quests(s, save.quests, notes);

    Game& g = s.game();
    const CellPos cell{unit_to_cell(h.x), unit_to_cell(h.y), h.floor};
    g.place_hero(cell);
    Hero hero = g.hero();
    if (hero.floor != h.floor) notes.push_back("Ebene " + std::to_string(h.floor) + " nicht gefunden");
    hero.x = h.x;
    hero.y = h.y;
    if (h.dir_x != 0 || h.dir_y != 0) hero.dir_x = h.dir_x, hero.dir_y = h.dir_y;
    g.restore(hero, g.building_states());
    if (s.config().sector_functions) {
        run_saved_inits(s, save.world);
        s.sectors().set_center(cell.x >> 6, cell.y >> 6);
        s.run_pending_sectors();
        // Noch einmal: was Init-Funktionen an Variablen und Flags ändern, steckt im Stand schon drin.
        std::vector<std::string> again;
        apply_quests(s, save.quests, again);
        apply_original_creatures(s, save.world, save.quests, notes);
        s.kept().restore({});  // what the start of the session left behind is not part of the save
        s.region_kills().restore({});
        // Teleport, Filme und Töne aus diesen Skriptläufen gelten nicht: das alles liegt vor dem Speichern.
        CellPos dropped;
        s.host().take_hero_teleport(dropped);
        s.host().take_movies();
        s.host().take_sounds();
    }
    s.horses().reset();
    if (h.riding) {
        // Der Held ritt: das Original steuert das Pferd. Es entsteht neu unter ihm (Klasse und Stufe sind im Stand
        // nicht gelesen, docs/module-horses.md).
        if (s.horses().restore_original_mount(int32_t(h.horse_type)))
            notes.push_back(
                "Das Pferd entsteht neu unter dem Helden (Klasse 1, Stufe 1): sein Stand ist nicht gelesen");
        else
            notes.push_back("Das Pferd fehlt: der Held steht zu Fuß");
    }

    if (h.health <= 0) s.combat().lay_hero_dead();

    // Uhr: die Sitzung beginnt um 08:00 und zählt 24 Spielsekunden je Sekunde (app, docs/re/daynight.md).
    const int minutes = save.info.calendar.hour * 60 + save.info.calendar.minute;
    s.restore_time(double((minutes - 480 + 1440) % 1440) * 60.0 / 24.0);
    return true;
}

}  // namespace sacred::game
