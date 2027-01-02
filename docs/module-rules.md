# Modul rules: Spielregeln ohne Grafik (Meilenstein 7 als Logik)

Paket `engine/rules/`, Test `tests/test_rules.cpp` (Filter `rules_`). Charakterwerte, Kampf, Gegenstände, Beute, Inventar, Sets und Kampfkünste als reine Rechnung: keine Windows-Header, kein Fenster, kein Zustand außer dem, den der Aufrufer hält. Alles im Namensraum `sacred::rules`. Abhängig nur von `engine/gamedata` (Tabellen) und `engine/core`.

Stand 05.12.2026: `sacred_test.exe <spiel> rules_` besteht mit 113 Prüfungen in 15 Fällen, das ganze Testprogramm mit 692 Prüfungen ohne Fehler. Gebaut mit W4 /WX ohne Warnung.

## Kennzeichnung und Quellen

- **belegt (Exe)**: selbst in der GOG-Exe 2.28 gelesen (Ghidra 12.1.4 über das MCP "rea", nur lesend), mit Adresse.
- **belegt (Test)**: eine Zahl aus einer Quelle oder den Spieldaten wird von `tests/test_rules.cpp` nachgerechnet; der Fall steht in Klammern.
- **übernommen**: Formel aus einer Quelle, dort mit Exe-Adresse als "confirmed by code" bzw. am Original gemessen, ohne eigenen Vektor im Test.
- **vermutet**: eigene Festlegung, wo die Quellen schweigen oder sich widersprechen.

Quellen, nur gelesen, keine Zeile Code übernommen:

- OS = OpenSacred (`_extern/zarcsis-OpenSacred`, Apache-2.0/MIT): `docs/re/fight.md`, `character.md`, `items.md`, `inventory.md`, `equipment.md`, `sets.md`, `blacksmith.md`, `trade.md`, `spawning.md`, `arts.md`, `docs/01-binary-analysis.md` §7. Adressen dort gehören zur GOG-Exe 2.28.
- OH = openheilig (`_extern/openheilig-research`, MIT): `engine/combat-formulas.md`, `formats/balance-bin.md`, `formats/generated/balance-keymap.tsv`. Die Adressen `sub_8xxxxxx` gehören zum Linux-Port von 2010 (LGP), dort live mit gdb gemessen; Balance.bin ist zwischen Windows und Linux bytegleich. Dateioffsets in OH zählen das Längenwort mit (Abbild = OH-Offset − 4).
- openheilig-engine (Godot) nur als zweite Meinung (Gewichtung, Kreaturstufe).
- Muster für den Aufbau: re-silver `engine/game/combat*`, `items_*`, `magic*` (eigenes Projekt, nur als Vorbild für Gliederung und Testart).

Spieltexte stehen in keiner Datei des Moduls.

## Dateien

| Datei | Inhalt |
|---|---|
| `types.h` | `Difficulty` (Bronze bis Niob), Schadensarten, Attribute, Heldenklassen, Klassenbits, `difficulty_factor` |
| `random.h` | `Random`: rand() der Laufzeit mit eigenem Zustand, `below`, `range`, `roll` (R(a, b) des Spiels), `chance` |
| `balance.h/.cpp` | `Balance`: benannte Offsets in Balance.bin (`bal::`), Sechserzeilen nach Schwierigkeit, Fertigkeitskurven, Wirkungssätze r0..r5 |
| `character.h/.cpp` | Erfahrungskurve, Punkte, Fertigkeitskurve, Attribute, Leben, Regeneration, Widerstände, A/D, Schadensfaktoren, `CombatBlock` für Kreatur und Held, Schwierigkeitszeilen, Kreaturstufen, Heldenvorlagen (`CharacterSheet`) |
| `combat.h/.cpp` | Grundkurve 0x43EEE0, Trefferchance und -wurf, Schadenswurf, Widerstand, WaffenAll, Schadensgrenze, Fernkampf, Gewichtung, `resolve_strike`, seltene Wirkungen, Kritisch, Gift, Niederschlag, Tempo, Erfahrung für Tötungen, Spawnstufe, Champion |
| `item_rules.h/.cpp` | Größe im Raster, Vorlage aus wpmod.bin, Itemstufe, Wert, Kauf/Verkauf, Anforderungen, Ausrüstungsplätze, Hände, Sockel, Gold, Tränke |
| `inventory.h/.cpp` | `InventoryGrid`: Zellraster, Platzsuche spaltenweise, Ablegen, Entfernen |
| `item_quality.h/.cpp`, `item_name.h/.cpp` | The quality pass of the item maker and the name it gives |
| `boss_loot.h/.cpp` | The own loot of the bosses and their treasures |
| `loot.h/.cpp` | `LootTables` (Kandidaten je Kategorie), `make_item` (Erzeugung aus Vorlage), `roll_drops` (Beute), Qualitätsschlüssel, Itemstufe der Beute, Tränke |
| `item_sets.h/.cpp` | `SetIndex` aus sets.bin, Zählung getragener Teile, Setbonus-Zeilen (nur Beispiele) |
| `arts.h/.cpp` | Kampfkünste und Zauber: Regeneration, Verkürzung durch Fertigkeiten, Tempo, Benutzen, Takt, Kombos, NPC-Stufe; die Sätze beider Tabellen (`art_tables.inc`) |

## Kennungskorrektur beim Vererben (offener Punkt aus docs/module-gamedata.md)

Belegt (Exe), gelesen am 05.12.2026:

- **`0x4257A0`** (Lader der Typtabelle) ruft in dieser Reihenfolge: bei gesetztem Byte `0x949908` Tabelle löschen, `0x429190` (liest ein Items-PAK), `0x4293B0` (Handkorrekturen des Clients, lädt darin auch `PAK/ITEMS%2d.PAK` über `0x429190`), dann immer `0x429950`, später bei gesetztem `0x949909` `0x434100` (liest Weapon.pak), danach bei gesetztem `0x949908` den Vererbungsdurchlauf im eigenen Körper.
- **`0x429950`**: Schleife über die Typen `0x20` bis `0x2C9` (32..713, Zeiger ab Tabelle + `0x1020` in Schritten zu `0x80`): ist `+0x20` weder 0 noch der eigene Typ, wird es der Typ (Meldung "Type %d %s hat Resid %d %s"). Gilt unabhängig von Weapon.pak.
- **`0x434100`** (Meldung "TypeManager::loadWeaponInfo"): je Weapon.pak-Zeile i (Satz `0x102` Byte, Typ bei `+0x80`) schreibt i als u16 nach `+0x18` des Typs; ist der Typ `0xFD5` (4053), wird Byte `+0x2E` des Typs 6; ist `+0x20` weder 0 noch der Typ, wird es der Typ (Meldung "Item hat falsche Resource"). Ohne Bereichsprüfung des Typs.
- **Vererbung in `0x4257A0`**: je Zeile mit Elterntyp p (`+0x24`) und Typ t (`+0x80`), beide `0 < x < 0x7E60`: 32 Wörter (128 Byte) von p nach t kopieren, u16 `+0x18` und u32 `+0x20` von t behalten, ein behaltenes `+0x20` von 0 wird t.
- Die Schalter `0x949908` und `0x949909` stehen im Abbild auf 1 und werden nur gelesen (alle Verweise sind Lesezugriffe oder Vergleiche), laufen also immer.

Ergebnis: **beide Korrekturen laufen**, openheilig beschreibt `0x434100`, OpenSacred `0x429950`; OpenSacreds "späterer Durchlauf" läuft in Wahrheit vor dem Lesen von Weapon.pak. Die Korrektur für 4053 hängt an einer Weapon.pak-Zeile dieses Typs, nicht unbedingt.

Umgesetzt in `engine/gamedata/items.cpp` (`apply_weapon_inheritance`, mit `loader_fixes`): erst die Typen 32..713, dann Stempeln mit 4053 und Kennungskorrektur, dann Vererbung. Belegt (Test `rules_inheritance_fix`): 7 Typen 32..713 korrigiert, 116 Weapon.pak-Typen, 2.374 vererbt. OpenSacred zählt 6, weil `0x4293B0` den Typ 135 (`SERAPHIM_holo.GRN`, `+0x20` = 132) schon vorher auf 135 setzt (Schreiben nach Tabelle + `0x43A0`, belegt Exe); der Endzustand ist gleich. Die übrigen Handkorrekturen von `0x4293B0` und `0x429950` (Winkel, Flags, Handschuhe, Tonprofile) bleiben offen.

### Vorschlag für symbols.txt (nur selbst gelesene Adressen)

```
TypeManager_LoadTypes 0x4257A0 f
Items_LoadPak 0x429190 f
Items_ClientChanges 0x4293B0 f
Items_ClientChanges2 0x429950 f
TypeManager_LoadWeaponInfo 0x434100 f
g_types_from_items 0x949908 l
g_types_weapon_info 0x949909 l
CRT_rand 0x849B40 f
```

## Zufall

