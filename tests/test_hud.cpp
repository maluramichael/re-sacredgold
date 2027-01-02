// Spieloberfläche (engine/hud) und Inventar des Helden (engine/game/hero_inventory, hero_character): Layout der
// Leiste, des Inventars, der Ausrüstung und des Statistikfensters in mehreren Auflösungen (Klickpunkte treffen ihr
// Ziel), Logik des Inventars ohne Spieldaten (Ablegen, Tauschen, Anlegen, Anforderungen, Hände), Held aus der
// Vorlage mit Werten gleich engine/rules, Ablauf der Oberfläche ohne Fenster, Bilder der Gegenstände.
// Spieltexte stehen nicht im Quelltext (nur Kennungen); Namen erscheinen höchstens auf der Konsole.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <string>

#include "assets/texture.h"
#include "assets/vfs.h"
#include "check.h"
#include "core/file.h"
#include "core/image_file.h"
#include "game/combo_master.h"
#include "game/hero_character.h"
#include "game/hero_inventory.h"
#include "game/session.h"
#include "gamedata/gamedata.h"
#include "gfx/viewport.h"
#include "hud/hero_item_sink.h"
#include "hud/hud.h"
#include "hud/hud_images.h"
#include "hud/hud_layout.h"
#include "hud/hud_text.h"
#include "hud/item_pictures.h"
#include "model/mdl.h"
#include "model/render.h"
#include "rules/character.h"
#include "ui/font.h"
#include "ui/key_binds.h"
#include "ui/ui.h"

using namespace sacred;
using sacred::test::check;

namespace {

std::string fmt(const char* f, double a = 0, double b = 0, double c = 0) {
    char buf[256];
    std::snprintf(buf, sizeof(buf), f, a, b, c);
    return buf;
}

const GameData& game_data(const std::string& game_dir) {
    static std::unique_ptr<GameData> g;
    if (!g) {
        Vfs vfs(game_dir, "");
        g = std::make_unique<GameData>(GameData::load(vfs));
    }
    return *g;
}

// Gegenstand ohne Spieldaten für die Logik.
game::InventoryItem thing(uint32_t type, int category, int w, int h, int weapon_kind = 0) {
    game::InventoryItem it;
    it.type = type;
    it.category = category;
    it.weapon_kind = weapon_kind;
    it.size.width = uint8_t(w);
    it.size.height = uint8_t(h);
    it.values.type = type;
    return it;
}

rules::RequirementInput seraphim(int level = 1) {
    rules::RequirementInput in;
    in.hero_class = rules::kSeraphim;
    in.level = level;
    in.attributes = {20, 20, 20, 20, 20, 20};
    return in;
}

const int kRes[][2] = {{1024, 768}, {1920, 1080}, {3840, 2160}, {2560, 1080}, {1280, 1024}};

}  // namespace

// Layout: jedes benannte Ziel der Oberfläche liegt in jeder Auflösung auf dem Schirm und führt zurück auf sein
// virtuelles Rechteck; Werte der Leiste wie in OpenSacred interface.md gemessen.
SACRED_TEST(hud_layout_clicks) {
    using namespace hud;
    check(bar_slots(1) == 1 && bar_slots(2) == 2 && bar_slots(7) == 2 && bar_slots(8) == 3 && bar_slots(16) == 4 &&
              bar_slots(29) == 4 && bar_slots(30) == 5 && bar_slots(216) == 5,
          "Plätze je Seite nach Stufe: 1, 2 ab 2, 3 ab 8, 4 ab 16, 5 ab 30 (Tabelle 0x95703C)");
    check(weapon_slot(0, 1).x == 328 && art_slot(0).x == 640 && weapon_slot(0, 1).y == 691,
          "Stufe 1: Waffenplatz bei (328, 691), Kunstplatz bei (640, 691) (am Bild gemessen)");
    RailPiece rail[16];
    const int nr = rail_pieces(1, 7, rail, 16);
    check(nr == 3 && rail[0].image == 5 && rail[0].x == 296 && rail[1].image == 8 && rail[1].x == 634 &&
              rail[2].x == 570 && (rail[2].image == 9 || rail[2].image == 10),
          "Schiene bei n = 1: Enden 5 bei x 296 und 8 bei x 634, ein Mittelstück bei 570, links keins");
    check(ring_grey_rows(1.0f) == 11 && ring_grey_rows(0.0f) == 108 && ring_grey_rows(0.5f) == 59,
          "Lebensring: die Spange (11 Zeilen) ist immer grau, leer ganz grau, halb 59 Zeilen");
    check(exp_fill_width(0) == 0 && exp_fill_width(1) == 73 && exp_fill_width(0.5f) == 36,
          "Erfahrungsfüllung floor(73 e)");
    check(held_offset(1) == 0 && held_offset(2) == 16 && held_offset(3) == 32 && held_offset(4) == 32,
          "Versatz des gehaltenen Gegenstands: 8 w gerade, 16 w - 16 ungerade (0x655580)");
    // Ausrüstung: Plätze je Klasse überlappen sich nicht und liegen im Fenster; die Klasse hat genau die Plätze
    // von rules::class_has_slot (ohne Hände und Pferd).
    int bad = 0;
    for (int cls : {1, 2, 3, 4, 5, 6, 8, 9}) {
        for (int s = 0; s < 18; ++s) {
            const RectF a = equip_slot(cls, s);
            const bool has = s != 12 && s != 13 && rules::class_has_slot(cls, s);
            if ((a.w > 0) != has) ++bad;
            if (a.w <= 0) continue;
            if (a.x < kEquipmentWindow.x || a.y < kEquipmentWindow.y || a.x + a.w > kEquipmentWindow.x + 256 ||
                a.y + a.h > kEquipmentWindow.y + 256)
                ++bad;
            for (int t = s + 1; t < 18; ++t) {
                const RectF b = equip_slot(cls, t);
                if (b.w > 0 && a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h) ++bad;
            }
        }
    }
    check(bad == 0,
          fmt("Ausrüstungsplätze aller Klassen: im Fenster, ohne Überlappung, wie class_has_slot (%g Fehler)", bad));
    // Klickpunkte in fünf Auflösungen.
    int miss = 0, outside = 0;
    for (const auto& res : kRes) {
        const UiScale us = make_ui_scale(res[0], res[1]);
        auto on_screen = [&](float x, float y) { return x >= 0 && y >= 0 && x < float(res[0]) && y < float(res[1]); };
        float x = 0, y = 0;
        for (const char* t : {"inventory", "options", "map", "book", "collect", "weapon", "art", "close", "header",
                              "portrait", "potion:0", "potion:4"}) {
            if (!Hud::target(t, us, 1, 1, x, y) || !on_screen(x, y)) ++outside;
        }
        // Leiste unten mittig: Knopf Inventar über dem unteren Rand, links der Mitte.
        Hud::target("inventory", us, 1, 1, x, y);
        if (!(y > float(res[1]) - 80 * us.scale && x < float(res[0]) * 0.5f)) ++miss;
        // Zellen: der Mittelpunkt jeder Zelle führt auf genau diese Zelle zurück.
        for (int cy = 0; cy < 8; ++cy)
            for (int cx = 0; cx < 20; ++cx) {
                Hud::target("cell:" + std::to_string(cx) + ":" + std::to_string(cy), us, 1, 1, x, y);
                float vx = 0, vy = 0;
                to_panel(us, Panel::Backpack, x, y, vx, vy);
                int gx = -1, gy = -1;
                if (!grid_cell_at(vx, vy, gx, gy) || gx != cx || gy != cy || !on_screen(x, y)) ++miss;
            }
        // Ausrüstung der Seraphim und des Zwergs: Mittelpunkt liegt im eigenen Rahmen.
        for (int cls : {1, 8})
            for (int s = 0; s < 18; ++s) {
                const RectF r = equip_slot(cls, s);
                if (r.w <= 0) continue;
                if (!Hud::target("slot:" + std::to_string(s), us, cls, 1, x, y) ||
                    !panel_contains(us, Panel::Equipment, r, x, y))
                    ++miss;
            }
        // Leiste bleibt am unteren Rand (Anker unten), Bildnis oben rechts.
        float px = 0, py = 0;
        panel_center(us, Panel::Column, kPortrait, px, py);
        if (!(px > float(res[0]) - 100 * us.scale && py < 120 * us.scale)) ++miss;
    }
    check(
        miss == 0 && outside == 0,
        fmt("fünf Auflösungen: Ziele auf dem Schirm (%g außerhalb), Zellen und Plätze treffen sich selbst (%g Fehler)",
            outside, miss));
    float ox = 0, oy = 0;
    check(!Hud::target("cell:20:0", make_ui_scale(1920, 1080), 1, 1, ox, oy) &&
              !Hud::target("slot:4", make_ui_scale(1920, 1080), 1, 1, ox, oy) &&
              !Hud::target("unbekannt", make_ui_scale(1920, 1080), 1, 1, ox, oy),
          "kein Ziel: Zelle außerhalb, Handschuhe der Seraphim, unbekannter Name");
}

