// Lootfilter für die Namen liegender Gegenstände (Karte 3348, rules/loot_filter.h): jede Regel einzeln, Ausnahmen
// (Gold, Einzigartige, Setteile, Quest), aus, Original-Modus, gehaltene Taste, Stufen und Klassen, Einstellungen.
#include <cstdio>
#include <memory>
#include <string>

#include "assets/vfs.h"
#include "check.h"
#include "gamedata/gamedata.h"
#include "gamedata/weapons.h"
#include "rules/item_rules.h"
#include "rules/item_sets.h"
#include "rules/loot.h"
#include "rules/loot_filter.h"
#include "ui/internal_menu.h"
#include "ui/key_names.h"
#include "ui/settings.h"

using namespace sacred;
using namespace sacred::rules;
using sacred::test::check;

namespace {

LootFilterConfig config(LootMode mode) {
    LootFilterConfig c;
    c.mode = mode;
    c.min_quality = LootTier::Normal;  // keine Regel; die Vorgabe der Einstellung ist magic
    return c;
}

constexpr unsigned kOriginal = 1, kReveal = 2;  // Bits für filter_with
constexpr bool kNoSet = false, kIsSet = true;   // Setteil oder nicht, für loot_tier_of

LootFilter filter_with(const LootFilterConfig& c, unsigned how) {
    LootFilterState s;
    s.config = c;
    s.original_mode = (how & kOriginal) != 0;
    s.reveal = (how & kReveal) != 0;
    return LootFilter(s);
}

LootFilter filter(const LootFilterConfig& c) {
    return filter_with(c, 0);
}

LootTier plain_tier(const ItemValues& v) {
    return loot_tier_of(v, kNoSet);
}

LootTier set_tier(const ItemValues& v) {
    return loot_tier_of(v, kIsSet);
}

LootItemInfo item(LootClass cls, LootTier tier = LootTier::Normal, uint32_t worth = 100) {
    LootItemInfo i;
    i.cls = cls;
    i.tier = tier;
    i.worth = worth;
    return i;
}

}  // namespace

SACRED_TEST(loot_filter_off_shows_everything) {
    LootFilterConfig c = config(LootMode::Off);
    c.min_quality = LootTier::Set;
    c.hide_types = ~0u;
    c.min_value = 1000000;
    const LootFilter f = filter(c);
    check(!f.active(), "Modus off: der Filter wirkt nicht");
    check(f.decide(item(LootClass::Potion)) == LootShow::Normal, "off zeigt auch gegen alle Regeln alles");
    check(filter(config(LootMode::Dim)).decide(item(LootClass::Potion)) == LootShow::Normal,
          "ohne Regeln ist auch dim ohne Wirkung");
}

SACRED_TEST(loot_filter_min_quality) {
    LootFilterConfig c = config(LootMode::Dim);
    c.min_quality = LootTier::Rare;
    const LootFilter f = filter(c);
    check(f.decide(item(LootClass::Weapon, LootTier::Normal)) == LootShow::Dim, "normal unter selten: abgedunkelt");
    check(f.decide(item(LootClass::Weapon, LootTier::Magic)) == LootShow::Dim, "magisch unter selten: abgedunkelt");
    check(f.decide(item(LootClass::Weapon, LootTier::Rare)) == LootShow::Normal, "selten erreicht die Grenze");
    c.mode = LootMode::Hide;
    check(filter(c).decide(item(LootClass::Ring, LootTier::Normal)) == LootShow::Hidden, "hide versteckt");
    c.min_quality = LootTier::Normal;
    check(filter(c).decide(item(LootClass::Ring, LootTier::Normal)) == LootShow::Normal, "Grenze normal: kein Treffer");
}

SACRED_TEST(loot_filter_hide_types) {
    LootFilterConfig c = config(LootMode::Hide);
    c.hide_types = loot_class_bit(LootClass::Potion) | loot_class_bit(LootClass::Ring);
    const LootFilter f = filter(c);
    check(f.decide(item(LootClass::Potion, LootTier::Magic)) == LootShow::Hidden, "Trank ist in der Liste");
    check(f.decide(item(LootClass::Ring, LootTier::Rare)) == LootShow::Hidden, "Ring ist in der Liste");
    check(f.decide(item(LootClass::Weapon)) == LootShow::Normal, "Waffe nicht");
    check(f.decide(item(LootClass::Amulet)) == LootShow::Normal, "Amulett ist nicht Ring");
}