- Belegt (Exe): `_rand` bei `0x849B40` (Ghidra erkennt die Bibliotheksfunktion von Visual Studio): Zustand im Fadenblock `+0x14`, Zustand = Zustand · `0x343FD` + `0x269EC3`, Rückgabe `(Zustand >> 16) & 0x7FFF`. Belegt (Test `rules_random`): Startwert 1 gibt 41, 18467, 6334, 26500, 19169.
- Übernommen (OS items.md, 01-binary-analysis.md §7): das Spiel setzt den Startwert mit `time()` beim Start (`0x815FC7`) und beim Anlegen der Engine (`0x60ACA9`) und an mehreren Stellen neu; feste Startwerte nur, wo ein Wurf sich wiederholen soll (Truhen `0x4A0705`, Sprüche `0x549A84`). R(a, b) (`0x443B20`): negative untere Grenze 0, negative obere 1, Tausch, gleiche Grenzen ohne Wurf, sonst `low + rand() % (high − low + 1)` (`Random::roll`).
- Festlegung: jede Regel bekommt ihr `Random&` als Argument. Gleicher Startwert und gleiche Aufrufreihenfolge geben dieselben Ergebnisse; das macht Tests und Wiederholungen reproduzierbar. Die Folge des Originals ist nur dort gleich, wo auch die Reihenfolge der Würfe gleich ist (das Original teilt einen Zustand für alles).
- Belegt (Test `rules_loot`): `1 + rand() % 10000` ist schief, weil rand() nur bis 32767 reicht (0..2767 viermal, der Rest dreimal). Der Qualitätsschlüssel 0 fällt daher in 0,84 % statt der 0,7 %, die die Gewichte nahelegen, Schlüssel 16 in 30,97 %, 17 nur in 49,26 %. Das Paket bildet das nach.

## Balance.bin

`Balance` liest das Abbild aus `gamedata::BalanceTable`. Namen und Offsets nach OH `balance-keymap.tsv` (Dateioffset − 4), im Test an den Werten belegt (Test `rules_balance`): BalStatOff 20, BalanceResPh/Fe/Ma/Gi 22/17/17/25, BalChar*D 220/440/220/440, BalChar*R 280/280/320/260, Kurven (off, s, w) wie WK 12/50/200, HP..VW 4/50/130, KO 12/50/300, Preise, Beute, Sockel, HealingPotion 120/200/300, Wirkungssatz 811 (r3 25, r4 2,5), StartLevMulti 20/60/100/140/180.

Sechserzeilen nach Schwierigkeit halten [Silber, Gold, Platin, Niob, global, Bronze] (übernommen OS `0x553D70`, OH): Bronze liest Index 5, sonst d − 1. Belegt (Test): ProzAW 0,65/1/1,5/2,5/4,5, ProzHP 1/1,1/1,25/1,4/1,5, ProzDmg 0,9 auf Bronze sonst 1, ProzRes 1/2,5/5/7,5/15, ProzExp 1/1,35/1,77/2,26/2,83, OffLevel 0/0/35/70/128, LevelKap 0/50/120/190/250, OffLevelProz 0/9/14/19/25, BaseOffLevel 0/1/3/5/8 (Bronze bis Niob). PotionDiv ist eine Fünferzeile nach Index d (1, 2, 3, 4, 5; belegt Test, OS nennt nur Bronze 1 und Niob 5).

## Charakterwerte

| Regel | Formel | Herkunft |
|---|---|---|
| Erfahrung Ende Stufe L | floor((L⁴ + 40 L³ + 150 L² + 200 L − 90) / 100) · 100, 64 Bit | OS `0x57F6E0`, OH live; belegt (Test `rules_experience`): 300, 1.200, 3.000, 5.900, 10.200, 16.400, 24.700, 35.600, 49.500, X(216) = 2.586.931.600, 13 → 14: 30.600 |
| Stufe aus Erfahrung | erste L mit Erfahrung < X(L), höchstens 216; Erfahrung unter X(216) | OS `0x57F8D0`, `0x57E160` |
| Punkte je Stufe | 1 Attributpunkt; je erreichter Stufe p ceil(n/2) Fertigkeitspunkte, n = gehaltene Fertigkeiten + noch zu lernende + die seit dem Aufstieg überschrittenen skilllearn-Stufen bis p; jede überschrittene Stufe aus skilllearn1..6 (3, 6, 12, 20, 30, 50) öffnet eine Wahl | OS, an der Exe gelesen (08.12.2026): Attributpunkt `0x57ED5D` (`0x580E90(7)`, Stats `+0x23`), n `0x57ED8C` bis `0x57EDD0` (Plätze `+0x24`, offen `+0x44`, Schwellen `0xAD4798` bis `0xAD47AC`), n · 0,5 + 0,5 abgeschnitten `0x57EDDE` (Konstante `0x890670`), Wahlen `0x57F3B1` bis `0x57F3D7`; Test `levelup_points` |
| Fertigkeiten zur Wahl | die 16 Bytes ab `Creature.pak +0x16` der Klasse ohne die gehaltenen, die ersten acht | `0x581070`; belegt (Test `levelup_points`, Seraphim 12, 25, 1, 3, 4, 10, 9, 22) |
| Fertigkeitskurve | v(s) = off + 2 (w − off)(1 − 1/(1 + (s − 1)/S)), 0 unter 1 | OS `0x566070`, OH; belegt: Waffenkunde 7 +52 %, 8 +58 %, Magiekunde 5 +39 %, 6 +46 %, HP..VW 50 128,73, BK..AW 50 198,10 |
| Stufenfaktor | F = (156 − BalStatOff) L / 156 + BalStatOff + 9 | OS `0x5796A0`; belegt: 29,87 (1), 37,72 (10), 165 (156) |
| Attribute | a = e + b + floor(b (L − 1)/10) + Itemboni, ≥ 0 | OS `0x5796A0`; belegt: 255 auf 130 = 3.544 (OH) |
| NPC-Fertigkeiten | Plätze nach Stufe 0 (< 3), 1 (3..6), 2 (7..20), 3 (21..35), 8; jede auf floor(L/3); Plätze sind die Bytes ab Creature.pak `+0x14` in Folge | OS `0x564D60`; Reihenfolge der Bytes belegt (Test `rules_creatures`, Skelett 32) |
| A, D | A = (a0 + a2)/2 + Item-A, D = 0,2 a0 + 0,8 a2 + Item-D; mal Faktor, abgeschnitten, wenn der Faktor nicht 1 ist | OS `0x956C80`, `0x568D70`; belegt: Wolf 13/16, Goblinkrieger 18,5/20,6, Seraphim 28,5/26,4, Gladiator 28,5/22,6 |
| Faktoren A/D | Start 1 (+ Items 809/810), jede Fertigkeit addiert v · 0,01 als float, das Produkt auf dem x87 | belegt (Test): Typ 200 L31 A 142, Typ 51 L78 D 851, Skelett 32 L10 A 47, L40 A 180 (Summe, nicht Produkt; nur Faustkampf zählt unbewaffnet) |
| Schadensfaktor | 1 + Items 805..808 + Attributanteil + Waffenkunde v/100; Attributanteil physisch (F b0/10 + e0 + g0)/220 (Fernkampf mit b2), Feuer (F (b0 + b2)/10 + 2 (e0 + e2) + g0 + g2)/440, Magie (F b4/10 + e4 + g4)/220, Gift (F (b1 + b5)/10 + 2 (e1 + e5) + g1 + g5)/440 | OS `0x57B2BF..0x57B3E8`; belegt: Seraphim 29,79-32,63, Gladiator 40,19-49,60, Wolf 3,33-4,43 |
| Kreaturboni | sechs Wörter Creature.pak `+0x2A` (Art, Ziel), Wert `+0x36`, Klasse `+0x3C`; x = Wert · s / 100 mit s = a0, a1, a3, a4, a2, a5, L für Art 1..7; Ziel 1..4 Schaden max + x, min + x/2 + 1 (unbewaffnet), 5..8 Widerstand + x | OS; belegt: Wolf, Goblinkrieger |
| Unbewaffnet ohne Bonus | max 0,15 (2 a0 + a2) + L/2, min 0,175 (a0 + a2) + L/2 | OS `0x546F80` |
| Itemboni mit Attribut | Wert · Attribut ganzzahlig, dann · 0,01 (Bytes 1..6 = a0, a2, a1, a3, a4, a5, vor den Itemboni) | OS `0x568C40`; belegt: Gladiator 801 von 11 · 33 = 3,63 |
| Widerstände | physisch (a3 + a1)/22, Feuer a2/17, Magie a4/17, Gift (a5 + a1)/25, plus flach, mal 1 + (F b1/10 + e1 + g1)/BalChar{P,F,M,G}R | OS `0x5796A0`; belegt: Seraphim 2,24/1,77/1,52/1,75, Gladiator 2,41/1,41/0/1,46, Faktor 1,2299 auf L5 |
| Leben | S = b0 + b3 + floor((L − 1) b0/10) + floor((L − 1) b3/10), g = 1,5 + 0,0039963233 max(0, 60 − b0 − b3), max = floor(S^g (a0 + a3)/S · 10/31) doppelt genau; dann Fertigkeit 10, Boss 2,5/Champion 2,0 (Typen 53, 137, 701 · 3, Klasse 10 · 1,8/2,8/4), Item 104 · 104/100, 0 wird 100, Nicht-Helden mal Stufenkurve · ProzHP. b3 and a3 of a foe on Platinum and Niobium are the raised ones, see below (`0x57D207` calls it after the raise) | OS `0x5658F0`, OH; belegt (Test `rules_health`): Seraphim 119, L3 155 und 161 mit zwei Punkten auf a0, Boss 577 L3 196 |
| Foes on Platinum and Niobium | only a creature hostile to the hero: b3 from its record · 1.5 (cut) or · 2, a3 grows from it before the item bonuses; start values of attack speed 170 or 200 and pace 160 or 190 (section "Speeds"), the bonuses of its gear come on top. Followers and peaceful creatures keep their b3 and speeds. The raise replaces a b3 written by `SetCV`. `SetNPCState` computes the values anew (`0x462BAC`), so the bonus comes and goes with the side; the life is only held at the new maximum (`0x565D43`) | read in the original, `0x579B27` to `0x579C42`; tests `creature_difficulty_*` |
| Stufenkurve Leben | Band i (erstes 0..2 mit s[i] ≤ L ≤ s[i+1], sonst 3), L · Steigung + w[i] ohne Abzug von s[i] | OS, OH; belegt: 0,7667, 0,7833, 0,8, 1,4 (60), 1,667 (100), 2,44 (216) |
| Health regeneration | Twice physical regeneration before gear, then active effects and Constitution. Hostile creatures use floor(1.5 a3) on Platinum and a3 on Niobium. Each tick at 0 < HP < maximum adds floor(value × rate × dt) to the accumulator. At 4096 or above, gain acc >> 12 and keep acc & 0x3FF. Rates are 36 in combat, 48 near an enemy and 128 otherwise. | `0x579C3C`, `0x57C367`, `0x567D62`, `0x562A22`. See the skill checks below. |
| Goldverlust beim Tod | floor(Gold/n), n = 20, 10, 7, 5, 2 | OS `0x53E4A8`; belegt: 500 → 475 |
| Heldenvorlagen | `sheet_from_template`: Klasse, Stufe 1, 5.000 Gold, Grundwerte = Creature.pak der Klasse, Fertigkeiten mit Basis + Bonus, angelegte Items über die Objektkennungen | belegt (Test `rules_heroes`): alle 8, die Werte der Seraphim und des Gladiators wie oben, Tempo 154 und Gang 132 der Seraphim (140 + 811, 130 + 812) |