// Fenster stoßen nie aneinander: Statistik und Ausrüstung bilden eine Spalte (kein Spalt, keine Überdeckung),
// der Rucksack liegt weder über ihnen noch über der Leiste, und alles bleibt im Bild. Bei 1440 Zeilen braucht der
// ganzzahlige Faktor 2 genau 1536 virtuelle Zeilen: ein unten verankertes Fenster schob sich unter die Gold-Zeile.
namespace {

bool rects_apart(const RectF& a, const RectF& b) {
    return a.x + a.w <= b.x + 0.5f || b.x + b.w <= a.x + 0.5f || a.y + a.h <= b.y + 0.5f || b.y + b.h <= a.y + 0.5f;
}

bool rect_on_screen(const RectF& a, int w, int h) {
    return a.x >= -0.5f && a.y >= -0.5f && a.x + a.w <= float(w) + 0.5f && a.y + a.h <= float(h) + 0.5f;
}

bool hud_windows_clear(const UiScale& us) {
    using namespace hud;
    const int w = us.screen_w, h = us.screen_h;
    const RectF st = us.place(kStatsWindow, panel_anchor(Panel::Stats));
    const RectF eq = us.place(kEquipmentWindow, panel_anchor(Panel::Equipment));
    const RectF bag = us.place(kBackpackWindow, panel_anchor(Panel::Backpack));
    const RectF bar = us.place(RectF{384, 676, 256, 92}, panel_anchor(Panel::Bar));
    const bool column = std::fabs(eq.y - (st.y + st.h)) < 0.5f && std::fabs(eq.x - st.x) < 0.5f;
    const bool apart = rects_apart(bag, st) && rects_apart(bag, eq) && rects_apart(bag, bar);
    const bool shown =
        rect_on_screen(st, w, h) && rect_on_screen(eq, w, h) && rect_on_screen(bag, w, h) && rect_on_screen(bar, w, h);
    return column && apart && shown;
}

}  // namespace

SACRED_TEST(hud_layout_no_overlap) {
    const int res[][2] = {{1024, 768},  {1280, 1024}, {1600, 900},  {1920, 1080}, {2560, 1080},
                          {2560, 1440}, {2576, 1449}, {3440, 1440}, {3840, 2160}};
    int bad = 0;
    for (const auto& r : res) {
        for (const bool whole : {true, false})
            if (!hud_windows_clear(make_ui_scale(r[0], r[1], 1024, 768, whole))) ++bad;
    }
    check(bad == 0,
          fmt("neun Auflösungen, ganzzahlig und gebrochen: Statistik über Ausrüstung ohne Spalt, Rucksack frei, "
              "alles im Bild (%g Fehler)",
              bad));
}

