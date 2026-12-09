// Gegenstandsvergleich im Tooltip (Karte 3346, rules/item_compare.h, hud/item_tip_compare.cpp): besser, schlechter und
// gleich je Wertart, Platzwahl bei Ringen und Händen, nichts im Original-Modus, Einstellung compare_tooltip.
#include <algorithm>
#include <memory>
#include <string>

#include "assets/vfs.h"
#include "check.h"
#include "flow/script.h"
#include "game/hero_character.h"
#include "gamedata/gamedata.h"
#include "hud/hud_text.h"
#include "rules/item_compare.h"
#include "ui/internal_menu.h"
#include "ui/settings.h"

using namespace sacred;
using namespace sacred::rules;
using sacred::test::check;

namespace {

constexpr std::array<float, 4> kPlain = {1, 1, 1, 1};

ItemValues values(int dmin, int dmax, int attack = 0, int defense = 0) {
    ItemValues v;
    v.damage_min[0] = uint16_t(dmin);
    v.damage_max[0] = uint16_t(dmax);
    v.attack = int16_t(attack);
    v.defense = int16_t(defense);
    return v;
}

CompareItem make(int category, const ItemValues& v, uint32_t worth = 0) {
    CompareItem c;
    c.type = 5000;
    c.category = category;
    c.values = &v;
    c.worth = worth;
    return c;
}

// Waffe mit Art und Typ (die Hände unterscheiden danach).
CompareItem weapon(const ItemValues& v, uint32_t worth, int kind, uint32_t type) {
    CompareItem c = make(cat::Weapon, v, worth);
    c.weapon_kind = kind;
    c.type = type;
    return c;
}

const StatDelta* find(const std::vector<StatDelta>& s, CompareStat stat, int kind = 0) {
    for (const StatDelta& d : s)
        if (d.stat == stat && d.kind == kind) return &d;
    return nullptr;
}

std::string joined(const std::vector<int>& v) {
    std::string out;
    for (const int i : v) out += (out.empty() ? "" : ",") + std::to_string(i);
    return out;
}

}  // namespace

SACRED_TEST(item_compare_stats) {
    // Rüstung: Schutz gleich, D schlechter, Widerstand 0 besser und 1 schlechter; was auf beiden Seiten 0 ist, fehlt.
    ItemValues a, w;
    a.resist[0] = 10, a.resist[2] = 5, a.defense = 3;
    w.resist[0] = 6, w.resist[1] = 4, w.resist[2] = 5, w.defense = 5;
    const CompareItem mine = make(cat::Armour, a), worn = make(cat::Armour, w);
    const std::vector<StatDelta> s = compare_values(mine, {&worn}, kPlain);
    const StatDelta* prot = find(s, CompareStat::Protection);
    const StatDelta* def = find(s, CompareStat::Defense);
    const StatDelta* r0 = find(s, CompareStat::Resist, 0);
    const StatDelta* r1 = find(s, CompareStat::Resist, 1);
    const StatDelta* r2 = find(s, CompareStat::Resist, 2);
    check(prot && prot->verdict == Verdict::Equal && prot->diff == 0 && prot->mine_max == 15 && prot->worn_max == 15,
          "Schutz 15 gegen 15: gleich");
    check(def && def->verdict == Verdict::Worse && def->diff == -2 && def->worn_max == 5,
          "D 3 gegen 5: schlechter, -2");
    check(r0 && r0->verdict == Verdict::Better && r0->diff == 4, "Widerstand physisch 10 gegen 6: besser, +4");
    check(r1 && r1->verdict == Verdict::Worse && r1->diff == -4 && r1->mine_max == 0,
          "Widerstand Feuer 0 gegen 4: schlechter, -4");
    check(r2 && r2->verdict == Verdict::Equal, "Widerstand Magie gleich");
    check(!find(s, CompareStat::Damage) && !find(s, CompareStat::Attack) && !find(s, CompareStat::Resist, 3),
          "Werte, die beide Seiten nicht haben, stehen nicht da");

    // Schaden mit den Faktoren des Helden, je Art abgeschnitten wie im Tooltip: 10 und 20 mal 1,5 gleich 15 und 30.
    const ItemValues wa = values(10, 20, 7), ww = values(8, 14, 9);
    const std::array<float, 4> factor = {1.5f, 1, 1, 1};
    const CompareItem wmine = make(cat::Weapon, wa), wworn = make(cat::Weapon, ww);
    const std::vector<StatDelta> d = compare_values(wmine, {&wworn}, factor);
    const StatDelta* dmg = find(d, CompareStat::Damage);
    check(dmg && dmg->mine_min == 15 && dmg->mine_max == 30 && dmg->worn_min == 12 && dmg->worn_max == 21 &&
              dmg->verdict == Verdict::Better && dmg->diff == 6,
          "Schaden mit Faktor 1,5: 15-30 gegen 12-21, besser, Mitten 22,5 gegen 16,5");
    const StatDelta* att = find(d, CompareStat::Attack);
    check(att && att->verdict == Verdict::Worse && att->diff == -2, "A 7 gegen 9: schlechter");
    check(!find(d, CompareStat::Protection), "eine Waffe hat keinen Schutz");
}