Vermutet: Fertigkeit 11 (Rüstung) multipliziert jeden Widerstand mit 1 + v/100 der Kurve R..Ph/Fe/Ma/Gi; die Quellen sagen nur "and the skill 11 curve". Die Zuordnung Waffenart → Waffenfertigkeit (3, 4, 5, 6, 7, 13) steht in keiner Quelle; `HeroInput::weapon_skill` legt der Aufrufer fest. Die Gesamtsumme der Lebenspunkte auf Stufe 5 mit verteilten Punkten (OS nennt 204) wird nicht erreicht (198); unklar, welcher weitere Zustand dort einging.

## Schwierigkeit und Kreaturstufen

- Faktor f = 1,0/1,34/1,67/2,0/2,34 (OS `0x51CEF0`).
- Hochrechnen (OS `0x552230`): floor(L (1 + (P + x)/100) + B + 0,5), mindestens 1, P OffLevelProz, B BaseOffLevel, x Überlebensbonus floor(0,1 · 100 (1 − 1/(1 + (m − 1)/120))). Zurück (OS `0x5522D0`): bis B 1, sonst round((L − B)/(1 + P/100)). Belegt (Test `rules_kill_experience`): Bonus 0 unter 15 min, 1 ab 15, 5 ab 121.
- Spawnstufe von `CreateNPC` (OS `0x482510`, OH "CLAMP"): Heldenstufe in [Sektor-min + OffLevel, Sektor-max + LevelKap], dazwischen L + rand() % 2, dann hochgerechnet und beim Höchsten gehalten (OS spawning.md, Stufensetzer `0x564D60`). `fill_level` (`0x47C610`): unter dem Niedrigsten darauf gehoben, Wurf nach dem Band der Stufe, höchstens 300 und beim Höchsten gehalten. `champion_level` (`0x550E50`): Gegner + LevelUpChamp bzw. LevelUpBoss im Band. Belegt (Test `rules_first_levels`).
- Champion beim Erzeugen: rand() % 1001 < HarteSau 20 (OS `0x47E6B7`); belegt etwa 2 %.
- Kampftest (OS `0x542B20`): r = (E + 9)/(H + 9) > t und (r − t)/(UnterExpVoll − t) > 0,04.

## Kampf

Ablauf `resolve_strike` nach OS `0x56B130` (übernommen; jeder Schritt mit Vektor, wo die Quelle einen nennt):

1. Verteidiger-NPC unter einem Angreifer über Stufe 6: D · f, Widerstände · 2f (f < 1) bzw. · f, f = Gewichtung `0x551530` mit E = Verteidiger, H = Angreifer, mindestens 0,04. Belegt: Seraphim L20 gegen Goblin L5 f 0,04, gegen L18 0,54023.
2. Abwehrbewegung: D · 2, Held · 8 und seine Widerstände · 2. Belegt: 0,370 → 0,068.
3. Boss/Champion: A · AWFakBoss 1,5 / AWFakChamp 1,3, D · VWFakBoss 2,0 / VWFakChamp 1,5.
4. Schwierigkeit nur zwischen Kreatur und Spieler: Kreatur → Spieler A · ProzAW und jeder Wurf · ProzDmg; Spieler → Kreatur D · ProzAW und Widerstände · ProzRes. Only for a rolled strike: with fixed damage (the spells of the hero) `0x56B939` jumps to `0x56C156`, past this step (`0x56BC1E`..`0x56BC73`), so a creature resists a spell on Niobium as on Bronze. Steps 1 and 2 still change the resistances (`0x56B8E5`, `0x56C6CF`). Read in the original, test `rules_difficulty_resistance`.
5. Zuerst würfelt der Wertesatz des Getroffenen seinen Schaden (belegt Exe, `0x56B6CC` ruft `0x568D70`; niemand liest ihn). Feste Schäden treffen immer; sonst würfelt der Angreifer (`0x56B965`), dann die Chance A/(A + D) (Grundkurve mit k = 1). Belegt: 0,313 (Goblin gegen Seraphim), 0,424837 (OH live). After a hit of a player every kind of damage, rolled or fixed, is multiplied with the survival bonus 1 + `LongivityCombatFactor` (0.5) times the curve 1 − 1/(1 + (m − 1)/120), before the resistance (`0x56A50F`..`0x56A640`, `0x56C1B2`..`0x56C303`; `survival_damage_factor`). m are the full minutes in combat stance since the hero's last death: 0 % up to the first, 4.9 % after 14, 24.9 % after 120. The original counts milliseconds at `+0x570C` of the hero's statistics while bit `0x8000` of his word `+0x200` is set (`0x424A60`, called at `0x60E692`) and starts again at his death (`0x4246D0`); the engine counts while his regeneration is that of a fight (`HeroFight::survived`, section `SURV` of the save). Not built: another 10 % (times 1 to 2.34 by difficulty) if byte `0x1C` of the table at `+0x4F8` of the hero is 6 or more (`0x56C240`), its meaning is unknown.
6. Trefferwurf (belegt Exe, `0x56C10A`..`0x56C12E`): Treffer, wenn (rand() % 1001) * 0,001f <= Chance, gerechnet in der Genauigkeit des x87. Nach einem Treffer mit einer Waffe folgt rand() % 100 für die Betäubung 862, auch ohne die Wirkung (`0x56D685`, `StrikeContext::attacker_weapon`). Test `rules_strike_order`.
7. Schadenswurf je Art (belegt Exe, `0x569F61`..`0x56A4BF`): Hundertstel unter 100, Zehntel unter 1.000, Einheiten unter 10.000 (Stufe nach physischem Höchstwert); die Enden mal 100 bzw. 10 auf dem x87 abgeschnitten (3,33f gibt 332), negatives unteres 0, negatives oberes 1, gleiche Enden ohne Wurf, sonst lo + rand() % (hi − lo + 1); ab 10.000 (max − min) r 0,01 + min mit r = 0..100; alle unter 1: physisch 15.
8. Widerstand je Art: d (1 − 1/(1 + d/r)^k), bei k = 1 d²/(d + r); |r| ≤ 0,001 heißt d/r = 10.000. Exponent für eine Kreatur n Stufen über dem Verteidiger: Anteil p = (1 + n/100)/2, k = −ln(1 − p)/ln 2. Belegt: 19,467 → 17,457 (OS), 23,292 → 21,247356 und mit k = 2 21,186 → 20,992071 (OH live), k = 7,64 bei n = 99 und 6,64 bei n = 98 und ≥ 100. Die Klemme greift deshalb erst bei p ≥ 1 (vermutet aus den Vektoren; OS schreibt "p held to 0..0.99").
9. Mal BalanceDmg · BalanceRes · (100 − Dämpfung)/100, Dämpfung Creature.pak `+0x42 + 5 Art + d` (OS, OH `[info + diff + 0x42 + 5*i]`).
10. Summe; Kreatur → Spieler (nicht Boss/Champion) mal Stufenfaktor WaffenAll (Zauber MagieAll) nach der Stufe des Angreifers, wie sie ist (`+0x3FE`, nicht auf Bronze-Maßstab): Band i, W[i] + (W[i+1] − W[i])/(L − AllOverLv[i]) als Teilung (OS `0x56A890`). Belegt: 0,65, 0,625, 0,6125, 0,75, 0,667, 0,85, 0,76, 0,95, 0,855 für L 1, 2, 4, 5, 10, 11, 20, 21, 40; L 0 unendlich.
11. Grenze an Spielern: (6 (E + 9))^1,5 · 0,32258 · m, m = 0,5/0,625/0,75/0,875/1 (OS `0x56DA04`). Belegt: 75 (L1 Bronze), 150 (Niob), etwa 1.358 (L60).
12. + 0,5, abgeschnitten; Ereignisfaktor (0 < f < 500, f ≠ 1); mindestens 1.