// Inventar ohne Spieldaten: Raster, Zeiger, Tausch, Anlegen mit Anforderungen, Hände, Rechtsklick, Gold.
// Sortierknopf: Kategorien in der Reihenfolge des Originals (Rune, Ring, Trank, Rüstung), darin große zuerst; Zeilen
// oder Spalten füllen die Plätze.
SACRED_TEST(hud_inventory_sort) {
    game::HeroInventory inv(rules::kSeraphim);
    const uint32_t armour = inv.add_item(thing(4004, rules::cat::Armour, 2, 3));
    const uint32_t potion = inv.add_item(thing(5171, rules::cat::Potion, 1, 1));
    const uint32_t big = inv.add_item(thing(5172, rules::cat::Potion, 1, 2));
    const uint32_t ring = inv.add_item(thing(6001, rules::cat::Ring, 1, 1));
    const uint32_t rune = inv.add_item(thing(6002, rules::cat::Rune, 1, 1));
    const uint32_t r0 = inv.revision();
    const bool by_rows = true, by_columns = false;
    check(inv.sort_backpack(by_rows) && inv.revision() > r0, "Sortieren nach Zeilen gelingt");
    auto cell = [&](uint32_t id) {
        const rules::GridItem* g = inv.backpack().find(id);
        return g ? g->y * 100 + g->x : -1;
    };
    check(cell(rune) == 0 && cell(ring) == 1 && cell(big) == 2 && cell(potion) == 3 && cell(armour) == 4,
          "Zeilen: Rune, Ring, großer Trank, kleiner Trank, Rüstung von links nach rechts");
    check(inv.sort_backpack(by_columns), "Sortieren nach Spalten gelingt");
    check(cell(rune) == 0 && cell(ring) == 100 && cell(big) == 200 && cell(potion) == 400 && cell(armour) == 500,
          "Spalten: dieselbe Reihenfolge von oben nach unten, jede Fläche belegt");
    check(inv.backpack().items().size() == 5 && inv.backpack().free_cells() == 160 - 1 - 1 - 2 - 1 - 6,
          "nichts verloren");
}

SACRED_TEST(hud_inventory_logic) {
    using game::InventoryResult;
    game::HeroInventory inv(rules::kSeraphim);
    const uint32_t r0 = inv.revision();
    const uint32_t p1 = inv.add_item(thing(5171, rules::cat::Potion, 1, 1));
    const uint32_t p2 = inv.add_item(thing(5171, rules::cat::Potion, 1, 1));
    const uint32_t sword = inv.add_item(thing(1712, rules::cat::Weapon, 1, 3, 1));
    check(p1 && p2 && sword && inv.revision() > r0, "drei Gegenstände aufgenommen, Revision steigt");
    const rules::GridItem* g1 = inv.backpack().find(p1);
    const rules::GridItem* gs = inv.backpack().find(sword);
    check(g1 && g1->x == 0 && g1->y == 0 && inv.backpack().find(p2)->y == 1 && gs && gs->x == 0 && gs->y == 2,
          "spaltenweise abgelegt: Tränke (0,0), (0,1), Schwert (0,2) bis (0,4)");
    // Zeiger: aufnehmen, ablegen frei, Tausch mit genau einem, gesperrt bei zweien.
    check(inv.pick_up(p1) == InventoryResult::Ok && inv.held() == p1 && inv.at_cell(0, 0) == 0, "Trank an den Zeiger");
    check(inv.pick_up(p2) == InventoryResult::HandFull, "zweiter Gegenstand: Zeiger belegt");
    check(inv.drop_at(5, 5) == InventoryResult::Ok && inv.held() == 0 && inv.at_cell(5, 5) == p1,
          "frei abgelegt bei (5,5)");
    check(inv.pick_up(sword) == InventoryResult::Ok, "Schwert an den Zeiger");
    uint32_t swap = 0;
    check(inv.test_drop(5, 3, &swap) == InventoryResult::Ok && swap == p1, "Schwert über dem Trank: Tausch angezeigt");
    check(inv.drop_at(5, 3) == InventoryResult::Ok && inv.held() == p1 && inv.at_cell(5, 4) == sword,
          "Tausch: Schwert liegt, Trank am Zeiger");
    check(inv.drop_at(19, 7) == InventoryResult::Ok && inv.held() == 0, "Trank in die letzte Zelle");
    check(inv.pick_up(p2) == InventoryResult::Ok && inv.test_drop(19, 7) == InventoryResult::Ok,
          "über einem: Tausch möglich");
    inv.drop_at(0, 1);
    game::InventoryItem big = thing(4004, rules::cat::Armour, 2, 3);
    const uint32_t armour = inv.add_item_at(big, 6, 3);
    check(armour != 0 && inv.add_item_at(big, 4, 3) == 0, "Rüstung 2 x 3 bei (6,3); bei (4,3) über dem Schwert nicht");
    check(inv.pick_up(p2) == InventoryResult::Ok && inv.test_drop(-1, 0) == InventoryResult::Blocked &&
              inv.drop_at(19, 8) == InventoryResult::Blocked,
          "Rand: außerhalb gesperrt");
    // Trank über Schwert (5,3..5) und Rüstung (4..5,3..5) zugleich: zwei Gegenstände, gesperrt.
    game::InventoryItem wide = thing(9999, rules::cat::Shield, 2, 1);
    inv.drop_at(0, 1);
    const uint32_t shield = inv.add_item(wide);
    check(shield && inv.pick_up(shield) == InventoryResult::Ok && inv.test_drop(5, 3) == InventoryResult::Blocked,
          "Schild 2 x 1 über Rüstung und Schwert: gesperrt (zwei Gegenstände)");
    check(inv.stow_held() == InventoryResult::Ok && inv.held() == 0, "zurück an die erste freie Stelle");
    // Anlegen: Platz, Klasse, Stufe.
    inv.pick_up(armour);
    check(inv.equip_held(rules::kHelmet, seraphim()) == InventoryResult::WrongSlot, "Rüstung passt nicht auf den Helm");
    check(inv.equip_held(rules::kArmour, seraphim()) == InventoryResult::Ok && inv.equipped(rules::kArmour) == armour &&
              inv.held() == 0,
          "Rüstung angelegt");
    game::InventoryItem gl = thing(3000, rules::cat::Gloves, 2, 1);
    const uint32_t gloves = inv.add_item(gl);
    inv.pick_up(gloves);
    check(inv.equip_held(rules::kGloves, seraphim()) == InventoryResult::WrongSlot,
          "Seraphim hat keinen Handschuhplatz (inventory.md §4)");
    inv.stow_held();
    game::InventoryItem helm = thing(3005, rules::cat::Helmet, 2, 2);
    helm.values.required_level = 5;
    const uint32_t h1 = inv.add_item(helm);
    check(inv.equip_from_backpack(h1, seraphim(1)) == InventoryResult::Level, "Helm verlangt Stufe 5: abgelehnt");
    check(inv.equip_from_backpack(h1, seraphim(5)) == InventoryResult::Ok && inv.equipped(rules::kHelmet) == h1,
          "auf Stufe 5 angelegt (Rechtsklick)");
    game::InventoryItem other = thing(3006, rules::cat::Helmet, 2, 2);
    other.values.flags = 0x2;  // nur Gladiator
    const uint32_t h2 = inv.add_item(other);
    check(inv.equip_from_backpack(h2, seraphim(5)) == InventoryResult::WrongClass,
          "Helm des Gladiators: falsche Klasse");
    other.values.flags = 0;
    other.values.required[0] = 99;
    const uint32_t h3 = inv.add_item(other);
    check(inv.equip_from_backpack(h3, seraphim(5)) == InventoryResult::Attribute, "verlangt Stärke 99: abgelehnt");
    // Rechtsklick tauscht: der alte Helm geht in die Zelle, die der neue frei machte.
    game::InventoryItem easy = thing(3007, rules::cat::Helmet, 2, 2);
    const uint32_t h4 = inv.add_item(easy);
    const rules::GridItem g4 = *inv.backpack().find(h4);
    check(inv.equip_from_backpack(h4, seraphim(5)) == InventoryResult::Ok && inv.equipped(rules::kHelmet) == h4 &&
              inv.backpack().find(h1) && inv.backpack().find(h1)->x == g4.x && inv.backpack().find(h1)->y == g4.y,
          "Helm getauscht, der alte liegt in der frei gewordenen Zelle (Ereignis 0x2C Art 3)");
    check(inv.unequip_to_backpack(rules::kHelmet) == InventoryResult::Ok && inv.equipped(rules::kHelmet) == 0 &&
              inv.place_of(h4) == game::ItemPlace::Backpack,
          "Rechtsklick auf getragenen Helm: zurück in den Rucksack");
    // Hände: Schild links, zweihändige Waffe macht die linke Hand frei.
    check(
        inv.equip_from_backpack(shield, seraphim()) == InventoryResult::Ok && inv.equipped(rules::kLeftHand) == shield,
        "Schild in die linke Hand");
    const uint32_t two = inv.add_item(thing(1726, rules::cat::Weapon, 1, 4, 2));
    check(inv.equip_from_backpack(two, seraphim()) == InventoryResult::Ok && inv.equipped(rules::kRightHand) == two &&
              inv.equipped(rules::kLeftHand) == 0 && inv.place_of(shield) == game::ItemPlace::Backpack,
          "Zweihänder rechts: Schild zurück in den Rucksack");
    const uint32_t axe = inv.add_item(thing(1750, rules::cat::Weapon, 1, 3, 3));
    check(inv.equip_from_backpack(axe, seraphim()) == InventoryResult::WrongClass,
          "Waffenart 3 nur für Gladiator und Zwerg (class_may_wield)");
    // Gold, Entfernen, Typen der Ausrüstung.
    inv.set_gold(100);
    inv.add_gold(50);
    check(inv.gold() == 150 && inv.spend_gold(40) && !inv.spend_gold(1000) && inv.gold() == 110, "Gold");
    game::InventoryItem out;
    check(inv.remove(axe, &out) && out.type == 1750 && !inv.item(axe) && inv.place_of(axe) == game::ItemPlace::None,
          "Entfernen gibt den Gegenstand heraus");
    check(inv.worn_types()[rules::kRightHand] == 1726 && inv.worn_types()[rules::kArmour] == 4004 &&
              inv.worn_values().size() == 2,
          "getragene Typen und Wertesätze in Platzreihenfolge");
    // Voller Rucksack: kein Platz.
    game::HeroInventory full(1);
    int n = 0;
    while (full.add_item(thing(5171, rules::cat::Potion, 1, 1))) ++n;
    check(n == 160 && full.add_item(thing(5171, rules::cat::Potion, 1, 1)) == 0,
          "20 x 8 = 160 Tränke, dann kein Platz");
}

