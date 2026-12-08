#pragma once
// Schmied: Sockel füllen und leeren, Stufe des Schmieds, Preis (docs/module-smith.md; GOG-Exe 2.28 selbst gelesen:
// Füllen 0x5BFF60, Werte addieren 0x5BFB60, Leeren 0x5C0430, Preis 0x6A2B20, Stufe 0x6A2230, Sockelbares 0x428780).
// Reine Rechnung auf Wertesätzen, ohne Spieldaten.
#include <cstdint>
#include <vector>

#include "gamedata/weapons.h"
#include "rules/balance.h"
#include "rules/types.h"

namespace sacred::rules {

constexpr int kSmithSockets = 4;    // das Fenster zeigt und füllt höchstens vier
constexpr int kUpgradeButtons = 3;  // Schleifen, Härten, Veredeln
constexpr int kSkillSmithing = 33;  // Schmieden des Zwergs
constexpr int kSmithTiers = 6;      // 0..5

// Sockel eines Gegenstands: die Arten ungleich 0 unter den acht (0x5BE9C0).
int socket_count(const ItemValues& v);
// Nimmt das Raster des Schmieds den Gegenstand (Waffen, Schilde, Rüstungsteile mit mindestens einem Sockel)?
bool smith_takes(int category, const ItemValues& v);
// Darf der Gegenstand in einen Sockel (0x428780): Ringe, Amulette, Schmiedeupgrades, Runen, sechs Questdinge.
bool socketable(uint32_t type, int category);

// Typ des Upgrades am Knopf 0..2 für die Stufe t des Schmieds; der Zwerg veredelt mit eigenen (8042 + t).
uint32_t upgrade_type(int button, int tier, bool dwarf);

// Stufe einer Kreatur als Schmied: Schwierigkeit, eins mehr beim Typ 367 (0x6A2230), höchstens 5.
int smith_tier(Difficulty d, uint32_t creature_type);
// Der Zwerg als Schmied mit dem Wert s der Fertigkeit 33: floor(min(0,025 s + 0,5, 5)).
int dwarf_tier(int skill);
// Preisfaktor des Zwergs 100 / (s + 79) als float; der Schmied rechnet mit 1.
float dwarf_price_factor(int skill);
// Bearbeitet der Zwerg einen Gegenstand dieser Stufe (0x5C8E90): höchstens Heldenstufe + s / 4.
bool dwarf_allows(int item_level, int hero_level, int skill);

// floor((0,05 P + 0,1 S + 500) n f) wie 0x6A2B20 auf der x87 mit 53 Bit: worth P des Gegenstands, waiting S der
// wartenden Teile (Rune 2000, sonst Satzpreis), sockets n alle acht (mindestens 1), factor f.
uint32_t smith_price(uint32_t worth, uint64_t waiting, int sockets, float factor);

// Anteil, den ein Wert eines gesockelten Teils bringt: abgeschnitten value (1 + (k + t) / 100), k 1, 3, 9 für
// Bronze, Silber, Gold (0x5BFB60).
int socket_share(int value, int kind, int tier);

// Füllt den nächsten Sockel mit `part` bei Schmiedestufe tier (0x5BFF60): merkt beim ersten Teil die Anforderungen
// in item.legacy (+0x7A..+0x80), hebt sie, addiert die Anteile, hängt den Satz an `socketed` und rechnet Stufe und
// verlangte Stufe neu (Stufe mindestens part_level, 0x5D409A). false, wenn kein Sockel mehr frei ist.
// Den Preis setzt der Aufrufer (rules::item_worth).
bool fill_socket(ItemValues& item, std::vector<ItemValues>& socketed, ItemValues part, int tier, int part_level);
// Leert alle Sockel (0x5C0430): Anteile ab (jeweils mindestens 0), Anforderungen zurück, Liste leer. Gibt den Satz
// des Sockels `index` zurück; index muss gefüllt sein. Der Preis bleibt, wie er war.
ItemValues empty_sockets(ItemValues& item, std::vector<ItemValues>& socketed, size_t index);

// Wertesatz eines gesockelten Teils, wie ihn die Werte des Trägers zählen: nur die Bonusplätze.
ItemValues bonuses_only(const ItemValues& part);

// Wert, mit dem der Händler rechnet: der des Gegenstands plus die Preise der Teile in seinen Sockeln (0x5BEC70).
uint32_t trade_worth(const Balance& b, const ItemValues& v, int category, const std::vector<ItemValues>& socketed);

}  // namespace sacred::rules