By the types of both sides (read in the original, tests `creature_strike_*`):

- An attacker of type 94 (second big demon) does half of all four damages, rolled or fixed, before the resistance (`0x56C386` to `0x56C3ED`).
- An attacker of type 189 or 334 does 1,000 times the sum of step 10 to a victim of type 188 or 245 (`0x56D070` to `0x56D09F`).
- A strike of 189 at 188 lands even when its roll misses, the roll is drawn all the same (`0x56C134` to `0x56C14B`).

Belegt (Test `rules_hit_and_damage`): Goblin mit festem Wurf 21,63 gegen die Seraphim auf Bronze: jeder Treffer 11 Leben (21,63 · 0,9 = 19,467 → 17,457 → · 0,65 = 11,35), Trefferquote gleich A · 0,65/(A · 0,65 + D).

Weitere Regeln (übernommen, Vektoren belegt in `rules_effects`):

- Seltene Wirkungen (OS `0x5F23A0`): (1 − a/(b + v)) 100 + 0,5 in 0..c, Standard (100, 100, 90), Wurf rand() % 101 < Chance. Betäubung 862 (300, 301, 75): Wert 10 → 4,04 %.
- Kritisch 859 (100, 100, 98): Schaden floor(m d/10), m = rand() % 11 + 15 (· 1,5 bis 2,5).
- Gift (OS `0x56DFB3`, `0x560340`): nur bei p > q (belegt Exe, `0x56DFCF`), wirkt bei p − q > 99 oder > rand() % 100 + 1; Takt (dt ≤ 0,3 s) gesammelt = floor(dt v 100 + gesammelt), ab 100 und > 99 v Schaden max(1, floor(gesammelt/100)). Belegt: etwa 8 je Sekunde bei v = 8. Vermutet: v = (p − q) · 0,1 und Dauer p/q (OS beschreibt den Wert unklar).
- Niederschlag (OS `0x56E366`): (Angreiferstufe − 4 + (rand() & 1)) > eigene Stufe und Schaden ≥ Leben, höchstens zweimal bis zur nächsten vollen Heilung; ein Neuntel des Lebens bleibt, höchstens bis auf 1. Belegt: 17 Leben, Goblin L15: auf 1, noch einmal, der dritte Treffer tötet.
- Speeds of a figure and what gear above its level costs: section "Speeds" below. Rate of the strike motion: speed / 100 · chain · GameSpeed · own factor of the motion (OS `0x4E5229`). Proven (test `rules_curves`): Gladiator 146/174/220.
- Fernkampf (OS `0x56B449`): A-Faktor 1 bis FernAWMin 250, linear bis 0,75 bei FernAWMax 1.000, dahinter 0,25.

### Speeds

Read in the original (`Stats_Recompute`, `0x5796A0`). Code: `engine/rules/gear_burden.*`, used by `compute_hero_block` and `compute_creature_block`. Tests: `tests/test_speeds.cpp`.

| | Attack (`+0x3C`) | Cast (`+0x3E`) | Pace (`+0x40`) | Lowest |
|---|---|---|---|---|
| Wood Elf, type 5 (`0x579ADA` to `0x579AEF`, `0x57D1B7` to `0x57D1DF`) | 100 | 100 | 120 | 80 |
| everyone else (`0x579AF5` to `0x579B01`, `0x57D299` to `0x57D2BC`) | 140 | 120 | 130 | 100 |

Only creatures hostile to the hero start at 170 and pace 160 on Platinum, 200 and 190 on Niobium ("Foes on Platinum and Niobium" above), followers and peaceful ones at the values of the table. The highest is 220.

Order: start value, items (811 attack, 812 pace) and sets, running arts as a factor on all three (`0x57C37D`), the skill of the weapon on the attack, gear above the level, the night form of the Vampiress (15 off all three, `0x57CA2E`), limits.

- **Weapons** (`0x57C6BB` to `0x57C7A0`): the highest own level `R` (`+0x19` of the item values, not the required level at `+0x14`) of the held weapons counts. Above hero level `v` plus skill `S` of what is held, `((S + v + 9) / (R + 9))²` of the attack speed is left. Example: staff 3809, level 8, at level 1: 140 to 48, held at 100.
- **Armour** (`0x579FBF` to `0x57A153`): categories 6, 13, 17 to 19 and 21 to 25. The same share with the armour skill (11), but only `W` percent of the loss reach the pace: `1 - W / 100 · (1 - share)`. `W` is word 6 of the template in `wpmod.bin`; no template, 0 or 1000 and more: no loss. Of all pieces only the worst counts.
- **Tooltip** (`0x5C5E63` to `0x5C5F7B`, values from `0x5C8B00`): text 1169 for weapons, 1168 for armour and shields, then the loss as `- %5.2f%%`, between the protection and the level. Not shown when 1 percent or less is lost or left. A weapon is judged by its own skill here (`0x578ED0` with its type), not by what the hero holds.

Not rebuilt: items with a bonus of condition `0x2000` and a level far above the hero take one single point off the cast speed (`0x57C9DC` subtracts the share instead of multiplying), and the higher limit of 260 under flag `0x10000` (`0x57D153`).

### Erfahrung für Tötungen

`kill_experience` nach OS `0x57D860` (übernommen): a + E b (Creature.pak `+0x08`, `+0x0A`, E auf Bronze-Maßstab); · ProzExp; auf Bronze bis Gold · (LevelKap/H)² über LevelKap (LevelKap roh nach Index d: 50, 120, 190); Boni als Summe (843 in % der Basis, blauer Trank + 0,5, Team + 0,07 je Mitglied); Boss · 2, sonst Champion · 1,5; · Gewichtung (0,04 bis t, (r − t)/(1 − t), 1 bis ObereEXPVoll 1,1, dann 1,1/r); · Abklingen 0,985^(H − 99) ab 100, 0,98^(H − 99) ab 125, 0,975^(H − 109) ab 150 (OH `sub_8213ED6`); · Ausblenden ab StartLevMulti[d + 1] + 10 bis [d + 2]; mindestens 1. Belegt (Test `rules_kill_experience`): Goblin (9 + 18 L) L2 an L2 45, mit blauem Trank 67, L4 an L1 68, an L2 75, L1 an L1 27; Gewichtung L80 an L92 0,2.

Teilung in der Gruppe (`rules/party.h`, OS `fight.md`: "In a party the kill is shared by Teambonus^min(n − 1, 3) and each member's (L + 9)² over their sum", übernommen): der Topf wächst mit Teambonus^min(n − 1, 3) (Balance.bin `0x1118`, belegt `net_world_party_split`: 1,33 in der GOG-Fassung 2.28), dann bekommt jedes Mitglied `Topf (L + 9)² / Σ (L + 9)²`, mindestens 1. Ob "shared by" den Topf vergrößert (hier angenommen) oder teilt, ist aus der Quelle nicht zu entscheiden (Annahme); die Gruppe im Mehrspieler: docs/module-net.md "Erfahrung in der Gruppe".

Nicht umgesetzt: der "multiplayer bonus" in der Reihenfolge der Quelle (dort genannt, ohne Wert), Gefolge und Reittiere.

## Gegenstände