// Held aus der Vorlage: Gegenstände und Werte gleich engine/rules, Ablage der Interaktion, Tooltip-Preise.
SACRED_TEST_DATA(hud_hero_template) {
    const GameData& g = game_data(game_dir);
    int ok_classes = 0;
    for (uint32_t cls : {1u, 2u, 3u, 4u, 5u, 6u, 8u, 9u}) {
        game::HeroCharacter hero(g, cls);
        const auto t = std::find_if(g.heroes.begin(), g.heroes.end(),
                                    [cls](const HeroTemplate& h) { return h.stats.hero_class == cls; });
        if (t == g.heroes.end()) continue;  // counted below
        const rules::CharacterSheet sheet = rules::sheet_from_template(*t, *g.creatures.find(cls));
        const rules::CombatBlock want = rules::compute_hero_block(rules::Balance(g.balance), *g.creatures.find(cls),
                                                                  game::hero_input_with_hands(sheet, hero.inventory()));
        const rules::CombatBlock& got = hero.block();
        const bool same = got.max_health == want.max_health && got.attack == want.attack &&
                          got.defense == want.defense && got.damage_min[0] == want.damage_min[0] &&
                          got.damage_max[0] == want.damage_max[0] && got.resistance == want.resistance &&
                          hero.health() == want.max_health;
        const hud::StatsView v = hud::stats_view(hero);
        const bool view = v.max_health == want.max_health && v.attack == int(want.attack) &&
                          v.defense == int(want.defense) && v.gold == 0 && v.level == 1 && v.next_level == 300 &&
                          v.to_next == 300 && int(v.skills.size()) == int(sheet.skills.size());
        size_t backpack = hero.inventory().backpack().items().size(), worn = hero.inventory().worn_values().size();
        std::printf(
            "     Klasse %u: Leben %d, A %d, D %d, Waffe %d-%d, Widerstand %d, Rucksack %zu, getragen %zu, "
            "Künste %zu\n",
            cls, v.max_health, v.attack, v.defense, v.damage_min, v.damage_max, v.resist_sum, backpack, worn,
            hero.arts().size());
        if (same && view && backpack == t->backpack.cells.size() && worn == sheet.equipped.size()) ++ok_classes;
    }
    check(ok_classes == 8, fmt("8 Klassen: Rucksack und Ausrüstung aus der Vorlage, Werte und Statistik gleich "
                               "compute_hero_block (%g gleich)",
                               ok_classes));
    // Genau eine Waffenfertigkeit passt zu dem, was die Seraphim hält, und nur sie ändert die Kampfwerte.
    {
        int effective = 0;
        for (const int id : {3, 4, 5, 6, 7, 13, 24}) {
            game::HeroCharacter h(g, 1);
            const rules::CombatBlock before = h.block();
            game::HeroCharacter::Restore r{h.sheet(),        h.arts(),   h.attribute_points(),
                                           h.skill_points(), h.health(), h.inventory()};
            r.sheet.skills.push_back({id, 40});
            h.restore(std::move(r));
            const rules::CombatBlock& k = h.block();
            if (k.attack != before.attack || k.attack_speed != before.attack_speed ||
                k.damage_max[0] != before.damage_max[0])
                ++effective;
        }
        check(effective == 1,
              fmt("Waffenfertigkeit zur Waffe in der Hand wirkt, die anderen nicht (%g wirken)", effective));
    }
    game::HeroCharacter sera(g, 1);
    const game::HeroInventory& inv = sera.inventory();
    const game::InventoryItem* blade = inv.item(inv.equipped(rules::kRightHand));
    check(blade && blade->type == 7901 && blade->id == 18, "Seraphim: Klinge 7901 (Objekt 18) in der rechten Hand");
    const hud::StatsView sv = hud::stats_view(sera);
    check(sv.max_health == 119 && sv.attack == 28 && sv.defense == 26 && sv.damage_min == 30 && sv.damage_max == 33,
          "Statistik der Seraphim: Leben 119, A 28, D 26, Waffe 30-33 (29,79 bis 32,63 gerundet)");
    const uint32_t c0 = inv.at_cell(0, 0), c1 = inv.at_cell(0, 1), c2 = inv.at_cell(0, 2), torch = inv.at_cell(0, 3);
    check(c0 && c1 && c2 && torch && inv.item(c0)->type == 5171 && inv.item(torch)->type == 5633 &&
              inv.at_cell(0, 4) == torch,
          "Rucksack der Vorlage: drei Tränke 5171 in Spalte 0, Fackel 5633 (1 x 2) darunter");
    // Preise wie im Original gesehen (inventory.md §9: Trank 400 zu 125, Klinge 1.120 zu 200).
    const int cha = sera.block().attributes[rules::kCharisma];
    check(hud::item_shown_price(g, *inv.item(c0), cha, 1) == 125 && hud::item_shown_price(g, *blade, cha, 1) == 200,
          fmt("Preiszeile: Trank 125, Klinge 200 (%g, %g)", hud::item_shown_price(g, *inv.item(c0), cha, 1),
              hud::item_shown_price(g, *blade, cha, 1)));
    const std::vector<hud::TipLine> tip = hud::item_tooltip(g, *blade, sera);
    const std::vector<hud::TipLine> ptip = hud::item_tooltip(g, *inv.item(c0), sera);
    check(tip.size() >= 4 && !tip[0].text.empty() && ptip.size() >= 3 && !hud::item_name(g, *inv.item(torch)).empty(),
          fmt("Tooltips: Klinge %g Zeilen, Trank %g Zeilen, Namen aus global.res", double(tip.size()),
              double(ptip.size())));
    // Ausrüsten ändert die Werte (refresh), Leben bleibt.
    sera.set_health(100);
    game::HeroInventory& minv = sera.inventory();
    check(minv.unequip_to_backpack(rules::kRightHand) == game::InventoryResult::Ok && sera.refresh() &&
              sera.block().damage_max[0] < 30 && sera.health() == 100,
          "Klinge abgelegt: Schaden fällt (unbewaffnet), Leben bleibt");
    const uint32_t bid = inv.backpack().items().back().object_id;
    check(minv.equip_from_backpack(bid, sera.requirements()) == game::InventoryResult::Ok && sera.refresh() &&
              std::fabs(sera.block().damage_max[0] - 32.63f) < 0.01f,
          "Klinge wieder angelegt: Schaden wie vorher");
    // Erfahrung: Stufe 2 bei 300, Leben voll, Punkte.
    sera.add_experience(300);
    check(sera.level() == 2 && sera.health() == sera.max_health() && sera.attribute_points() >= 1 &&
              hud::bar_slots(sera.level()) == 2,
          "300 Erfahrung: Stufe 2, Leben voll, ein Attributpunkt, zwei Plätze je Seite");
    // Ablage der Interaktion (interact::ItemSink) auf das Inventar.
    Vfs vfs(game_dir, "");
    game::SessionConfig cfg;
    cfg.hero.hero_class = 5;
    cfg.sector_functions = false;
    game::GameSession s(vfs, cfg);
    hud::HeroItemSink sink(s);
    interact::LootItem li;
    li.type = 5171;
    check(!sink.take_item(li), "ohne Helden (vor dem Laden) bleibt der Gegenstand liegen");
    s.load_all();
    const size_t before = s.character().inventory().backpack().items().size();
    li.values = g.weapons.find(5171)->values;
    interact::LootItem gold;
    gold.gold = 37;
    check(
        sink.take_item(li) && sink.take_item(gold) && s.character().inventory().backpack().items().size() == before + 1,
        "Kiste: Trank landet im Rucksack, Goldhaufen in der Börse");
    sink.take_gold(13);
    check(s.character().inventory().gold() == 37 + 13, "Gold der Skripte (AddGold) in der Börse");
}