SACRED_TEST(loot_filter_min_value) {
    LootFilterConfig c = config(LootMode::Dim);
    c.min_value = 500;
    const LootFilter f = filter(c);
    check(f.needs_worth(), "mit Regel braucht der Filter den Wert");
    check(f.decide(item(LootClass::Weapon, LootTier::Normal, 499)) == LootShow::Dim, "499 unter 500");
    check(f.decide(item(LootClass::Weapon, LootTier::Normal, 500)) == LootShow::Normal, "500 reicht");
    c.min_value = 0;
    check(!filter(c).needs_worth(), "ohne Regel nicht");
    check(filter(c).decide(item(LootClass::Weapon, LootTier::Normal, 0)) == LootShow::Normal, "Wert 0 ohne Regel");
}

SACRED_TEST(loot_filter_exceptions) {
    LootFilterConfig c = config(LootMode::Hide);
    c.min_quality = LootTier::Set;
    c.hide_types = ~0u;
    c.min_value = 1000000;
    const LootFilter f = filter(c);
    LootItemInfo gold = item(LootClass::Other, LootTier::Normal, 5);
    gold.gold = true;
    check(f.decide(gold) == LootShow::Normal, "Gold wird nie gefiltert");
    check(f.decide(item(LootClass::Weapon, LootTier::Unique, 1)) == LootShow::Normal, "Einzigartiges nie");
    check(f.decide(item(LootClass::Armour, LootTier::Set, 1)) == LootShow::Normal, "Setteile nie");
    LootItemInfo quest = item(LootClass::Other, LootTier::Normal, 0);
    quest.quest = true;
    check(f.decide(quest) == LootShow::Normal, "Questgegenstände nie");
    check(f.decide(item(LootClass::Weapon, LootTier::Rare, 1)) == LootShow::Hidden, "Seltenes ist nicht ausgenommen");
}

SACRED_TEST(loot_filter_original_mode_and_reveal) {
    LootFilterConfig c = config(LootMode::Hide);
    c.hide_types = loot_class_bit(LootClass::Weapon);
    const LootItemInfo w = item(LootClass::Weapon);
    check(filter(c).decide(w) == LootShow::Hidden, "ohne Sonderfall: versteckt");
    check(!filter_with(c, kOriginal).active() && filter_with(c, kOriginal).decide(w) == LootShow::Normal,
          "Original-Modus: nie");
    check(!filter_with(c, kReveal).active() && filter_with(c, kReveal).decide(w) == LootShow::Normal,
          "gehaltene Taste: alle Namen");
    check(!filter_with(c, kOriginal | kReveal).needs_worth(), "ein Filter, der nicht wirkt, braucht auch keinen Wert");
}

SACRED_TEST(loot_filter_tiers) {
    const ItemValues v;
    check(plain_tier(v) == LootTier::Normal, "Qualität 0: normal");
    // Schwellen des Namens im Tooltip (hud::item_name_color): 5, 12, 15.
    const struct {
        unsigned q;
        LootTier tier;
    } rows[] = {{4, LootTier::Normal}, {5, LootTier::Magic}, {11, LootTier::Magic},
                {12, LootTier::Rare},  {14, LootTier::Rare}, {15, LootTier::Unique}};
    for (const auto& r : rows) {
        ItemValues q;
        q.flags = r.q << 16;
        check(plain_tier(q) == r.tier, "Stufe zur Qualität " + std::to_string(r.q));
    }
    ItemValues bonus;
    bonus.bonus_effect[3] = 811;
    check(plain_tier(bonus) == LootTier::Magic, "ein gefüllter Bonusplatz macht mindestens magisch");
    bonus.flags = 12u << 16;
    check(plain_tier(bonus) == LootTier::Rare, "Qualität geht dem Bonus vor");
    check(set_tier(v) == LootTier::Set, "ein Setteil ist Set");
    ItemValues other_bits;
    other_bits.flags = 0x10000000u | (0x11u << 24) | 0x2u | (0xFFu << 8);
    check(plain_tier(other_bits) == LootTier::Normal, "andere Bits der Flags zählen nicht");
}