| Regel | Formel | Herkunft |
|---|---|---|
| Größe | 4007 2 x 2; sonst Weapon.pak `+0x1C`/`+0x1D`; sonst Waffe 1 x 3 (1 x 4 für 1715-1717, 1736, 1763, 1766), Rüstung und Schild 2 x 3, Buch 1 x 2, Helm, Stiefel, Schulter, Arme, Beinschienen 2 x 2, Gürtel und Handschuhe 2 x 1, sonst 1 x 1 | OS `0x428D60`; belegt 7901 1 x 3 |
| Vorlage | erste in wpmod.bin, deren Wörter 0..min(5, Wort 5) den Typ halten; feste Typen 2000-2999, 6500-7999 folgen höchstens sechsmal dem Elterntyp | OS `0x42CA70`, `0x5D5080` |
| Itemstufe | D = Σ (min + max)/2 (Σ max, wenn alle min 0), T = max(D + Σ Widerstand, 1), mit Vorlage 100 T/S, x = max(T − 25, 1) · 100/250, Stufe floor(x + 0,5) ≤ 255, 0 → 1; verlangt floor(max((L + 9) 0,8 − 8,5, 1)) | OS `0x5D3AB0`; belegt: Stab 3809 (S 113) Stufe 8, verlangt 5; Stufe 30 verlangt 22 |
| Wert | d = Σ (min + max)/2 · PriceD (1, 2, 2, 1,7), floor(0,4 d² + 10 d + 300); r = Σ Widerstand · PriceR (2, 1, 2, 1,5), + floor(0,9 r² + 21 r + 450); A: + 0,4 A² + 3 A, D: + 0,4 D² + 4 D; Boni: ohne Attribut und r3 = 0 Wert · PriceBoni (100, 90, 40, 30, 20), sonst Faktor + floor(min(v f/r4, r3))/10; · Faktor, · (1 + q/8) (Schmuck 1 + q/2), · 1,1 je Sockel 1..3; Rune /50; 0 → Satzpreis; · PricePromille | OS `0x5D3AB0`; belegt: 7901 = 1.120 (713 → 738 → 747 → · 1,5), und bei 2.618 von 3.191 Weapon.pak-Sätzen ohne Sonderwirkung gleich dem Satzpreis |
| Kauf/Verkauf | k = 1 − (1 + t)^−e, t = 1/Handelsstufe (10 ohne), e = −ln 0,9/ln 1,5; Kauf floor((1 + k) B); Verkauf S = floor((1 − k) B), M = 0,6 (10 C/(L + 9)) L²/15 + 15 L (s + 20), floor(S M/(S + M)) | OS `0x43C350`; belegt: Trank 400 → 125, 7901 → 200, Schriftrolle 600 → 155, Rune 6 → 2, Kauf 585 |
| Anforderungen | Klassenbits (keins oder alle jeder, Bit 6 keiner), Stufe `+0x14`, Stärke `+0x15`, Geschick `+0x16`, Charisma `+0x17`, Ausdauer `+0x18`, Fertigkeit `+0x1A` ≥ `+0x1B` | OS `0x54ABE0` |
| Ausrüstungsplätze | 19 Plätze, Kategorie je Platz, Hände (links Schild, Fackeln 5632/5633, Waffenarten 12 und 14), Plätze je Klasse nach der Fenstertabelle | OS `0x43EFC0`, inventory.md §4; belegt (Test `rules_equipment_inventory`) |
| Hände | Art 3, 7, 12 links; 0, 1, 5, 6, 10 beide möglich; sonst rechts; zweihändig 2, 3, 4, 7, 12 und Fäuste 4067-4072; Klassengrenzen Zwerg (nicht 4, 7, 12), Dämon (nicht 7), Art 3 nur Gladiator und Zwerg, 1800-1804 niemand | OS `0x5CEC00`, `0x5CECD0`, `0x6E09C0` |
| Sockel | rand() % 1000 < 250 einer, dann je rand() % 1000 < 333 ein weiterer bis zur Familiengrenze (Balance.bin Tabelle 1); Art t + floor((rand() % 251)/100) in 1..3, t 0/1/2 | OS `0x5D2E40`; belegt: 25 %, zweiter 33 %, Grenzen Schwert 3, Zweihänder 4, Ring 0 |
| Gold | g = 20 + floor((L − 1) 1980/100), Menge g − floor(g/6) + rand() % (floor(g/3) + 1); Haufen 5132..5135 nach Stufe | OS items.md "A pass"; belegt: 17-23 (L1), 165-231 (L10); Würfe 1 von 13/7/4 als rand() % n == 0, jeder vor seiner Stufenprüfung (selbst gelesen, `0x55A764`) |
| Heiltrank | HealingPotion (120, 200, 300)/PotionDiv, höchstens 100 % des Höchstlebens, nur unter Max | OS `0x5CA9E0`; belegt: 40 von 119 → 119 |
| Inventar | Rucksack 20 x 8, Lager 20 x 10; Suche spaltenweise von links, jede Spalte von oben (Modus 0, Aufheben) | OS `0x5DABA0`; belegt: die Vorlagen liegen genau so (Tränke 0, 20, 40, Fackel 60) |

**Skill levels of the hero** (`0x582450`, 2027-01-02): every check of the original takes the learned level (`+0x2C` of the skill block at hero `+0x3A8`) plus the bonus of items and sets (`+0x34`), at most 255, and only for a skill the hero holds. Callers read in the program: the requirement check `0x54ACA8`, the two price paths `0x5DEEF5` and `0x5BEE2A`, the tooltip `0x5C57D8` and `0x5C66C8`. In the engine `HeroCharacter::requirements()` carries this sum to requirements, loot, merchant goods and prices. The tooltip shows "text 1108, skill name: level" for an item that needs a skill, red while it is missing (`0x5C66C8`), and a hero who can trade sees the item's own worth in brackets behind the price (`0x5C57D8`, format `%s: %d (%d)`; assumption: without what sits in the sockets, and in every window).

### Potions

Read in the original: use `0x5CAA60`, events 6 to 8 in `0x52E590`, effects in `0x582D50`. Code: `engine/rules/potions.*`, the hero's state in `engine/game/hero_potions.*`, drinking in `engine/hud/hud_potions.cpp`.

| Potion | Types small, medium, large | Effect |
|---|---|---|
| purple, against undead | 5168, 5142, 5137 | while it works, undead the hero kills do not stand up again |
| blue, of the mentors | 5169, 5143, 5138 | while it works, a kill pays half its base experience on top (`0x57DC68`) |
| green, antidote | 5170, 5144, 5139 | takes 25, 50 or 100 % off the strength of the poison; from 90 % on the poison ends. The time of a weaker poison stays |
| yellow | 5172, 5146, 5141 | fills the combos (`combat/kampfkuenste/combos.md`) |

- **Time** of purple and blue: Balance.bin, five f32 by difficulty for each size, blue from `0x1124`, purple from `0x1164`. 90 s on Bronze for every size, 40, 60 and 75 s on Niobium (`potions_seconds`). A second potion does not add up: the longer time counts.
- **Use**: these four are always used up, the antidote also without a poison. Types 5059 to 5064 lie on the belt, have no effect and stay. A right click in the backpack drinks too.
- **Choice** of the belt and the key (`0x5DA8C0`): of the healing potions the one that heals least and still more than the missing percent of health, else the first, row by row. Of the other kinds the one in the last row that has any.
- **Saves**: section `POTN` (`module-savegame.md`).
- `assumption:` death ends the potions and the poison; what the original does then was not read.
- Poison on the hero hurts each second by its strength and can kill. Nothing poisons the hero yet: strikes of creatures do not set it.
- In a group the host pays the kills. A guest under the blue potion sends the half as 50 more percent of effect 843, which is the same sum.

Vermutet: der Sell-Term 15 L (s + 20) ist GoldXLev 300/20 (OS nennt GoldXLev und die 15 ohne Herleitung). Die Werte in Weapon.pak `+0x19`/`+0x14` stimmen nur bei 409 von 3.466 Sätzen mit der Stufenformel überein; der Client rechnet sie beim Laden neu (OS), die Datei hält ältere Werte. Die Sonderwirkungen 840..867 mit eigenen Preisschlüsseln sind im Wert nicht umgesetzt.

## Erzeugung und Beute

`make_item` (OS `0x5D5080`, übernommen): Stufe ≤ 216/MinLevelFactor = 270; ohne Vorlage, Bücher (`0x10`), Runen (`0x1C`) oder Wort 38 = 29 bleibt der Satz; f = 25 + 2,5 L; Mindeststufe Wort 39/0,8; Schaden nach Budget p = max(S f/100 + 0,5, 1) in der Reihenfolge Feuer, Magie, Gift, physisch mit Difficulty-Term d = 0/0,34/0,67/1/1,34, Normalisierung und Spanne w/100; Widerstände mit gleichem Budget; A und D floor(R · f · 0,01) mit dem float 0,01; Dreiergruppen (Klassenbit 10..17, Fertigkeit > 100); Flags `0x10000000` und oberes Byte `0x11 + d`; ein magischer Bonus; Sockel; Stufe und Preis nach den Formeln oben. Belegt (Test `rules_loot`): Dolch 1712 auf L1 Bronze nur physisch 12-15 in 84,6 % (gemessen 84,6 %), A 5-21, auf L4 16-19.

`roll_drops` (OS `0x533BA8`, `0x559BF0`, übernommen): N = WurfAnzahl + R(1, 3) für Champions (B 35), + R(1, 4) für Bosse (B + 50), außer "zu schwach"; Spielertötung B + 0,5 Überlebenskurve (minutes as in "Kampf", step 5) + √(100 · Glück); je Aufruf P = 350 (Boss/Champion · 2, Gier); je Durchgang rand() % 1000 < P, dann P − 1000; Qualitätsschlüssel aus den 18 Gewichten mit m = 1 + min(B, 700)/100 und g = 10 (0,85 f + 0,15); Art: Trank 180, Rune (`rune_factor`), Gold 300 (Klasse 6 immer, Geister 600), Waffe 330, Rüstung 880 aus 11 Kategorien, sonst Ring (2 von 3) oder Amulett, kein Typ: Dolch 1712 (Würfe und Reihenfolge in `module-combat.md`, "Beute: Arten und Würfe"); Stufe nach Schlüssel (2..15 R(lo, hi), 16 lo, 17 R(lo/2, lo), hi = floor(1,05 lo + 0,5) mit 1,05f auf dem x87). Belegt: 0,35 Gegenstände je gewöhnlicher Kreatur, Mischung ohne Runen 18 % Tränke, 25 % Gold, 18 % Waffen, 34 % Rüstung, 4,4 % Schmuck (OS: 18/25/19/34/5), mit r = 2 sind 8,3 % Runen, Boss über 1,5 je Kill, hi 10/31/52 bei lo 10/30/50. Die Typwahl nimmt die Stufe der Kreatur (Wort 39 höchstens min(L, 28) plus Zittern und höchstens L) und läuft vor dem Wurf der Itemstufe; "mindestens 1" würfelt zweimal (OS items.md "A pass"; Test `rules_first_levels`).