// The hero without a window, his items and the ground.
struct ThrowPlay {
    Vfs vfs;
    game::GameSession s;
    interact::Interaction in;
    static game::SessionConfig config() {
        game::SessionConfig cfg;
        cfg.hero.hero_class = 1;
        return cfg;
    }
    explicit ThrowPlay(const std::string& game_dir) : vfs(game_dir, ""), s(vfs, config()), in(s) { s.load_all(); }
    game::HeroInventory& inv() { return s.character().inventory(); }
};

void run_collect(ThrowPlay& p, int filter) {
    p.in.collect(filter);
    for (int i = 0; i < 300 && p.in.pending() != interact::ActionKind::None; ++i) {
        p.s.update(1.0 / 60);
        p.in.update(1.0 / 60);
    }
}

SACRED_TEST_DATA(hud_collect) {
    ThrowPlay p(game_dir);
    hud::HeroItemSink sink(p.s);
    p.in.set_sink(&sink);
    for (int i = 0; i < 120; ++i) {
        if (p.in.window_open()) p.in.choose(0);
        p.s.update(1.0 / 60);
        p.in.update(1.0 / 60);
    }
    check(!p.in.blocks_world() && !p.s.host().cinema(), "hero can collect after the opening dialogue");
    const auto& hero = p.s.game().hero();
    interact::LootItem potion;
    potion.category = rules::cat::Potion;
    potion.type = 5171;
    potion.values = p.s.data().weapons.find(potion.type)->values;
    for (int dx : {-50, 50, 250}) p.in.drop_loot({potion}, hero.x + dx, hero.y, hero.floor);
    const size_t before = p.inv().backpack().items().size();
    FontCache fonts;
    Ui ui(fonts);
    const UiScale scale = make_ui_scale(1280, 720);
    ui.begin(nullptr, scale, UiInput());
    hud::Hud h;
    hud::HudInput input;
    check(hud::Hud::target("collect", scale, 1, 1, input.mouse_x, input.mouse_y), "Collect button");
    input.left_pressed = true;
    const auto frame = h.frame(ui, input, p.s.character(), 720);
    check(frame.click_used && frame.collect, "Collect received the click");
    if (frame.collect) run_collect(p, 0);
    check(p.inv().backpack().items().size() == before + 3, "Collect takes all three potions");

    interact::LootItem gold, rune;
    gold.type = 5132;
    gold.gold = 21;
    rune.category = rules::cat::Rune;
    rune.type = game::exchange_runes(p.s.data(), 1).at(0);
    const auto coins = p.inv().gold();
    p.in.drop_loot({gold, rune, potion}, hero.x, hero.y, hero.floor);
    const auto picked = p.in.stats().picked;
    hud::HudInput key;
    key.key_collect = key_active(KeyBinds{}, KeyAction::Collect, 0x79, [](int vk) { return vk == 'A'; });
    if (h.frame(ui, key, p.s.character(), 720).collect) run_collect(p, 2);
    check(p.inv().gold() == coins + 21 && p.in.stats().picked == picked + 1, "A with filter 2 takes just gold");
    const auto left = p.in.ground_items().back().object;
    interact::LootItem blade;
    blade.type = 7901;
    blade.category = rules::cat::Weapon;
    blade.values.flags = 7u << 16;
    p.in.drop_loot({blade}, hero.x, hero.y, hero.floor);
    run_collect(p, 1);
    check(p.in.stats().picked == picked + 3 && p.in.ground_item(left),
          "filter 1 takes the rune and quality 7 weapon at level one and leaves the small potion");
    while (p.inv().add_item(game::make_inventory_item(p.s.data(), potion.type, nullptr))) {
    }
    run_collect(p, 0);
    const auto line = p.in.take_collect_voice();
    check(line >= 18156 && line <= 18166 && !p.in.take_collect_voice() && p.in.ground_item(left) &&
              p.in.pending() == interact::ActionKind::None,
          "full backpack stops Collect, leaves the potion and queues one Seraphim voice line");
}