SACRED_TEST(loot_filter_classes) {
    check(loot_class_of(cat::Weapon) == LootClass::Weapon && loot_class_of(cat::Shield) == LootClass::Shield &&
              loot_class_of(cat::Armour) == LootClass::Armour && loot_class_of(cat::Helmet) == LootClass::Helmet &&
              loot_class_of(cat::Boots) == LootClass::Boots && loot_class_of(cat::Belt) == LootClass::Belt &&
              loot_class_of(cat::Shoulder) == LootClass::Shoulder && loot_class_of(cat::Arms) == LootClass::Arms &&
              loot_class_of(cat::Greaves) == LootClass::Greaves && loot_class_of(cat::Gloves) == LootClass::Gloves &&
              loot_class_of(cat::Wings) == LootClass::Wings,
          "Kategorien der Ausrüstung");
    check(loot_class_of(cat::Ring) == LootClass::Ring && loot_class_of(cat::Amulet) == LootClass::Amulet &&
              loot_class_of(cat::Potion) == LootClass::Potion && loot_class_of(cat::Book) == LootClass::Book &&
              loot_class_of(cat::Rune) == LootClass::Rune && loot_class_of(cat::Upgrade) == LootClass::Upgrade,
          "Kategorien von Schmuck, Trank, Buch, Rune, Aufwertung");
    check(loot_class_of(0) == LootClass::Other && loot_class_of(cat::Cannon) == LootClass::Other &&
              loot_class_of(-3) == LootClass::Other,
          "alles andere ist other");
}

SACRED_TEST(loot_filter_parse_names) {
    LootMode m = LootMode::Dim;
    check(parse_loot_mode("HIDE", &m) && m == LootMode::Hide, "hide, Großschreibung egal");
    check(parse_loot_mode("off", &m) && m == LootMode::Off, "off");
    check(!parse_loot_mode("2", &m) && !parse_loot_mode("", &m) && !parse_loot_mode("dimm", &m) && m == LootMode::Off,
          "kaputte Modi bleiben ohne Wirkung");
    LootTier t = LootTier::Rare;
    check(parse_loot_tier("Magic", &t) && t == LootTier::Magic, "magic");
    check(parse_loot_tier("set", &t) && t == LootTier::Set, "set");
    check(!parse_loot_tier("legendary", &t) && !parse_loot_tier("3", &t) && t == LootTier::Set,
          "kaputte Stufen bleiben ohne Wirkung");
    uint32_t mask = 0;
    check(parse_loot_classes("potion, ring;Book", &mask) &&
              mask == (loot_class_bit(LootClass::Potion) | loot_class_bit(LootClass::Ring) |
                       loot_class_bit(LootClass::Book)),
          "Liste mit Komma, Semikolon und Leerzeichen");
    check(parse_loot_classes("armor", &mask) && mask == loot_class_bit(LootClass::Armour), "armor gilt wie armour");
    check(parse_loot_classes("potion,gold", &mask) && mask == loot_class_bit(LootClass::Potion),
          "gold ist erlaubt und ohne Wirkung");
    check(parse_loot_classes("none", &mask) && mask == 0 && parse_loot_classes("", &mask) && mask == 0,
          "none und leer sind die leere Liste");
    mask = loot_class_bit(LootClass::Belt);
    check(!parse_loot_classes("potion,sword", &mask) && mask == loot_class_bit(LootClass::Belt),
          "ein unbekannter Name verwirft die ganze Liste");
    check(format_loot_classes(0) == "none" && format_loot_classes(~0u).find("weapon,shield,armour") == 0,
          "Liste schreiben");
    uint32_t back = 0;
    check(parse_loot_classes(format_loot_classes(~0u), &back) && back == (1u << unsigned(LootClass::Count)) - 1u,
          "alle Klassen gehen hin und zurück");
}