**Typwahl** (`0x5C7FA0`, `pick_type`, 08.12.2026, an der Exe gelesen): jeder Kandidat würfelt sein Zittern neu (`0x5C81ED`): bis Stufe 5 ist es 1, darüber R(1, k) mal R(1, k) mit k = min(3, h / 3), h = min(L, 28), das Produkt ohne Grenze (bis 9). Wort 39 höchstens h plus Zittern und höchstens L, Wort 40 höchstens der Schlüssel, `Weapon.pak +0x94` und `+0x99` unter h plus Zittern (nicht für die Kategorien 30 und 31 und nicht, wenn der Aufrufer sie überspringt). Die Untergrenze floor(h / 2 - 15) für `+0x99` (`0x5C8161`) ist bei h bis 28 immer 0 und wirkt nie. Nicht gewählt werden Setteile, Sätze mit Bit `0x100000` und Unikate (Bits 16 bis 19 alle gesetzt) der Vorlage 29 (`0x5C84B1` bis `0x5C85FE`). Letzter Zug: mit gefragter Klasse in einem von zwei Fällen einer der Kandidaten; sonst in einem von zwei Fällen bis zu drei Würfe, bis der Held am Rechner das Stück benutzen kann (`0x54ABE0`), der dritte gilt immer. Nicht umgesetzt: die Würfe, deren Ergebnis die Exe verwirft, und die Klassen aus Modellnamen (`0x440560`). Test `rules_first_levels`.

**The bonus lists** (`0x5D4CE0`, `0x5E2310`, `0x5E3800`, 2027-01-02, read in the program; `rules/magic_bonus.cpp`): 140 of the 1,010 bonus entries of `wpmod.bin` name a list (word 3) in place of an effect. The program holds 34 of them, compiled in: 1 to 13 skills (600 + number), 14 to 34 combat arts and spells. One element is drawn with `rand() % count`, no roll for a list of one. On an item that every class may use the condition takes the hero type of the art (`0x52DBA0`). The value asks the effect of the entry, not the drawn one: a skill from a list grows by (level + 9) / word 4 like an art, not by word 5 (`0x5D4FE6`). Eight entries name neither an effect nor a list: the original writes a value that nothing reads, here the slot stays empty.

**The quality pass** (`0x42BF40`, `0x5D2E40`, `0x5D1750`, `0x5D1370`, `0x5D1660`, 2027-01-02, read in the program; `rules/item_quality.cpp`):
- The maker gets a key from 0 to 15. `Balance.bin` table 3 makes the wanted quality of it: 0 to 7 stay, 8 to 15 give 9, 11, 13, 15, 18, 21, 25, 25. Every caller brings its own key: a drop 16 less its own (16 and 17 give 0, a missing unique or set piece 14), a merchant the one of its trading roll, a creature's gear the second `rand() & 3`, its dropped or thrown weapon 0, a chest one rolled from the weights (`0x5D57C0`, at most 11, 15 where the script says so), a quest's reward one rolled by its step (`0x4AC940`, at most 14).
- The fresh item has a quality already, from the steps its bonuses are worth. In the shipped data that is above 0 only for a few items besides rings and amulets. Each socket raises it and the cost of a further step by a tenth.
- Key 0 takes away every bonus but the first slot, on a ring or an amulet that one too. The quality such a ring had stays (an oddity of the original).
- Below the wanted quality the missing steps are shared out to slots from the second on, a ring, an amulet and the horse's gear put them into one. Each slot draws a kind that the item does not have yet: damage, its multiplier, attack or defence, speed, regeneration, an attribute, an art, a skill or a special effect of the family (`Balance.bin` table 1). A bonus that the steps cannot pay for falls away.
- What is left over then raises the damage of the item. The quality is written last, at most 14, into the bits 16 to 19 of the flags. It colours the name (from 5 blue, from 12 yellow) and raises the price.
- Classes: an item without a class is for all. The original first looks for a class in the name of the type (`0x440560`). Of the types that are made and have none in their record this meets only the gladiator's gauntlets, and it leaves those out.

**The name of a made item** (`0x5C3130`, OpenSacred items.md, taken over; `rules/item_name.cpp`): a key of `global.res` from `Gen_`, the quality (`st_` below 5, `kl_` below 9, `mi_` below 13, `gr_`), the element, the word of the family and a digit from 1 to 5 by the number and strength of the bonuses. Without such a text the generic name `EWT_` and the word. Gauntlets and mage's staffs keep the name of their type or take one by their leading element. The key travels with the item, into the save and over the network. Assumption: the class of a creature's weapon without a family comes from the model name in `items.pak`, the original reads its own table of type names.

**The loot of the bosses** (switch `0x533E2E`, treasure `0x5516B0`, 2027-01-02, read in the program; `rules/boss_loot.cpp`): only for a creature with the mark of a boss, after the rolls for champions and bosses. Each case adds to the bonus B (`Balance.bin` from `0x1224`) and to the calls N, and may leave a treasure or an item of its own.

| Creature type | B | N | Treasure (chance per mille, keys, levels above) or item |
|---|---|---|---|
| 52 dragon, 144 god, 348 crab queen | + 60 | + 2 to 3 | 500, 12 to 14, 2 |
| 53 big demon | + 75 | + 3 to 4 | 750, 12 to 14, 10 |
| 94 second big demon | + 60 | + 3 to 4 | 250, 12 to 14, 2 |
| 74 ice, 100 ice 03, 101 Loromir, 102 Sirithcam | + 60 | + 3 to 4 | 500, 12 to 14, 2 |
| 88 undead dragon, 103 swamp dragon | + 50 | + 3 to 4 | 500, 12 to 14, 2 |
| 185, 250, 251, 252 demon princes | + 60 | + 2 to 3 | 1000, 12 to 14, 2 |
| 55 giant spider | + 35 | | |
| 336 hornet queen, 338 snapper queen | + 50 | + 2 to 3 | |
| 247 slime worm queen, 354 larva queen | + 25 | + 1 to 2 | |
| 136 Medusa | + 50 | | the voodoo doll 3140 in one kill of 26, while none exists |
| 137 giant | | | the same doll |
| 145 child of the god | bonus of a boss taken back | `WurfAnzahl` | |
| 182 Anducar | | 0 | a piece of a random set; the sets 33 to 38 stand for the unique of the hero's type (7920 to 7927) |
| 183 Anducar's demon | | 0 | six treasures (1000, from key 6, 9, 11, 12, 13, 14 to 1 or 2 more, 25) and in 33 of 100 a unique |

A treasure is eight piles of gold (5133) and two rounds: with the chance an item of a random category at the level of the creature, made with a rolled key. After an item the chance halves, without one it doubles, and the keys halve for the second round.

Vereinfacht oder offen (vermutet): Einzigartige und Setteile (Schlüssel 0 und 1) siehe Abschnitt "Sets".

## Händler

`engine/rules/shop.h/.cpp` (Sortiment), `engine/game/trade.h/.cpp` (Kaufen und Verkaufen). Alles Folgende ist an der GOG-Exe 2.28 selbst nachgelesen (belegt), wo nichts anderes steht.