// Full backpack and an item on the pointer: a click into the world asks for the throw (0x6176CE) and no longer tries
// the backpack.
SACRED_TEST_DATA(hud_throw_asked) {
    ThrowPlay p(game_dir);
    const uint32_t blade = p.inv().equipped(rules::kRightHand);
    check(blade && p.inv().pick_up(blade) == game::InventoryResult::Ok, "the blade hangs on the pointer");
    while (p.inv().add_item(game::make_inventory_item(p.s.data(), 5171, nullptr))) {
    }
    check(p.inv().stow_held() == game::InventoryResult::NoRoom, "the backpack is full");
    FontCache fonts;
    Ui ui(fonts);
    ui.begin(nullptr, make_ui_scale(1280, 720), UiInput());
    hud::Hud h;
    hud::HudInput world;
    world.mouse_x = 640;
    world.mouse_y = 288;
    world.left_pressed = true;
    const hud::HudFrame f = h.frame(ui, world, p.s.character(), 720);
    check(f.drop_held && f.click_used && p.inv().held() == blade, "the click asks for the throw");
}

// The item lands on the free cell beside the hero towards the click (0x611620) and stays the same.
SACRED_TEST_DATA(hud_throw_held) {
    ThrowPlay p(game_dir);
    const game::InventoryItem was = *p.inv().item(p.inv().equipped(rules::kRightHand));
    p.inv().remove(was.id);
    const game::Hero& hero = p.s.game().hero();
    for (const auto& d : {std::pair<int, int>{1, 0}, {0, 1}, {-1, 0}, {0, -1}}) {
        const game::CellPos want{hero.cell_x() + d.first, hero.cell_y() + d.second, hero.floor};
        check(p.s.terrain().walkable(want.x, want.y, want.floor), fmt("side %.0f,%.0f is free", d.first, d.second));
        p.inv().hold_item(was);
        const bool thrown = hud::throw_held(p.inv(), p.in, hero.x + d.first * 400.0, hero.y + d.second * 400.0);
        const interact::GroundItem& g = p.in.ground_items().back();
        check(thrown && !p.inv().held() && g.floor == want.floor && game::unit_to_cell(g.x) == want.x &&
                  game::unit_to_cell(g.y) == want.y,
              "it lies there, the pointer is empty");
        check(g.item.type == was.type && g.item.name_key == was.name_key && g.item.values.price == was.values.price &&
                  g.item.socketed.size() == was.socketed.size(),
              "type, values, name and sockets stay");
    }
    check(!hud::throw_held(p.inv(), p.in, hero.x, hero.y), "an empty hand throws nothing");
}