SACRED_TEST(item_compare_rounding_and_kinds) {
    // Der Unterschied der Mitten wird weg von null gerundet, die Richtung folgt dem genauen Unterschied.
    const ItemValues hi = values(10, 11), eq = values(10, 10), mid = values(10, 12), flat = values(11, 11);
    const auto one = [](const ItemValues& a, const ItemValues& b) {
        const CompareItem ia = make(cat::Weapon, a), ib = make(cat::Weapon, b);
        const std::vector<StatDelta> s = compare_values(ia, {&ib}, kPlain);
        const StatDelta* d = find(s, CompareStat::Damage);
        return d ? *d : StatDelta{};
    };
    check(one(hi, eq).verdict == Verdict::Better && one(hi, eq).diff == 1, "10-11 gegen 10-10: besser, +1 (gerundet)");
    check(one(eq, hi).verdict == Verdict::Worse && one(eq, hi).diff == -1, "10-10 gegen 10-11: schlechter, -1");
    check(one(mid, flat).verdict == Verdict::Equal && one(mid, flat).diff == 0, "10-12 gegen 11-11: gleiche Mitte");

    // Schaden je Art ohne die physische (sie steckt im Schaden), Feuer 4-6 gegen nichts.
    ItemValues fire = values(5, 9);
    fire.damage_min[1] = 4, fire.damage_max[1] = 6;
    const ItemValues plain = values(5, 9);
    const CompareItem ifire = make(cat::Weapon, fire), iplain = make(cat::Weapon, plain);
    const std::vector<StatDelta> s = compare_values(ifire, {&iplain}, kPlain);
    const StatDelta* k = find(s, CompareStat::DamageKind, 1);
    check(k && k->verdict == Verdict::Better && k->mine_min == 4 && k->mine_max == 6 && k->diff == 5,
          "Feuerschaden 4-6 gegen nichts: besser, +5");
    check(!find(s, CompareStat::DamageKind, 0), "physischer Schaden nicht doppelt");
    const StatDelta* total = find(s, CompareStat::Damage);
    check(total && total->mine_min == 9 && total->mine_max == 15 && total->worn_max == 9,
          "Schaden zählt alle Arten: 9-15 gegen 5-9");
}