- **Wer handelt:** die Marke 24 von `CreateNPC` und `SetNPCState` (Fälle `0x482CC5`, `0x48BF8E`) setzt Bit `0x2000` im Flagwort `+0x200` (`0x484361`); Marke 23 ist der Schmied (`0x1000`), 25 der Kampfmeister (`0x4000`). Die Marke 45 im Flagwort `+0x1F4` ist etwas anderes. Das Gespräch (`0x52AB70`) führt mit Dialog diesen; ohne Dialog öffnet `0x2000` Inventar und `UI_WND_MERCHANT` (`0x52B164`) und schickt dem Fenster Stufe (`+0x3FE`) und Kennung des Händlers.
- **Seiten** (je 16 x 9, `0x6DB988`): Waffen mit Kategorie 5; Rüstungen mit 6, 13, 17, 19, 21, 25, 23, 18, 22, 24, 29, 33; Verschiedenes mit 8, 16, 28, 20, 9, 9, 9, 8, 30 (`0x6DC747`). Gewicht je Eintrag aus der Tabelle `0x890B60`.
- **Ein Sortiment für alle Händler.** Ein anderer Händler: Seite leeren, füllen, Tränke. Derselbe: in einem von zwei Fällen floor(5r) Zellen treffen und die Ware dort entfernen (`0x6D9B90`), bei k entfernten Stücken mit R(1, 2k) Versuchen nachfüllen; dann Tränke (`0x6DAD90`). r = `rand()` mal `0x890718` (knapp unter 1/32767).
- **Füllen** (`0x6DA320`): floor(10 + r (floor(10 + 10r') + 10 t)) Versuche mit t = min(Händlerstufe / 20, 5). Qualitätsschlüssel aus der Handelsfertigkeit 21: x = 10,5 s / (L + 1), kleinster floor((x + 2) / 4), größter floor(min(x, 10) + 2). Zuerst fällt ein Kategorienwurf; trifft er 5, kommt eine Waffe aus der Liste der höchsten Waffenfertigkeit (`0xAD57EC`, hier `Balance.bin` Tabelle 6, Zuordnung vermutet; Gleichstand per Münze, der Zwerg bekommt aus der Liste 7 nur Schusswaffen). Je Versuch: Kategorie (28 macht nichts), Schlüssel, in einem von zwei Fällen die Klasse des Helden, Stufe floor(L + r (L/3 + 6)), Typwahl der Beute (`0x5C7FA0`); Gold und schon vorhandene Typen fallen weg; nach fünf vergeblichen Versuchen ist Schluss.
- **Hinzufügen** (`0x6D9DE0`): erste freie Stelle spaltenweise. Tränke und die Kategorien 28, 26, 30, 31 bleiben, wie sie sind, und zählen als vergeblich. Sonst macht der Itemmacher den Gegenstand auf Stufe L oder R(floor(0,98 L), floor(1,1 L)), mit dem Händlerbonus auf den ersten Sockel.
- **Tränke** (`0x6DA110`): hat die Seite Tränke und weniger als 8, kommen floor(4 + 12r) dazu; Heiltrank in 601 von 1000, sonst R(2, 4) (`0x43B1A0`).
- **Preise:** `buy_price` und `sell_price` (siehe "Gegenstände") mit Handelsfertigkeit und Charisma; der Preisweg des Händlers (`0x5DEE60`) übergibt die Fertigkeit 21 an `0x43C350`. Auch die Zeile "Preis" im Rucksack rechnet jetzt damit (dass sie denselben Weg nimmt, ist vermutet). `0x43C350` bekommt dort außerdem einen Gleitkommawert (`0x61DB50`), den die Preisformeln nicht kennen (offen).
- **Kaufen** prüft erst den Platz im Rucksack, dann das Gold. **Verkaufen** legt den Gegenstand auf die Seite seiner Kategorie (die dritte nimmt auch 28, 7 und 15, `0x6DB4A5`); ohne Platz oder Seite verschwindet er.

Nicht umgesetzt: eigene Waren aus `EquipNPC` (`0x6DA1A0`, im Release vermutlich leer), der Wechsel auf die Klassenvariante beim Zeigen. Goldhaufen werden an den Typen 5132 bis 5135 erkannt statt über `0x43AF50` (vermutet gleichwertig). Die Typwahl ist die der Beute (`pick_type`).

## Sets

`SetIndex` aus sets.bin (Teil → Set), Zählung verschiedener Typen über die 19 Plätze und die Sockel, Set 23 (5101..5106) auch im Rucksack (OS `0x5711F0`). Die Boni sind eine Verzweigung über die Sets in der Exe (`0x571710`, Sprungtabelle `0x578DC0`); die Zeilen stehen in `rules/item_sets.cpp`, übernommen aus OS sets.md §3, dazu von den Lesern der Zählung (§4) kritischer Treffer (`0x56E8CC`), Glück (`0x564A60`) und Erfahrung (`0x57DDE3`). D ist 1,0 / 1,34 / 1,67 / 2,0 / 2,34. Nur der Held bekommt sie (`HeroCharacter::count_sets`, `compute_hero_block`); Reihenfolge: Items, Sets, Fertigkeiten. Dazu das Übergewicht einer Art (`0x5711F0`): mehr als 7 (physisch) bzw. 5 Stücke geben 15 % auf den Faktor des Widerstands.

Offen (wirkt nicht und wird im Tooltip nicht gezeigt): Schaden gegen Gegnerklassen (Sets 1, 5, 54, 58), D gegen Fernkämpfer (28), Betäubung und die Setanteile von 842, 856, 866 und 867, die Merker in `+0x148` (Sets 3, 39 bis 65), die Fertigkeitskurven der Sets 46 und 48, das Aussehen (23, 26). Vermutet: Set 42 hebt nur 1030 bis 1037 (der andere Zweig hängt am Bit `0x2000` der Kreatur), die Sets 33 bis 38 rechnen mit den Attributen nach Items und Sets.

Item bonuses (`sum_items` in `rules/item_sums.cpp`, switch at `0x57A59C`, tables `0x57D5F4` and `0x57D578`): 805 to 808 apart by the bits `0x2000` (spells), `0x4000` (weapons) and `0x8000` (resistance) of the condition; 813/814 on the regeneration of the arts, 840 luck, 843 experience, 859 critical hit, effects below 200 and from 1000 on as bonus levels of that art (`0x57AC6E`, `HeroArt::temp_level`). The effects for everything of a kind read no bit of the condition but class and foe:

| Effect | Rule | Address |
|---|---|---|
| 844 | + v levels for every spell the hero knows, 1019 counts as a spell; nothing for the Dwarf | `0x57AA63` |
| 845 | + v levels for every combat art but 1019 | `0x57A9E3` |
| 847 | + v % on the factor of all four resistances | `0x57AAF7` |
| 848 | + v % on the factors of attack and defence | `0x57AB3C` |
| 849 | + v on all skills held | `0x57A9BF` |
| 850, 851 | the clock of the world runs slower by v tenths by night (850, "Extended Night") or by day (851, "Extended Day"). Day is 07:00 to 19:59 (`0x4176C0`). A speed below 0.2 or above 5 becomes the normal speed (`0x417640`, `0x417680`), so 8 points and more change nothing in the original either. Only the local player's hero counts | `0x57AB65`, `0x57ABC4` |
| 860 | + v % on the factor of all four damages, weapons and spells | `0x57AC29` |
| 864 | animals are foes of the hero, see [module-combat.md](module-combat.md) "Seiten" | `0x57A9AD` |

Tests `rules_item_bonus_*` and `combat_item_bonus_*`.

**Bonuses against a foe** (`rules_foe_bonus`). Both the defender (`0x56B6CC`) and the attacker (`0x56B965`) build a temporary record at `0x568D70`. Conditions 0 and 13 already count in the equipment totals. For the other conditions the low byte must match the opponent's class at `+0x1F0` (`0x56900D`). Two more matches are possible, 0x80 for a ranged weapon or mark 8 (mages including Sharifa, `0x569027`, `0x43C700`) and 0x81 for a rider (`0x569054`). The wearer's class and attribute scaling still apply (`0x568B30`, `0x568C40`).

Only effects 801 to 810 enter this record (`0x5690BC`). Flat damage or resistance goes in before the percentages. Weapon damage uses the general and weapon factors, attack and defence use their own factors (`0x569E9C` to `0x569F4E`). A fixed hit skips the attacker's roll. Changing targets leaves the equipment totals unchanged.

### Effects on a strike or kill

The 2.28 getter at `0x570ED0` reads worn items and sockets when bit 0x40 at +0x2B7 is set.
Alchemy (868) does not set that bit itself. The following addresses are in Sacred.exe.
See `rules_strike_items`, `combat_item_leech` and `combat_item_split_gold`.

* A weapon hit draws for stun (862, `0x56D685`, 100 faces) even at zero chance.
  Success holds the victim for half a second. Gold protection (866, `0x56D805`) then draws
  on 101 faces for a positive value, capped at 40 through 80 by difficulty.
  Gold buys damage before the player's cap. Missing life raises the rounded damage through
  867 (`0x56E16C`) before a critical hit.
* After the critical roll, 846 (`0x56F01B`) can split a creature once. Both bodies get
  half its current life plus one. The second body joins after the creature loop to keep
  references valid. The gold pile (856, `0x56F679`) uses up to three coin flips for
  its type and cannot exceed damage or remaining life.
* At `0x5706F8`, 842 truncates the damage share and the Painkiller percentage separately,
  adds the result to the blow and leaves the attacker at least one life. Leech (841,
  `0x5708D3`) uses at most the victim's remaining life, scales by 100/80/70/60/50 percent
  and falls off with distance. Periodic damage has no leech.
* Surviving victims roll separately for sets 31/5 or 60/3 and 40/2 or 48/4
  (`0x535183`, `0x535261`). A draw from 0 through 100 at most the truncated
  difficulty factor times 10 or 6 starts effect 23. It deals a tenth of the integer
  blow per second for 10 times the difficulty factor in seconds. Item 857 stays inactive.
  Set 61 with four pieces and filled sockets rolls next (`0x53533D`). It creates
  spell 5, object 778, at a third of the hero's level. The engine limits the cascade
  to 32 live or queued projectiles.
* On a lethal blow, the engine accounts for the two hit voice draws (`0x532161`)
  before checking for an undead rise. Surviving hits keep the existing combat sequence. The death line (`0x533504`) takes the same two before
  loot, even for a forced line. Both calls draw chance and pitch before looking
  up the creature profile (`0x68530F`, `0x685318`). See `combat_combos` and
  `combat_item_exorcism`.
* Exorcism (863, `0x532D39`) precedes the undead rise roll. The whole rule, the
  bodies and what the first death leaves out: [module-combat.md](module-combat.md), "The undead that rise again".
  At `0x533C9D` the death draws 0 through 1000 even with the shipped threshold
  of zero at Balance +0x7A8. After normal loot, 868 (`0x5346BE`) draws on 100 faces and uses potion row 5
  after the usual row draws (`0x43B1A0`).
* Terror (852, `0x5903F0`, `0x5474A7`) compares a foe's bronze level with a share
  of the hero's level. Map sight (853, `0x6CE97A`) adds eight units per point.
  Light (865, `0x54A9CC`) adds a percentage to the hero's light radius.
  Stonewall (861, `0x55DB55`) resists knockback. The trap for flyers (855,
  `0x4E2618`, `0x4E26F1`) grounds the flyer and rolls for a cage. The engine
  uses the melee hit for the pass and does not simulate the flight path.

Runen (`rules/runes.cpp`, OS arts.md "The runes", `0x5CD100`): Anforderungen, Klasse in den Kunsttabellen, Kunst auf Stufe 0 anlegen und um 1 heben (`0x580750`, `0x581F80`), Partnerkunst der Vampirin und des Dämons (`0x891154`). Belegt (Test `rules_rune_reading`): 5570 lehrt 1070, 5569 hebt 1071 auf 2, 5553 bleibt der Seraphim. Offen: die Wartezeit einer neu gelernten Kunst (im Original so lang wie der Zuwachs von Stufe 0 auf 1).

Einzigartige und Setteile in der Beute (`rules/loot.cpp`, OS items.md "A pass: making the item"): Schlüssel 1 ein Setteil (`0x55A8E7`), Schlüssel 0 in 30 % ein Einzigartiger der Familie (`0x55B598`), sonst Schlüssel 2. Beide kommen angehoben (`0x5C2210`; an der Exe nachgelesen: `V0` ist die halbe Summe der Schäden plus die Widerstände, die Boni nehmen die Gleitwerte 2 und 4 ihres Wirkungssatzes). Nicht umgesetzt: die verworfenen Würfe des Rückfalls. Tooltip (`hud/item_tip_bonus.cpp`, `0x5C4450`): Bonuszeilen, Setname; die Teileliste mit den wirkenden Boni steht hier am Setteil selbst, im Original am Setzeichen des Ausrüstungsfensters (Abweichung).

## Kampfkünste

Übernommen aus OS arts.md, belegt (Test `rules_arts`, `rules_heroes`):

- Zauber: Regeneration L [+0x40] + [+0x3E] in ganzen Sekunden (`0x4D25C0`); Waffenkunst L [+0x44] + [+0x40] als float (`0x4D1C00`); mit Itembonus v(L) + (v(L + b) − v(L))/2 (`0x571080`). Belegt: 1071 15 s auf 1, 25 s auf 3; Zauber 18 24 s.
- Verkürzung (`0x565DC0`): t/(1 + v/100) je passender Fertigkeit (Tabelle Fertigkeit → Künste aus arts.md, z. B. 25 KO 12/50/300 für die meisten Waffenkünste), mindestens 1 s. Belegt: Gladiator 1059 13,39, 1057 7,14 und auf 2 9,82; **alle Regenerationszeiten der Heldenvorlagen** stimmen mit der Rechnung überein. Vermutet: mehrere passende Fertigkeiten teilen nacheinander.
- Recovery speed: spells multiply (1 + bonus percent / 100) by (1 + mental regeneration / 100). Meditation adds its Med curve (12/50/300) to item effect 813 and other spell bonuses before the attribute multiplier (`0x567A00` to `0x567ABB`, `0x57C68D`, `0x562B06`). Weapon arts use effect 814 and physical regeneration instead. Displayed time is duration divided by speed.
- Both skills use trained plus equipment levels (`0x5660C1` to `0x5660DD`, called at `0x57C658`). Constitution uses HR_AW (6/50/150) for recovery and HP_VW (4/50/130) for maximum health. Level 10 adds 49.9322% to recovery. For physical regeneration 22, the game truncates 44 × 1.499322 to 65 (`0x567C58`, `0x567D62` to `0x567D7D`).
- `combat_regeneration_skills` checks two native 2.28 Seraphim sheets. The first has Constitution 10 and Meditation 1. The second starts at 9 and 1, with a blade granting +1 to each, +10 physical regeneration and +20% spell recovery. The sheets show physical regeneration 22 and 32, mental regeneration 22 on both, maximum health 169 and 209. Both recover 32 HP in 160 idle ticks in the engine.
- Benutzen (`0x562470`): Zeit zur Restzeit aller Künste derselben Art und Gruppe, je an ihrer Zeit gehalten; Takt Rest −= Faktor · Tempo · dt; bereit bei Rest ≤ 0,01.
- Im Schlag: A (1,3 + 0,125 L), Schaden L [+0x54] + [+0x50]; Anzeige floor(100 x − 100 + 0,5) doppelt genau. Belegt: 40,61/47,74, −19 %, +42 %.
- Kombo (`0x5813D0`): 1 + Σ Schrittzeiten, Tempo 1 + Mittel der Attribute/100. Belegt: 24 s und 1,22; (1 + 79)/1,37 = 58,4 s.
- NPC-Stufe: floor(L/5) + 1, Boss · 1,4, Champion · 1,2 (`0x580A10`).

Die Zahlen beider Tabellen (Zauber `0x952A38`, Waffenkünste `0x94FDB0`) liegen nur in der Exe. Sie sind am 08.12.2026 selbst daraus gelesen und stehen in `rules/art_tables.inc` (Entscheidung zu #3708: Zahlen, kein Code): alle 94 Waffenkünste, die Zauber der Helden und die Sätze 8 und 51 für die Geschosse der Seraphim. Damit ist auch 1070 belegt (5 + 3 L, Faktor 1,8 + 0,2 L).

## Gleitkomma wie im Original

Mehrere Vektoren treffen nur, wenn die Rechnung wie auf dem x87 läuft (Steuerwort 0x027F, 53 Bit) und nur gespeicherte Werte float sind:

- Faktoren addieren v · 0,01 mit dem float 0,01 (knapp darunter), Produkt doppelt, Summe float: 200 · 4,2599998 = 851, nicht 852.
- A · Faktor doppelt genau abgeschnitten: 100 · 1,4299999 = 142, nicht 143.
- 1,05f · lo doppelt: hi = 10 bei lo = 10.
- A/D der Erzeugung floor(R f 0,01f) doppelt: 21 statt 22.
- Anzeige der Künste doppelt: +42 % statt +43 %.

## Offene Punkte

- Waffenart → Waffenfertigkeit; Fertigkeit 11 auf Widerstände; Gift-Wert; Leben 204 auf Stufe 5 (OS) nicht erreicht.
- Schmied.
- Rest der Setwirkungen (Abschnitt Sets); Handkorrekturen `0x4293B0`/`0x429950` außer der Kennung.
- Mehrspieler-Erfahrung, Gruppenteilung, Reittiere, Pferdewerte (HorseData), Itemwirkungen von Schlag und Tötung (Abschnitt Sets, "Item bonuses").
- Klassen aus Modellnamen (Typwahl).

## Integration

**Geänderte bestehende Datei:** `engine/gamedata/items.h/.cpp` (`apply_weapon_inheritance`): Korrektur der Typen 32..713 (`0x429950`) vor dem Stempeln, 4053 nur über seine Weapon.pak-Zeile, neues Feld `InheritanceStats::range_fixes`, Kommentar mit den Exe-Adressen. Bestehende Tests unverändert grün (116 Kennungen, 2.374 vererbt, 4053 Kategorie 6). `docs/module-gamedata.md` nennt den Punkt als geklärt. Sonst nur neue Dateien: `engine/rules/*` (Glob in `engine/CMakeLists.txt`), `tests/test_rules.cpp` (Glob in `tests/CMakeLists.txt`), dieses Dokument.

**Vorschlag einer schmalen Schnittstelle für game/flow** (noch nicht gebaut, damit `engine/game` und `engine/flow` unberührt bleiben). Die Spiellogik hält den Zustand (Leben, Erfahrung, Inventar, Restzeiten), die Regeln rechnen nur:

```cpp
namespace sacred::rules {
// Einmal je Spiel: Tabellen und ein Zufall für alles, Schwierigkeit des Spielstands.
struct RulesWorld {
    const GameData& data;
    Balance balance{data.balance};
    LootTables loot{data};
    SetIndex sets{data.sets};
    Difficulty difficulty = Difficulty::Bronze;
    Random random;  // Startwert aus der Zeit oder fest für Wiederholungen
};
}
```

Aufrufe aus der Spiellogik, je an einem Ereignis:

| Ereignis in game/flow | Aufruf |
|---|---|
| neuer Held aus Vorlage | `sheet_from_template(heroes[i], creature(class))`, dann `compute_hero_block(balance, creature, hero_input(sheet))` |
| Ausrüstung, Stufe, Punkte geändert | `compute_hero_block` neu; Leben behalten, Max neu (OS: beim Verteilen bleibt das Leben, beim Stufenaufstieg wird es voll) |
| Kreatur erzeugt | `spawn_level(balance, random, hero_level, band_lo, band_hi, d)`, `roll_champion`, `compute_creature_block(balance, record, level, d, boss, champion)` |
| Trefferzeitpunkt der Angriffsbewegung | `resolve_strike(balance, random, attacker, defender, ctx)`, danach einzeln `critical_*`, `apply_poison`, `knockdown` nach den Items des Angreifers |
| Welttakt 0,1 s | `RegenAccumulator::tick`, `PoisonTicker::tick`, `tick_arts` |
| Kreatur stirbt | `kill_experience(...)` auf die Erfahrung, `level_for_experience` für Stufenaufstieg, `roll_drops(loot, random, ctx)` legt Beute in die Welt |
| Aufheben | `item_footprint` + `InventoryGrid::add` (Gold geht in die Börse), `first_free_slot` beim Anlegen, `check_requirements` |
| Händler | `ShopStock`, `item_worth`, `buy_price`, `sell_price`, `game::buy`, `game::sell` |
| Trank, Kunst benutzen | `drink_healing`, `use_art`, `ArtSlot::ready` |

Für Spielstände (Meilenstein 13): `Random::state()` und die Sammler sind einfache Werte und lassen sich mitschreiben; das Original schreibt den Zufallszustand nicht (OS saves.md).

Vorschlag für den Integrations-Agenten: in `docs/xp-build.md` Aufbau-Tabelle um `engine/rules/` und Stand um Meilenstein 7 (Regeln) ergänzen; die vorgeschlagenen Adressen oben nach `symbols.txt` übernehmen.