// Ablauf der Oberfläche ohne Fenster: Tasten, Klicks auf Leiste, Raster und Ausrüstung, Esc, Trank.
SACRED_TEST_DATA(hud_frame_flow) {
    const GameData& g = game_data(game_dir);
    game::HeroCharacter hero(g, 1);
    FontCache fonts;
    Ui ui(fonts);
    hud::Hud h;
    for (const auto& res : kRes) {
        const UiScale us = make_ui_scale(res[0], res[1]);
        ui.begin(nullptr, us, UiInput());
        auto at = [&](const std::string& target) {
            hud::HudInput in;
            hud::Hud::target(target, us, hero.hero_class(), hero.level(), in.mouse_x, in.mouse_y);
            return in;
        };
        auto click = [&](const std::string& target, bool right = false) {
            hud::HudInput in = at(target);
            (right ? in.right_pressed : in.left_pressed) = true;
            return h.frame(ui, in, hero, 720);
        };
        hud::HudInput key;
        key.key_inventory = true;
        h.frame(ui, key, hero, 720);
        const bool opened = h.inventory_open() && h.character_open();
        game::HeroInventory& inv = hero.inventory();
        const uint32_t potion = inv.at_cell(0, 0);
        const hud::HudFrame f1 = click("cell:0:0");
        const bool held = inv.held() == potion && f1.click_used && f1.over_ui;
        click("cell:7:3");
        const bool dropped = inv.held() == 0 && inv.at_cell(7, 3) == potion;
        click("cell:7:3");
        click("cell:0:0");  // zurück
        // Rechtsklick auf die Fackel: kein Platz in der Ausrüstung (Fackel gehört in die linke Hand, keine
        // Hand in der Ausrüstung der Seraphim -> linke Hand über slot_for).
        const uint32_t torch = inv.at_cell(0, 3);
        click("cell:0:3", true);
        const bool torch_left = inv.equipped(rules::kLeftHand) == torch;
        inv.unequip_to_backpack(rules::kLeftHand);
        // Klick auf das Inventar-Symbol der Leiste schließt, Esc ohne offene Fenster wird nicht genommen.
        click("inventory");
        const bool closed = !h.inventory_open();
        hud::HudInput esc;
        esc.key_escape = true;
        const hud::HudFrame fe = h.frame(ui, esc, hero, 720);
        // C öffnet nur die Statistik, Esc schließt sie und wird genommen.
        hud::HudInput c;
        c.key_character = true;
        h.frame(ui, c, hero, 720);
        const bool stats_only = h.character_open() && !h.inventory_open();
        const hud::HudFrame fe2 = h.frame(ui, esc, hero, 720);
        // Gehaltener Gegenstand und Esc: zurück in den Rucksack.
        h.frame(ui, key, hero, 720);
        click("cell:0:1");
        const uint32_t p2 = inv.held();
        h.frame(ui, esc, hero, 720);
        const bool stowed = inv.held() == 0 && inv.place_of(p2) == game::ItemPlace::Backpack;
        // Klick in die Welt (Mitte) ist nicht über der Oberfläche.
        hud::HudInput world;
        world.mouse_x = float(res[0]) * 0.5f;
        world.mouse_y = float(res[1]) * 0.4f;
        world.left_pressed = true;
        const hud::HudFrame fw = h.frame(ui, world, hero, 720);
        // Trank vom Gürtel bei halbem Leben.
        hero.set_health(60);
        const size_t potions = inv.backpack().items().size();
        click("potion:0");
        const bool drank = hero.health() > 60 && inv.backpack().items().size() == potions - 1;
        const bool ok = opened && held && dropped && torch_left && closed && !fe.escape_used && stats_only &&
                        fe2.escape_used && !h.character_open() && stowed && !fw.over_ui && !fw.click_used && drank;
        check(ok, fmt("%gx%g: I öffnet drei Fenster, Ziehen und Ablegen, Rechtsklick legt an, Knopf schließt, Esc, C, "
                      "Welt frei, Trank vom Gürtel",
                      res[0], res[1]));
        if (!ok)
            std::printf("     %d %d %d %d %d %d %d %d %d %d %d %d\n", opened, held, dropped, torch_left, closed,
                        !fe.escape_used, stats_only, fe2.escape_used, stowed, !fw.over_ui, !fw.click_used, drank);
        // Tränke für die nächste Auflösung auffüllen.
        hero.give_item(5171);
    }
}

namespace {
// Held, Oberfläche und Klicks auf benannte Ziele für die Tests der Inventarseiten.
struct PageRig {
    PageRig(const GameData& g, const int res[2]) : hero(g, 1), ui(fonts), us(make_ui_scale(res[0], res[1])) {
        hero.learn_art(1, 21, 1);
        ui.begin(nullptr, us, UiInput());
    }
    hud::HudInput input_at(const std::string& target) const {
        hud::HudInput in;
        check(hud::Hud::target(target, us, hero.hero_class(), hero.level(), in.mouse_x, in.mouse_y),
              "Ziel " + target + " gibt es");
        return in;
    }
    hud::HudFrame click(const std::string& target) {
        hud::HudInput in = input_at(target);
        in.left_pressed = true;
        return h.frame(ui, in, hero, 720);
    }
    hud::HudFrame rclick(const std::string& target) {
        hud::HudInput in = input_at(target);
        in.right_pressed = true;
        return h.frame(ui, in, hero, 720);
    }
    void open() {
        hud::HudInput key;
        key.key_inventory = true;
        h.frame(ui, key, hero, 720);
    }
    void close() { h.set_inventory_open(off, &hero); }
    const bool off = false;
    game::HeroCharacter hero;
    FontCache fonts;
    Ui ui;
    UiScale us;
    hud::Hud h;
};
}  // namespace

// Reiter des Inventars: Klicks wechseln die Seite und erreichen die Welt nicht, auf der Kunstseite hängt eine Kunst
// am Zeiger und geht in den Kunstplatz, Schließen setzt zurück.
SACRED_TEST_DATA(hud_pages) {
    const GameData& g = game_data(game_dir);
    for (const auto& res : kRes) {
        PageRig r(g, res);
        r.open();
        const bool starts_on_bag = r.h.page() == 0;
        const hud::HudFrame ft = r.click("tab:1");
        const bool tab = r.h.page() == 1 && ft.over_ui && ft.click_used;
        r.click("cell:0:0");
        const bool grid_dead = r.hero.inventory().held() == 0;
        r.click("spot:21");
        const bool taken = r.h.held_art() == 21;
        r.click("art:0");
        const bool placed = r.h.held_art() == 0 && r.hero.art_bar().ids[0] == 21 && r.hero.art_bar().selected == 0;
        r.rclick("spot:1071");
        const bool right = r.hero.art_bar().ids[0] == 1071;
        r.click("spot:21");
        r.close();
        const bool reset = r.h.page() == 0 && r.h.held_art() == 0;
        r.open();
        r.click("tab:2");
        const bool combos = r.h.page() == 2;
        const bool ok = starts_on_bag && tab && grid_dead && taken && placed && right && reset && combos;
        check(ok, fmt("%gx%g: Reiter, Kunst an den Zeiger und in den Platz, Rechtsklick, Schließen", res[0], res[1]));
        if (!ok)
            std::printf("     %d %d %d %d %d %d %d %d\n", starts_on_bag, tab, grid_dead, taken, placed, right, reset,
                        combos);
    }
}