SACRED_TEST(item_compare_ring_slots) {
    const ItemValues v = values(1, 2);
    const CompareItem ring = make(cat::Ring, v, 10);
    const CompareItem strong = make(cat::Ring, v, 100), weak = make(cat::Ring, v, 50);
    WornItems worn{};
    SlotChoice c = compare_slot(kSeraphim, ring, worn);
    check(c.slot == kRing1 && c.free && c.replaced.empty(), "zwei Ringe frei: der erste Platz, frei");
    worn[kRing1] = &strong;
    c = compare_slot(kSeraphim, ring, worn);
    check(c.slot == kRing2 && c.free, "ein Ring getragen: der freie zweite Platz");
    worn[kRing2] = &weak;
    c = compare_slot(kSeraphim, ring, worn);
    check(c.slot == kRing2 && !c.free && joined(c.replaced) == std::to_string(kRing2),
          "beide belegt: der schwächere Platz (50 gegen 100)");
    worn[kRing1] = &weak, worn[kRing2] = &strong;
    check(compare_slot(kSeraphim, ring, worn).slot == kRing1, "schwächerer Ring links: Platz 1");
    worn[kRing2] = &weak;
    check(compare_slot(kSeraphim, ring, worn).slot == kRing1, "Gleichstand: der kleinere Platz");
    // Der Magier hat vier Ringplätze: der vierte ist frei.
    WornItems mage{};
    mage[kRing1] = mage[kRing2] = mage[kRing3] = &strong;
    c = compare_slot(kMage, ring, mage);
    check(c.slot == kRing4 && c.free, "Magier: Ring 1 bis 3 belegt, Platz 4 frei");
    mage[kRing4] = &weak;
    check(compare_slot(kMage, ring, mage).slot == kRing4, "Magier: alle vier belegt, der schwächste (Platz 4)");
    // Handschuhe hat die Seraphim nicht: kein Platz, nichts zu vergleichen.
    const CompareItem gloves = make(cat::Gloves, v);
    const Comparison none = compare_to_worn(kSeraphim, gloves, worn, kPlain);
    check(!none.valid && none.choice.slot < 0 && none.stats.empty(), "Klasse ohne Platz: kein Vergleich");
    // Freier Platz: nichts zu vergleichen, aber der Platz ist gewählt.
    const Comparison free = compare_to_worn(kSeraphim, ring, WornItems{}, kPlain);
    check(!free.valid && free.choice.free && free.choice.slot == kRing1 && free.stats.empty(),
          "freier Platz: kein Vergleich");
}

SACRED_TEST(item_compare_hand_slots) {
    const ItemValues blade = values(20, 30),
                     shield =
                         [] {
                             ItemValues s;
                             s.resist[0] = 9, s.defense = 12;
                             return s;
                         }(),
                     axe = values(60, 90);
    const CompareItem one = weapon(blade, 40, 1, 1719), two = weapon(axe, 90, 2, 1725),
                      guard = make(cat::Shield, shield, 30);
    // Rechts eine einhändige Waffe, links ein Schild.
    WornItems worn{};
    worn[kRightHand] = &one, worn[kLeftHand] = &guard;
    // Eine zweihändige Waffe nimmt die linke Hand mit (HeroInventory::clear_other_hand): beide werden verglichen.
    SlotChoice c = compare_slot(kSeraphim, two, worn);
    check(c.slot == kRightHand && !c.free && joined(c.replaced) == "13,12",
          "Zweihänder: rechte und linke Hand: " + joined(c.replaced));
    const Comparison cmp = compare_to_worn(kSeraphim, two, worn, kPlain);
    const StatDelta* prot = find(cmp.stats, CompareStat::Protection);
    const StatDelta* dmg = find(cmp.stats, CompareStat::Damage);
    check(cmp.valid && prot && prot->verdict == Verdict::Worse && prot->worn_max == 9 && prot->mine_max == 0,
          "der Schutz des Schilds geht verloren");
    check(dmg && dmg->worn_min == 20 && dmg->worn_max == 30 && dmg->verdict == Verdict::Better,
          "Schaden gegen die Waffe rechts (das Schild hat keinen)");
    // Eine einhändige Waffe kommt nur nach rechts und ersetzt nur dort.
    c = compare_slot(kSeraphim, one, worn);
    check(c.slot == kRightHand && joined(c.replaced) == "13", "Einhänder: nur die rechte Hand");
    // Ein Schild bei zweihändiger Waffe rechts: der Platz links ist frei, die Waffe geht trotzdem mit.
    WornItems heavy{};
    heavy[kRightHand] = &two;
    c = compare_slot(kSeraphim, guard, heavy);
    check(c.slot == kLeftHand && !c.free && joined(c.replaced) == "13",
          "Schild links, Zweihänder rechts: verglichen mit dem Zweihänder");
    // Ohne etwas in den Händen ist alles frei.
    check(compare_slot(kSeraphim, two, WornItems{}).free && compare_slot(kSeraphim, guard, WornItems{}).free,
          "leere Hände: frei");
}