SACRED_TEST(loot_filter_settings) {
    const UiSettings d;
    check(d.loot.mode == LootMode::Off && d.loot.min_quality == LootTier::Magic && d.loot.hide_types == 0 &&
              d.loot.min_value == 0 && d.loot_key == 'X',
          "Vorgabe: aus, Weißes ungewollt, keine weitere Regel, Taste X");
    UiSettings s = d;
    s.loot.mode = LootMode::Hide;
    s.loot.min_quality = LootTier::Rare;
    s.loot.hide_types = loot_class_bit(LootClass::Potion) | loot_class_bit(LootClass::Ring);
    s.loot.min_value = 250;
    s.loot_key = 0x11;
    const std::string text = format_settings(s);
    check(text.find("loot_filter = hide\n") != std::string::npos &&
              text.find("loot_min_quality = rare\n") != std::string::npos &&
              text.find("loot_hide_types = ring,potion\n") != std::string::npos &&
              text.find("loot_min_value = 250\n") != std::string::npos &&
              text.find("loot_key = Ctrl\n") != std::string::npos,
          "die Datei nennt alle fünf Schlüssel");
    const UiSettings back = parse_settings(text, d);
    check(back == s && back != d, "Schreiben und Lesen sind umkehrbar, die Gleichheit sieht die Regeln");
    UiSettings other = d;
    other.loot.min_value = 1;
    check(other != d, "Gleichheit sieht loot_min_value");
    other = d;
    other.loot_key = 'Z';
    check(other != d, "Gleichheit sieht loot_key");
    check(parse_settings("loot_filter = DIM\nloot_key = z\nloot_hide_types = Weapon, Ring\n", d).loot.mode ==
              LootMode::Dim,
          "Schreibweise egal");
}

SACRED_TEST(loot_filter_settings_broken_values) {
    UiSettings base;
    base.loot.mode = LootMode::Dim;
    base.loot.min_quality = LootTier::Unique;
    base.loot.hide_types = loot_class_bit(LootClass::Belt);
    base.loot.min_value = 77;
    base.loot_key = 'Z';
    const UiSettings r = parse_settings(
        "loot_filter = maybe\nloot_min_quality = 9\nloot_hide_types = weapon,sword\nloot_min_value = -5\n"
        "loot_key = F10\n",
        base);
    check(r == base, "kaputte Werte lassen alles beim Alten");
    check(parse_settings("loot_min_value = 12x\n", base).loot.min_value == 77 &&
              parse_settings("loot_min_value = 100000001\n", base).loot.min_value == 77 &&
              parse_settings("loot_min_value = 100000000\n", base).loot.min_value == 100000000,
          "Wert: nur ganze Zahlen bis zur Grenze");
    check(parse_settings("loot_key = I\n", base).loot_key == 'Z' &&
              parse_settings("loot_key = 1\n", base).loot_key == 'Z' &&
              parse_settings("loot_key = \n", base).loot_key == 'Z',
          "keine Spieltaste, keine Maustaste, nicht leer");
    check(parse_settings("loot_key = alt\n", base).loot_key == 0x12 &&
              parse_settings("loot_key = q\n", base).loot_key == 'Q',
          "Alt und freie Buchstaben");
    check(parse_settings("loot_hide_types = none\n", base).loot.hide_types == 0, "none leert die Liste");
}

SACRED_TEST(loot_filter_key_allowed) {
    check(loot_key_allowed('X') && loot_key_allowed('Z') && loot_key_allowed('A') && loot_key_allowed(0x11) &&
              loot_key_allowed(0x12),
          "freie Buchstaben, Ctrl und Alt");
    for (const char c : {'C', 'F', 'H', 'I', 'L', 'M'})
        check(!loot_key_allowed(c), std::string("Spieltaste ") + c + " nicht");
    check(!loot_key_allowed(0) && !loot_key_allowed(-1) && !loot_key_allowed(0x1B) && !loot_key_allowed(0x0D) &&
              !loot_key_allowed(0x79) && !loot_key_allowed('5') && !loot_key_allowed(0x75),
          "Esc, Enter, F-Tasten, Ziffern nicht");
    check(key_name(0x11) == "Ctrl" && key_code("ctrl") == 0x11 && key_code("Alt") == 0x12, "Namen für Ctrl und Alt");
}