// The bar keeps clicks from the world, over_bar says so for any point: the autopilot must not click loot there.
SACRED_TEST_DATA(hud_over_bar) {
    const GameData& g = game_data(game_dir);
    for (const auto& res : kRes) {
        const PageRig r(g, res);
        bool on = true;
        for (const char* name : {"options", "inventory", "map", "weapon", "art", "potion:0"}) {
            float x = 0, y = 0;
            on = on && hud::Hud::target(name, r.us, r.hero.hero_class(), r.hero.level(), x, y) &&
                 r.h.over_bar(r.us, x, y);
        }
        check(on && !r.h.over_bar(r.us, res[0] * 0.5f, res[1] * 0.5f), fmt("%gx%g: bar yes, world no", res[0], res[1]));
    }
}

// Sortierknopf im Fenster: der Druck ordnet den Rucksack neu, wechselt die Richtung und erreicht die Welt nicht.
SACRED_TEST_DATA(hud_pages_sort) {
    const GameData& g = game_data(game_dir);
    for (const auto& res : kRes) {
        PageRig r(g, res);
        r.open();
        r.click("tab:2");
        r.click("tab:0");
        const bool mode_before = r.h.sort_by_rows();
        const uint32_t revision = r.hero.inventory().revision();
        const hud::HudFrame fs = r.click("sort");
        check(r.h.sort_by_rows() != mode_before && fs.click_used && fs.over_ui &&
                  r.hero.inventory().revision() > revision,
              fmt("%gx%g: Sortierknopf ordnet den Rucksack und wechselt die Richtung", res[0], res[1]));
    }
}

// Bilder der Gegenstände aus ihren 3D-Modellen (Software-Rasterer): Klinge, Trank, Fackel haben Pixel, die Klinge
// ist nicht schwarz. Mit SACRED_HUD_DUMP=<ordner> werden die Bilder als PNG geschrieben.
SACRED_TEST_DATA(hud_item_pictures) {
    const GameData& g = game_data(game_dir);
    Vfs vfs(game_dir, "");
    ModelPak models(vfs.require("PAK/models.pak"));
    TextureArchive tex(vfs.require("PAK/texture.pak"));
    TextureLookup lookup;
    lookup.add_archive(&tex);
    hud::ItemPictures pics(models, lookup, g);
    const char* dump = std::getenv("SACRED_HUD_DUMP");
    int good = 0;
    for (uint32_t type : {7901u, 5171u, 5633u, 4004u, 1726u}) {
        const WeaponRecord* w = g.weapons.find(type);
        const int cw = w && w->width ? w->width : 1, ch = w && w->height ? w->height : 1;
        Image img;
        const bool ok = pics.render(type, cw * 64, ch * 64, img);
        long long opaque = 0, lum = 0;
        if (ok)
            for (int y = 0; y < img.height; ++y)
                for (int x = 0; x < img.width; ++x) {
                    const uint32_t p = img.at(x, y);
                    if ((p >> 24) < 128) continue;
                    ++opaque;
                    lum += ((p >> 16) & 255) + ((p >> 8) & 255) + (p & 255);
                }
        const double mean = opaque ? double(lum) / double(opaque) / 3.0 : 0;
        std::printf("     Typ %u: %s, %dx%d, %lld Pixel, mittlere Helligkeit %.0f\n", type, ok ? "gerendert" : "fehlt",
                    cw * 64, ch * 64, opaque, mean);
        if (ok && opaque > 200 && mean > 40) ++good;
        if (ok && dump) write_file(std::string(dump) + "/item_" + std::to_string(type) + ".png", encode_png(img));
    }
    check(good == 5, fmt("5 Gegenstände als Bild aus ihrem Modell, sichtbar und nicht schwarz (%g)", good));

    // Das Bild nimmt die Textur des Typs (0x40F0A7): zwei Typen mit demselben Modell und anderer Textur sehen
    // verschieden aus. Ohne sie blieben Waren weiß, deren Modell einen fehlenden Texturnamen nennt (Karte 3682).
    std::map<std::string, uint32_t> first;
    int pairs = 0, different = 0;
    for (uint32_t type = 1; type < g.items.size() && pairs < 8; ++type) {
        if (!g.weapons.find(type) || !g.items[type].texture()) continue;
        const std::string name = g.items[type].name();
        if (name.empty() || models.find(name) < 0) continue;
        const auto it = first.emplace(name, type).first;
        if (g.items[it->second].texture() == g.items[type].texture()) continue;
        Image a, b;
        if (!pics.render(it->second, 64, 128, a) || !pics.render(type, 64, 128, b)) continue;
        ++pairs;
        if (a.pixels != b.pixels) ++different;
        if (dump) write_file(std::string(dump) + "/skin_" + std::to_string(type) + ".png", encode_png(b));
        first.erase(it);
    }
    check(pairs > 0 && different == pairs, fmt("Paare mit anderer Textur sehen verschieden aus (%g)", different));
}

// Alle Stücke der Bildtabelle liegen in ihrem Atlas (256 x 256) und die Atlanten stehen in texture.pak.
SACRED_TEST_DATA(hud_images_table) {
    Vfs vfs(game_dir, "");
    TextureArchive tex(vfs.require("PAK/texture.pak"));
    size_t n = 0;
    const hud::HudPiece* p = hud::hud_pieces(&n);
    int bad = 0, missing = 0;
    for (size_t i = 0; i < n; ++i) {
        if (p[i].width() <= 0 || p[i].height() <= 0 || std::max(p[i].l, p[i].r) > 255 || std::max(p[i].t, p[i].b) > 256)
            ++bad;
        if (tex.find(p[i].atlas) < 0) ++missing;
    }
    for (const char* name : {hud::HudImages::kDayNightDisc, hud::HudImages::kDayNightAlpha, hud::HudImages::kMouseMain})
        if (tex.find(name) < 0) ++missing;
    check(n > 100 && bad == 0 && missing == 0,
          fmt("%g Stücke im Atlas, alle Atlanten und Einzeltexturen in texture.pak (%g fehlen)", double(n), missing));
    int arts = 0;
    for (const HeroTemplate& t : game_data(game_dir).heroes)
        for (const HeroArt& a : t.stats.arts) arts += hud::art_images(a.kind, a.id).vivid ? 1 : 0;
    check(arts == 19, fmt("Bilder für alle 19 Künste der Vorlagen (%g)", arts));
    int portraits = 0;
    for (int cls : {1, 2, 3, 4, 5, 6, 7, 8, 9}) portraits += hud::hud_piece(hud::portrait_image(cls)) ? 1 : 0;
    check(portraits == 9, "Bildnis für jede Klasse");
}