SACRED_TEST(item_compare_original_mode) {
    const bool yes = true, no = false;
    check(compare_tooltip_active(yes, no), "Einstellung an, nicht Original: gilt");
    check(!compare_tooltip_active(yes, yes), "Original-Modus: nie, auch bei gesetzter Einstellung");
    check(!compare_tooltip_active(no, no) && !compare_tooltip_active(no, yes), "Einstellung aus: nie");
}

SACRED_TEST(item_compare_setting) {
    const UiSettings d;
    check(d.compare_tooltip && format_settings(d).find("compare_tooltip = 1\n") != std::string::npos,
          "Vorgabe an, so geschrieben");
    UiSettings off = d;
    off.compare_tooltip = false;
    check(!(off == d) && !parse_settings(format_settings(off)).compare_tooltip,
          "aus übersteht die Datei, operator== kennt es");
    check(!parse_settings("compare_tooltip = 0\n", d).compare_tooltip &&
              parse_settings("compare_tooltip = 1\n", off).compare_tooltip,
          "0 und 1 lesen");
    check(!parse_settings("compare_tooltip = 7\n", off).compare_tooltip &&
              parse_settings("compare_tooltip = x\n", d).compare_tooltip,
          "Fremdwerte werden übergangen");
}

// Skriptzeile zum Ausprobieren: "move hud:NAME" fährt die Maus auf das Ziel, ohne zu klicken.
SACRED_TEST(item_compare_script_hover) {
    const std::vector<flow::ScriptStep> steps = flow::parse_script("move hud:cell:2:1; click hud:cell:2:1");
    check(steps.size() == 2 && steps[0].kind == flow::ScriptStep::Kind::Target && steps[0].v[2] > 0 &&
              steps[1].kind == flow::ScriptStep::Kind::Target && steps[1].v[2] < 0,
          "move hud:NAME ist ein Ziel nur zum Hinfahren, click hud:NAME bleibt ein Klick");
    flow::ScriptPlayer player(steps);
    const auto at = [](const flow::ScriptStep&, float& x, float& y) {
        x = 300, y = 200;
        return true;
    };
    const flow::ScriptFrame f = player.frame(0, "game", at);
    check(f.pointer && f.mouse_x == 300 && f.mouse_y == 200 && !f.left, "die Maus steht auf dem Ziel, ohne Klick");
    bool threw = false;
    try {
        flow::parse_script("move foo");
    } catch (const std::exception&) {
        threw = true;
    }
    check(threw, "move mit einem Namen ohne hud: wirft");
}

// Das interne Menü (Reiter Spiel, auch im Original-Modus offen) schaltet die Einstellung und hat Hinweis und Namen.
SACRED_TEST(item_compare_menu_row) {
    InternalMenu menu;
    UiSettings out;
    menu.load(UiSettings());
    check(menu.value("compare_tooltip") == 1 && !menu.take_settings(&out),
          "Zeile an (Vorgabe), nach dem Laden nichts zu holen");
    menu.set_value("compare_tooltip", 0);
    check(menu.take_settings(&out) && !out.compare_tooltip, "aus: die Einstellung geht zurück");
    menu.set_value("compare_tooltip", 1);
    check(menu.take_settings(&out) && out.compare_tooltip, "wieder an");
    check(InternalMenu::label_of(MenuLanguage::German, "compare_tooltip") == "Tooltip vergleicht mit Getragenem" &&
              InternalMenu::label_of(MenuLanguage::English, "compare_tooltip").find("compares") != std::string::npos,
          "Beschriftung deutsch und englisch");
    check(
        InternalMenu::hint_of(MenuLanguage::German, "compare_tooltip").find("Original-Modus") != std::string::npos &&
            InternalMenu::hint_of(MenuLanguage::English, "compare_tooltip").find("original mode") != std::string::npos,
        "Hinweis: im Original-Modus ohne Wirkung");
}

