#pragma once
// Runen und die Boni auf Kampfkünste (OpenSacred docs/re/arts.md "The runes" und "A creature's arts"). Eine Rune
// (Kategorie 28) nennt ihre Kunst in Items.pak +0x6A; gelesen wird sie von cItemUpgrade (0x5CD100): die Kunst muss
// in der Tabelle der Waffenkünste oder der Zauber die Klasse des Helden tragen, kommt auf Stufe 0 in seine Liste
// (0x580750) und steigt dauerhaft um eine Stufe (0x581F80), höchstens 255; ihre Partnerkunst (Vampirin Tag/Nacht,
// Dämon) mit ihr. Items und Sets heben dieselben Einträge zeitweise (Byte +7, HeroArt::temp_level).
#include <map>
#include <vector>

#include "gamedata/hero_template.h"
#include "rules/character.h"

namespace sacred::rules {

// Tabelle der Kunst für die Klasse: 2 Waffenkunst, 1 Zauber, 0 die Klasse kann sie nicht lernen.
uint32_t art_kind_for(int art_id, int hero_class);

// Partnerkunst, die mit art gelernt und gehoben wird (0x580750, Tabelle 0x891154), 0 keine.
int partner_art(int art_id, int hero_class);

// Liest eine Rune der Kunst art_id: lernt sie (und ihren Partner) oder hebt sie um eine Stufe. false, wenn die
// Klasse die Kunst nicht lernen kann oder sie schon auf Stufe 255 steht; dann bleibt die Rune.
bool read_rune(std::vector<HeroArt>& arts, int art_id, int hero_class);

// Setzt temp_level aller Künste neu aus den Boni der Items (Wirkung -> Stufen; die Klassenvarianten von Rundum,
// Hardhit, Attacke und Kick zählen füreinander, 0x52DA80, 0x581D40) und der Sets (Kunst -> Stufen). Ein
// Bonus, der 255 überschritte, entfällt. all: 1019 counts as a spell, not as a combat art (0x57AA18, 0x57AAAA), and
// the Dwarf gets nothing for his spells (0x57AA66).
void apply_art_bonuses(std::vector<HeroArt>& arts, int hero_class, const std::map<int, int>& items,
                       const std::map<int, int>& sets, const AllArtsBonus& all);

}  // namespace sacred::rules