// Das interne Menü (Reiter Spiel, auch im Original-Modus offen): Modus und Mindestqualität als Auswahl.
SACRED_TEST(loot_filter_menu_rows) {
    InternalMenu menu;
    UiSettings out;
    menu.load(UiSettings());
    check(menu.value("loot_filter") == 0 && menu.value("loot_min_quality") == 1 && !menu.take_settings(&out),
          "Vorgabe: aus und magisch, nach dem Laden nichts zu holen");
    menu.set_value("loot_filter", 2);
    check(menu.take_settings(&out) && out.loot.mode == LootMode::Hide && out.loot.min_quality == LootTier::Magic,
          "Modus hide: die Einstellung geht zurück, die Qualität bleibt");
    menu.set_value("loot_min_quality", 3);
    check(menu.take_settings(&out) && out.loot.min_quality == LootTier::Unique && out.loot.mode == LootMode::Hide,
          "Mindestqualität unique");
    UiSettings file;
    file.loot.mode = LootMode::Dim;
    file.loot.min_quality = LootTier::Rare;
    file.loot.hide_types = loot_class_bit(LootClass::Ring);
    menu.load(file);
    check(menu.value("loot_filter") == 1 && menu.value("loot_min_quality") == 2, "die Zeilen zeigen die Datei");
    menu.set_value("loot_filter", 0);
    check(menu.take_settings(&out) && out.loot.mode == LootMode::Off && out.loot.hide_types == file.loot.hide_types &&
              out.loot.min_quality == LootTier::Rare,
          "aus: die übrigen Regeln der Datei bleiben stehen");
    for (const char* id : {"loot_filter", "loot_min_quality", "dim", "hide", "normal", "magic", "rare", "unique"})
        check(!InternalMenu::label_of(MenuLanguage::German, id).empty() &&
                  !InternalMenu::label_of(MenuLanguage::English, id).empty(),
              std::string("Beschriftung deutsch und englisch: ") + id);
    check(InternalMenu::hint_of(MenuLanguage::German, "loot_filter").find("Original-Modus") != std::string::npos &&
              InternalMenu::hint_of(MenuLanguage::English, "loot_filter").find("original mode") != std::string::npos,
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

}  // namespace

// The tiers of real loot: quality 5 to 11 is magic, 12 to 14 rare, and a filled bonus slot is at least magic.
SACRED_TEST_DATA(loot_filter_real_drops) {
    const GameData& g = data(game_dir);
    const LootTables lt(g);
    const SetIndex sets(g.sets);
    DropContext c;
    c.creature_type = 76;
    c.creature_class = 2;
    c.creature_level = 10;
    c.hero_level = 10;
    c.player_kill = false;
    c.art_levels = 100000;
    Random rd(4242);
    int tiers[5] = {}, wrong_tier = 0, items = 0, gold_shown = 0, filtered = 0;
    const LootFilter plain = filter(config(LootMode::Hide));  // ohne Regel
    LootFilterConfig magic_up = config(LootMode::Hide);
    magic_up.min_quality = LootTier::Magic;
    const LootFilter wanted = filter(magic_up);
    for (int i = 0; i < 20000; ++i)
        for (const DropItem& d : roll_drops(lt, rd, c)) {
            if (d.kind == DropItem::Gold) {
                LootItemInfo gold;
                gold.gold = true;
                gold_shown += wanted.decide(gold) == LootShow::Normal ? 1 : 0;
                continue;
            }
            const LootTier tier = loot_tier_of(d.values, sets.set_of(d.type) != 0);
            ++tiers[int(tier)];
            ++items;
            const uint32_t quality = (d.values.flags >> 16) & 0xFu;
            if (tier != LootTier::Unique && tier != LootTier::Set && (tier == LootTier::Rare) != (quality >= 12))
                ++wrong_tier;
            if (tier == LootTier::Normal && quality >= 5) ++wrong_tier;
            if (plain.decide(item(loot_class_of(d.category), tier)) != LootShow::Normal) ++filtered;
        }
    std::printf("     Beute: normal %d, magisch %d, selten %d, einzigartig %d, Set %d\n", tiers[0], tiers[1], tiers[2],
                tiers[3], tiers[4]);
    check(items > 1000 && tiers[0] > 0 && tiers[1] > 0 && tiers[2] > 0, "real loot has plain, magic and rare items");
    check(wrong_tier == 0, "the tier follows the quality of the item");
    check(gold_shown > 0 && filtered == 0, "Gold bleibt sichtbar, ohne Regel filtert nichts");
}