namespace {

const GameData& data(const std::string& game_dir) {
    static std::unique_ptr<GameData> g;
    if (!g) {
        const Vfs vfs(game_dir, "");
        g = std::make_unique<GameData>(GameData::load(vfs));
    }
    return *g;
}

uint32_t wear(game::HeroCharacter& hero, const GameData& g, uint32_t type, int slot) {
    const uint32_t id = hero.inventory().add_equipped(game::make_inventory_item(g, type), slot);
    hero.refresh();
    return id;
}

bool has_line(const std::vector<hud::TipLine>& lines, const std::string& text_start, uint32_t color) {
    return std::any_of(lines.begin(), lines.end(), [&](const hud::TipLine& l) {
        return l.color == color && l.text.compare(0, text_start.size(), text_start) == 0;
    });
}

}  // namespace

SACRED_TEST_DATA(item_compare_tooltip) {
    const GameData& g = data(game_dir);
    const hud::TipCompare on{true, hud::TipLanguage::English}, de{true, hud::TipLanguage::German}, off;
    game::HeroCharacter hero(g, kSeraphim);
    const game::HeroInventory& inv = hero.inventory();
    const game::InventoryItem* blade = inv.item(inv.equipped(kRightHand));
    check(blade && blade->type == 7901, "Seraphim trägt die Klinge 7901 rechts");
    const game::InventoryItem strong = game::make_inventory_item(g, 1720), weak = game::make_inventory_item(g, 1735);
    const std::string dmg = g.texts.text_by_number(1176) + ": ";
    // Aus: nichts, und der Tooltip bleibt der des Originals.
    check(hud::compare_lines(g, strong, hero, off).empty(), "Vergleich aus: keine Zeilen");
    check(hud::item_tooltip_compared(strong, hero, off).size() == hud::item_tooltip(g, strong, hero).size(),
          "Vergleich aus: Tooltip unverändert");
    // An: stärkere Waffe grün, schwächere rot, Überschrift mit dem Namen des Getragenen.
    const std::vector<hud::TipLine> better = hud::compare_lines(g, strong, hero, on);
    check(!better.empty() && better[0].text == "Compared with: " + hud::item_name(g, *blade),
          "Überschrift nennt die getragene Klinge");
    check(has_line(better, dmg, 0xff30ff30u), "stärkere Waffe: Schaden grün");
    const std::vector<hud::TipLine> worse = hud::compare_lines(g, weak, hero, on);
    check(has_line(worse, dmg, 0xffff4040u), "schwächere Waffe: Schaden rot");
    check(hud::compare_lines(g, strong, hero, de)[0].text.compare(0, 15, "Verglichen mit:") == 0,
          "Überschrift deutsch");
    // Der Tooltip mit Vergleich hängt die Zeilen an.
    check(hud::item_tooltip_compared(strong, hero, on).size() ==
              hud::item_tooltip(g, strong, hero).size() + better.size(),
          "Tooltip plus Vergleich");
    // Getragen, falsche Klasse, ohne Platz (Trank): nichts.
    check(hud::compare_lines(g, *blade, hero, on).empty(), "getragener Gegenstand: kein Vergleich mit sich selbst");
    check(hud::compare_lines(g, game::make_inventory_item(g, 1714), hero, on).empty(),
          "falsche Klasse: kein Vergleich");
    check(hud::compare_lines(g, game::make_inventory_item(g, 5171), hero, on).empty(), "Trank hat keinen Platz");
    // Ringe: frei, dann der schwächere von zwei getragenen.
    const game::InventoryItem ring = game::make_inventory_item(g, 4865);
    check(hud::compare_lines(g, ring, hero, on).empty(), "Ring bei freien Ringplätzen: nichts zu vergleichen");
    wear(hero, g, 4867, kRing1);
    check(hud::compare_lines(g, ring, hero, on).empty(), "ein Ringplatz noch frei");
    wear(hero, g, 4864, kRing2);
    const std::vector<hud::TipLine> rings = hud::compare_lines(g, ring, hero, on);
    check(!rings.empty() && rings[0].text.find(hud::item_name(g, *inv.item(inv.equipped(kRing2)))) != std::string::npos,
          "beide Ringe getragen: verglichen mit dem schwächeren (Platz 2)");
}
