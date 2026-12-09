# Paket combat: Kampf im Spiel

Stand 06.12.2026, GOG 2.28. Der Held greift per Linksklick eine feindliche Kreatur an, läuft hin und schlägt mit der Bewegung seiner Waffe zu; der Treffer fällt am Trefferzeitpunkt der Bewegung und wird mit `rules::resolve_strike` gerechnet. Feindliche Kreaturen bemerken den Helden, kommen heran und schlagen zurück, getroffene Figuren spielen ihre Trefferbewegung, Tote ihre Todesbewegung, die Leiche bleibt 20 s. Erfahrung und Stufenaufstieg laufen über `game::HeroCharacter` (Paket hud), Beute fällt über `rules::roll_drops` an die Leiche und wird vom Paket interact als Bodengegenstand abgelegt. Stirbt der Held, verliert er Gold und steht nach 5 s an seinem Heimatpunkt wieder auf. Leben regeneriert nach den Regeln, Töne laufen über die Tonprofile, Schadenszahlen steigen über den Köpfen auf.

"Übernommen" heißt: aus OpenSacred `docs/re/*.md` (dort am Code der GOG-Exe 2.28 gelesen oder im laufenden Original gemessen), hier nicht selbst in Ghidra geprüft, kein Code übernommen. "Belegt" heißt: an den Spieldaten oder im Programm nachgeprüft (`tests/test_combat.cpp`, Fall in Klammern). "Vermutet" heißt: eigene Festlegung. Die Formeln selbst (Treffer, Schaden, Erfahrung, Beute, Regeneration) stehen mit Herkunft in `docs/module-rules.md`; dieses Paket ruft sie nur. Bauweise nach dem eigenen Projekt re-silver (`engine/game/combat*`, `docs/module-kampf.md`).

## Dateien

| Ort | Inhalt |
|---|---|
| `engine/game/combat.h/.cpp` | `game::Combat`: Ablauf für Held und Kreaturen, Wecken, Herankommen, Schlag, Treffer, Tod, Leichen, Flucht, Erfahrung, Beute (`LootDrop`), Regeneration, Tod und Rückkehr des Helden, Ereignisse für Töne (`CombatEvent`), Schadenszahlen (`DamageNumber`), Posen für die Darstellung (`FightPose`) |
| `engine/scene/actor_models.h/.cpp` | erweitert: Kampfbewegungen je Modell (`fight_motion`, `fight_slot`), Dauer und Zeitpunkte (`fight_timing`) aus Granny-Datei und MOTIONS.PAK, `fight_motion_lookup` für `Combat::set_motion_lookup` |
| `engine/scene/actor_scene.cpp` | erweitert: Held und Kreaturen spielen die Kampfpose statt Stehen, Gehen, Laufen |
| `app/combat_view.h/.cpp` | `CombatView`: Klick auf einen Gegner, Töne der Ereignisse, Schadenszahlen |
| `tests/test_combat.cpp` | 13 Fälle |

`engine/game` bleibt ohne Windows-Header; der ganze Kampf läuft im Test ohne Fenster mit festem Zufallsstart.

## Ablauf

Takte (übernommen, `docs/re/ai.md` "The world's tick", "Dormant and awake"): Entscheidungen der Kreaturen und die Regeneration auf dem Takt der Welt alle 0,1 s, Bewegungen und Schläge in jedem Bild, der Held sieht sich alle 0,3 s um (`0x547070`). `Combat::update` läuft in `GameSession::update` nach der Kreaturen-KI.

### Der Held greift an

- Linksklick (übernommen, `fight.md` "The hero's attack", `0x6172C0`): auf eine lebende feindliche Kreatur ohne Dialog greift der Held an. Ein Klick gibt einen Schlag, gehalten schlägt er weiter; ein Klick während eines Schlags wartet ihn ab. Ein Klick auf den Boden gibt den Angriff auf und läuft.
- Angreifbar sind nur feindliche Kreaturen (Feindmarke 08 oder Bit 0 des Flagworts) mit Creature.pak-Satz (übernommen, `fight.md` "Sides", "The hero's attack"): die Tiere der Seite 6, darunter die Hasen des Starts, sind Freunde der Helden, und ein Schlag auf einen Freund bleibt ohne Wirkung (`0x531E62`). Ausnahme sind vier Unikate mit Bonus 864, die den Träger zum Feind der Tiere machen (nicht nachgebaut). Belegt (`combat_hero_kills`): der Hase ist nicht angreifbar.
- Herankommen: der Held läuft auf dem Weg der Wegsuche bis in das Band R + 45 (übernommen, "The hero's attack"), neu berechnet alle 0,3 s, solange das Ziel sich bewegt.
- Reichweite R (übernommen, `fight.md`, `0x4DBC60`): ganzzahliges Mittel der Größen beider Typen, 130 ohne eigene Größe, Seraphim 100, Gladiator 120, Dunkelelfe 80 (110 mit Waffe), große Kreaturen bis 480; die Liste der Quelle steht als Daten in `Combat::type_size` (belegt `combat_reach_sizes`: Seraphim gegen Wolf R = 115).
- Schlag: Bewegung des Angriffsplatzes 79 + 5c der Waffenklasse c (Waffenart der Waffe in der rechten, sonst linken Hand, Weapon.pak `+0x1E`, 14 zählt als 12; fehlt der Platz: 89, 84, 79; übernommen `motions.md`, `0x5467A0`, `0x4118B0`). Tempo der Bewegung Angriffstempo / 100 · Kette 1,0 · GameSpeed · Eigenfaktor (`rules::attack_clip_rate`, `0x584FE0`, `0x4E5229`).
- Angriffsvariante (selbst gelesen, `0x546AF9`..`0x546BC1`): belegt das Modell ab 79 + 5c mehr als einen Platz am Stück (höchstens fünf), würfelt jeder Schlag des Helden, auch in der Kette (`0x4E500A`, `0x4E7D15`), `rand() / 32767 <= 0,2` und nur dann eine der anderen Varianten, `_ftol(rand() / 32767 * (n - 1) + 1)`. Der Wurf kommt vor der Auflösung des Schlags; Kreaturen würfeln nicht (`0x546BCE`). Jede Variante hat ihren Trefferzeitpunkt. Aufrufer von `0x5467A0` mit Aktion 4 im Angriff (selbst gelesen): `0x4E500A` (Beginn), `0x4E698D`, `0x4E6DEC`, `0x4E76DF`, `0x4E7D15`, `0x4E837E`, `0x4E854C` (Folgeschläge), `0x4E6093`, `0x4E6244` (Unterzustand 3) und `0x4E6396`..`0x4E63DF` (Unterzustand 1, nur wenn die Figur noch die Standbewegung zeigt). Dass je Schlag genau einer davon läuft, ist vermutet (nicht am laufenden Original gezählt). Belegt (`combat_motions`, `combat_variants_and_ticks`): die Seraphim hat mit dem Bastardschwert die Plätze 84 und 85 (Treffer bei 0,392 und 0,417).
- Trefferzeitpunkt (übernommen, `fight.md` "Melee", `0x4EA1F0`): Anteil der Bewegung aus MotionDesc `+0xA0`, 0 heißt 0,5; ein zweiter Treffer bei `+0xA4`, wenn gesetzt, nur für die Klasse der Helden. Die Probe der Reichweite (selbst gelesen, `0x4E6706`..`0x4E6720`, `0x4EA334`): der Angreifer mit Kennung bis 16 (Spieler) trifft bis 1,5 R, jede Kreatur bis 3 R (Grundlage R ist in der Quelle Hypothese). Belegt (`combat_hit_reach`): bei 2 R trifft nur die Kreatur.
- Kette: ein gehaltener Angriff beginnt den nächsten Schlag 0,2 / (Tempo / 100) s vor dem Ende des laufenden (übernommen). Belegt (`combat_variants_and_ticks`): die Seraphim mit Tempo 154 schlägt alle 0,90 s (im Original gesehen 0,78 bis 0,92 s).
- Belegt (`combat_hero_kills`): der Wolf (Stufe 1, 37 Leben) stirbt nach so vielen Schlägen, wie `rules::resolve_strike` mit dem gleichen Zufall und den gleichen Kampfwerten ergibt (hier 2).

Takt (übernommen, `ai.md` "The world's tick", dort an der laufenden Exe gemessen; `0x5375C0`): Beginn, Treffer, Ende und Kette eines Schlags fallen auf den Takt der Welt, für Held und Kreaturen; der Treffer im ersten Takt nach seinem Anteil. Die Engine nimmt feste Takte von 0,1 s, das Original 0,1 bis 0,117 s (je nach Bildrate). Belegt (`combat_variants_and_ticks`): die Seraphim schlägt gehalten alle 0,90 s (im Original gesehen 867 ms). Nicht gebaut: nach einem Klick vergehen im Original zwei Takte bis zum Schlag.

### Kreaturen kämpfen

- Wecken (übernommen, `ai.md` "Dormant and awake", `fight.md` "Who fights"): beim Umsehen des Helden alle 0,3 s jede feindliche Kreatur bis 800 Einheiten (400, solange der Held läuft), wach bis 1.500 entlang x und 1.000 entlang y, die den Kampftest besteht (`rules::creature_engages`, `0x542B20`; Bosse und Champions immer) und den Helden in gerader Linie sieht (`0x4FCC80`). Belegt (`combat_creature_attacks`): ein Wolf in 6 Zellen bemerkt die stehende Heldin nach 0,30 s.
- Während des Kampfs ruhen die Entscheidungen der Kreaturen-KI (`Creature::fighting`); der Kampf befiehlt die Wege über `CreatureBrain::order_walk`. Tiere und neutrale Kreaturen bleiben bei der KI aus `actor_ai` (belegt: ein Hase ohne Kampfzustand flieht wie bisher).
- Herankommen (übernommen, `fight.md` "Places", "Melee: the AI's state 4"): Ziel ist der Ort des Helden, neu, wenn er sich weiter als 20 bewegt hat. Lauf oder Gang (selbst gelesen): `rand() % 11 > 3` (`0x4E13CD`), dann für jede Kreatur außer der Klasse 5 noch `rand() % 3 != 0` (`0x4E2130`); Schlag, sobald der Held im Band R + 15 steht. Belegt: der Wolf steht beim Beißen 117 vom Helden bei R = 115; die Würfe (`combat_exe_rolls`).
- Schlag: Angriffsplatz 79 + 5c der Waffenklasse c ihrer Waffe (0 ohne), Tempo nach `rules::attack_clip_rate` mit dem Angriffstempo des Kampfblocks (140, mit Waffe und Fertigkeit mehr), ein Treffer je Schlag am ersten Zeitpunkt (übernommen: "The second hit is the heroes' class's alone"). Treffer auf den Helden mit `rules::resolve_strike` (Schwierigkeit, Schadensgrenze an Spielern), danach Niederschlag (`rules::knockdown`).
- Kette (übernommen, `fight.md` "The strike's end and its chain"): steht der Held näher als R + 30 und sieht ihn die Kreatur, schlägt sie sofort wieder; ein Schlag ohne Kette braucht danach zwei Takte der KI, bevor der nächste beginnt (übernommen, im Original 89 bis 93 statt 77 bis 82 Bilder zwischen den Anfängen; `combat_unchained_pause`). Typen mit Marke `+0x25F` (Liste der Quelle als Daten in `Combat::chain_marked`, darunter Goblinkrieger 76 und Wolf 512) nur bei `rand() & 3 == 0`, alle anderen immer, darunter die Diebe 313 und 314 des Starts. Belegt (`combat_thief_chains`): sechs Schläge des Diebs, fünf davon gekettet.
- Flucht (übernommen, `fight.md`, `ai.md`): bei höchstens einem Drittel des Lebens, Held näher als 199, kein Boss, nicht Klasse 1 oder 5, einmal je Kampf, in einem von acht Takten, solange der Held nicht zuschlägt: 700 Einheiten weg im Lauf. Belegt (`combat_champion_and_flight`): der Goblin flieht, das Skelett 32 nicht.
- Kreatur gegen Kreatur: nur auf Befehl eines Skripts (`Attack` 92) und als Gegenwehr, siehe `module-script.md` "SetHP, Attack und SetGroupState". Tiere und Gefolge suchen sich keine Gegner.
- Aufgeben: Held weiter als 2.000 oder Kreatur weiter als 5.000 von zu Hause (übernommen, Leine `0x4E4023`; die Bedingungen bei 2.500 und voller Gesundheit sind nicht nachgebaut), dann geht sie nach Hause und wird wieder Teil der KI.
- Stufe einer Kreatur (übernommen, `spawning.md`): beim ersten Kampfkontakt nach den Spawnwerten ihres Sektors, aus `CreateNPC` mit `rules::spawn_level`, aus `FillSector` mit `rules::fill_level` schon beim Füllen, einmal für den ganzen Lauf (`0x47D1AF`, Karte 3615; Spielstandabschnitt `CLVL`); ohne Spawnwerte 1 (vermutet). Champions macht nur `FillSector` (`0x47E6B7`), ihre Stufe ist die des Gegners + 2 im Band des Sektors (`rules::champion_level`, `0x550E50`). Kampfblock `rules::compute_creature_block`. Belegt (`combat_champion_and_flight`, `rules_first_levels`).

### Waffen der Kreaturen

- Ausrüstung: die `02` eines `CreateNPC` nach der Kreatur und `EquipNPC`. Hände (übernommen, `equipment.md`, `0x54B130`, `0x54ACC0`): Bögen und Armbrüste (Waffenart 7, 12) und Schilde links, jede andere Waffe rechts, eine zweite links (`creature_hands`).
- Machen (selbst gelesen, `0x484995`..`0x4849EA`): auf der Stufe der Kreatur im Bronze-Maßstab (`0x5522D0`), je Gegenstand zwei Würfe `rand() & 3` vor dem Macher `0x5D5080` (einer ist der Qualitätsschlüssel; der Qualitätsdurchgang selbst fehlt, `module-rules.md`). Hier wie die Stufe beim ersten Kampfkontakt.
- Kampfblock (selbst gelesen, `0x5796C7`..`0x5796F7`, `0x57B8F6`): bewaffnet ist, wessen Waffenklasse nicht 0 ist oder wer etwas rechts hält; dann zählen die Schadensboni aus `Creature.pak` und der waffenlose Schaden nicht, die Widerstandsboni weiter. Dazu Schaden, Widerstand, A, D und Boni der Gegenstände (wie beim Helden), mit Fernwaffe die Geschicklichkeit im physischen Faktor, die Fertigkeit zur Waffe (`rules::weapon_skill_for`, übernommen `0x578ED0`) und das Tempo gesenkt, wenn die Waffe mehr Stufe verlangt (übernommen, `0x57C6BB`).
- Gezeichnet in der Hand wie beim Helden (`ActorScene::weapons_of`), Töne mit dem Profil der Waffe, Reichweite mit der Größe "bewaffnet" (Dunkelelfen).
- Belegt (`combat_thief_weapons`): die Diebe aus `Sector50040Init` halten verschiedenes, 314 den Dolch 1712 (`DAGGER.GRN`, Klasse 5, rechts), 313 den **kurzen Bogen** 1732 (`BOW_SHORT.GRN`, Klasse 7, links). Dolch auf Stufe 1: physisch 28,9 bis 32,5 statt 10,2 bis 18,1 waffenlos, A 30,5 statt 22,5. Im Bild gesehen: Dolch in der Hand, der Bogen beim Schuss.
- Offen: der Bogenschütze schießt nicht, er kommt heran und trifft aus der Nähe (Fernkampf fehlt); im Stehen und Gehen spielen bewaffnete Kreaturen noch die Haltung ohne Waffe (Plätze 1 + c, 27 + c, 40 + c), dadurch liegt der Bogen schief in der Hand; getragene Rüstung zählt im Kampfblock, wird aber nicht gezeichnet.

### Waffen und Rüstung der Füllungen

Karte 3615, selbst gelesen, wo nicht anders vermerkt. `FillSector` ruft für jede Kreatur gleich nach der Typwahl `0x47F8E0` (`0x47D625`) und gibt ihr bis zu drei Gegenstände: Waffe, zweiten Gegenstand, getragenes Stück. Der Kreaturenmacher `0x480D40` legt sie in dieser Reihenfolge an (`0x54B130`, Platz aus `0x54ACC0`) und zerstört, was keinen Platz bekommt (`0x48111A` bis `0x481174`). Umsetzung `engine/game/fill_packs.cpp`.

- **Mit Regel:** die erste `MakeGroup`-Regel des laufenden `Enter`, die den Typ nennt, gilt, auch wenn sie nichts gibt. Je Platz `rand() % 100` unter der Chance, dann ein Eintrag des Pools aus `wea.bin` (`0x47FA86` bis `0x47FC15`).
- **Ohne Regel** (`0x47FD72` bis `0x480547`): die Waffenart nach den Angriffsbewegungen des Modells in `models.pak` (`0x4117B0`), je vorhandener Bewegung ein Wurf in fester Folge: Armbrust (`0x8B`, 1 von 7), Bogen (`0x72`, Elfen jeder zweite, sonst 1 von 7), einhändig (`0x54`, 1 von 5), Art 2 (`0x59`), zwei Waffen (`0x77`), Art 3 (`0x5E`), Art 5 (`0x68`, `0x6D`). Die Waffe wählt die Typwahl der Beute `0x5C7FA0` (Kategorie 5, die Art, Stufe des Laufs, Qualität 14, ohne Setteile; das dritte Argument, 100 oder die Stufe, liest sie nicht; wie bei der Beute gewinnt in einem Teil der Fälle, was der Held tragen kann). Zur einhändigen kommt ein Schild bei `rand() & 3 == 1`, sonst bei ungeradem Wurf, wenn die Stufe des Laufs unter der des Helden liegt (`0x47FFF5`; das fünfte Argument von `0x47F8E0` ist die Heldenstufe, `0x47C6BA`). Die Elfen erkennt das Original am Namen mit `ELVE`: die Typen 4, 5, 105, 108, 133, 134, 319 bis 321, 326, 327 und 693 (Namenstabelle `0x8EC328`).
- **Getragenes Stück ohne Regel:** `rand() % 21` in der Liste des Typs, darüber hinaus nichts: 38 hat 3785 bis 3792, 39 und 40 3776 bis 3784, 76, 118 und 127 bis 129 3089 bis 3094, 4 und 319 bis 321 3754 bis 3761 und 3160 bis 3164, 259 und 304 bis 306 3810 bis 3825, 260, 307 und 308 3826 bis 3836.
- **Gemeinsamer Schluss** (`0x480547` bis `0x48086E`): eine Armbrust oder Muskete (Art 12, 14) ohne Bewegung `0x8B` wird ein Bogen (mit `0x72`) oder eine einhändige Waffe. Eigene Listen: Oger 39, 40 eine von 1800 bis 1804; Trolle 49, 51 die 1801 oder 1802; 202, 344, 359 die 1800, 1803 oder 1804; Wachen 187, 204 bis 208, 253 bis 255, 330 bis 332 eine von 3651, 3652, 3655 bis 3657 und als zweites 3653 oder 3654; Goblins behalten alles; bei allen anderen werden aus 1800 bis 1804 die 1723, 1720, 1759, 1729, 1752. Den zweiten Gegenstand gibt es nur nach einer Waffe, die nicht von den Arten 2, 3, 4, 7, 12 ist.
- **Rüstungswechsel** (`0x43CA20`, `Rust.bin`): abgeleitete Gegenstände (2000 bis 2999, 6500 bis 7999) zählen mit ihrem Elterntyp, verwandte Kreaturtypen sind zusammengelegt (etwa 118 und 127 bis 129 auf 76). Items.pak `+0x74` des Gegenstands nennt die Liste in `Rust.bin` (Lader `0x42FE7F`, Eintrag = Listennummer), Paare (Kreaturtyp, Gegenstand). Ringe, Amulette und Stücke ohne Liste bleiben; nennt die Liste den Typ nicht, gibt es nichts; Typen unter 32 behalten das Stück.

Belegt an den Daten (`combat_fill_armour`): Pool 71 der Goblinregel sind nur Waffen, alle elf Stücke ihres Pools 19 bestehen den Wechsel, in den Lagern tragen 23 von 83 Goblinkriegern eines (Chance 25 %). Würfe und Listen ohne Daten: `combat_rule_items`, `combat_general_items`.

Nicht gebaut: Name und Zauber der Regel; die Regeln für `CreateNPC` mit Operand `54` (Aufruf `0x484903`); der Macher `0x5D5080` läuft für Füllungen im Original sofort auf der Stufe des Laufs mit dem Byte `8B` der Regel, hier wie bei `CreateNPC` beim ersten Kampfkontakt auf der Stufe der Kreatur; Kreaturen der Klasse 4 nehmen im Original außer auf Platz 0 nichts an (`0x555F95`).

### Treffer, Tod und Leichen

- Treffer: der Getroffene spielt Platz 175 mit Tempo 3,0, solange er nicht selbst zuschlägt (übernommen, "The struck creature's hit clip"). Das Original legt die Bewegung mit Gewicht 0,25 (am Helden 0,1) über die laufende; hier ersetzt sie sie (vermutet, es gibt noch keinen Mischer).
- Tod (übernommen, "The bodies' end", `0x53EF90`): Platz 174 bei `rand() % 100 + 1 >= 20` (>= 50 bei einem Modell ohne 228), sonst 173; 228 in fünf von sechs Würfen, wenn das Modell sie hat. Gewürfelt wird nach Beute und Erfahrung, weil im Original erst die Sterbeaktion würfelt. Die Todesbewegung wird kurz vor ihrem Ende gehalten (es gibt keinen Platz "liegt tot").
- Leiche: mit Dialog, Flag `0x2000` oder Funktion bleibt sie liegen (`0x542937`). Sonst verschwindet sie 20 s nach dem Tod (DETAILLEVEL 2; bei 1 nach 5 s, bei 0 nach 2 s; übernommen). Belegt (`combat_hero_kills`): nach 4 s liegt die Leiche, nach 21 s ist sie fort. Seelenfunken (Objekt 780) und Blutlache (907) fehlen.

### Erfahrung, Stufen, Beute

- Erfahrung je Tötung `rules::kill_experience` (Stufe der Kreatur auf Bronze-Maßstab, Boss, Champion, Schwierigkeit), gutgeschrieben über `HeroCharacter::add_experience`; über einer Stufengrenze rechnet `HeroCharacter` Stufe, Punkte und Werte neu und füllt das Leben (übernommen `0x564D60`, `0x57E160`). Belegt (`combat_experience_loot`): Goblinkrieger Stufe 2 gibt 45 Erfahrung wie die Regel; knapp unter 300 bringt die nächste Tötung Stufe 2, Höchstleben 119 → 137, Leben voll, ein Attributpunkt, ein Fertigkeitspunkt.
- Beute `rules::roll_drops` beim Tod (Spielertötung), **vor** der Erfahrung (übernommen, `items.md` "Who drops", `0x533BA8`): eine Tötung, die den Helden aufsteigen lässt, würfelt noch mit der alten Stufe. `Combat` legt jeden Gegenstand mit dem Ort der Leiche in `drops()`; `Interaction::update` holt sie mit `take_drops()` ab und legt sie mit `Interaction::drop_loot` als Bodengegenstände (Objekt der Population mit Modell des Typs und `interact::GroundItem`) ab, aufheben wie jeden Bodengegenstand. Belegt: nach sieben Tötungen drei Beutestücke, alle drei als Bodengegenstand bei ihrer Leiche, Beute-Ereignis vor Erfahrung.
- Ort (übernommen, `items.md` "On the ground"): im Original landet die Beute durch einen Fehler etwa eine Einheit neben der Leiche; hier je Achse ±R(5, 25) um die Leiche, damit mehrere Teile einzeln anklickbar bleiben (vermutet). Flugbahn, Drall und der Goldmaßstab 0,33 fehlen.

### Regeneration

`rules::RegenAccumulator` je Takt der Welt (übernommen, `fight.md` "Health", `0x562730`): Wert 2 a3 mal Faktor der Fertigkeit 10 (Kurve HP_VW wie beim Leben, vermutet); der Held mit RegInFight, solange ein Feind bis 350 steht oder er in den letzten 2 s geschlagen hat oder getroffen wurde, RegEnemyNear mit einem wachen Feind bis 1.000, sonst RegNoEnemy; Kreaturen immer RegInFight. Belegt (`combat_regeneration`): ohne Feind 60 → 73 Leben in 10 s (Wert 44, 1,38 je Sekunde), mit einem Feind in 16 Zellen 60 → 65.

Sacred hat kein Mana; die zweite Regeneration des Originals ist die der Kampfkünste (`rules::tick_arts`), sie läuft in "Kampfkünste im Spiel". Den Heiltrank auf der Leertaste trinkt das Paket hud (`Hud::drink` über `HeroCharacter::set_health`). Hinweis für hud: das Original nimmt den Trank mit der kleinsten Schwelle über dem fehlenden Leben in Prozent (übernommen, `inventory.md` §7, `0x618090`).

### Tod und Rückkehr des Helden

Übernommen: Leben 0 spielt die Todesbewegung, der Held liegt 5 s (gesehen 4,8 s) und steht dann an seinem Heimatpunkt (`+0x2B9..+0x2C5`) mit vollem Leben auf; Stufe, Erfahrung und Gegenstände bleiben, Gold verliert er 1/20 (Bronze) bis 1/2 (Niob) (`0x53E4A8`, `rules::death_gold_toll`). Kreaturen lassen ab. Wo der Heimatpunkt liegt, steht unter "Auferstehungspunkt". Belegt (`combat_hero_death`): ein Goblinkrieger auf Stufe 40 tötet die Heldin nach 8,2 s, von 5.000 Gold (im Test gesetzt, ein neues Spiel hat 0) bleiben 4.750, nach 4 s liegt sie noch, nach 5 s steht sie an der Startzelle (3236, 2511, 1) mit vollem Leben. Musik `MUSIC_DEATH` und Stimme `ENEMYKILLME` fehlen.

### Auferstehungspunkt

Karte 3606, an der GOG-Exe gelesen. Der gefallene Held steht an seinem Heimatpunkt auf (`+0x2B9`: Sektor, x, y, Stockwerk); der Sprung dorthin steht bei `0x5413BD` bis `0x5413ED`. Ein Aufstehen an einem Auferstehungsstein gibt es in diesem Zweig nicht. Gesetzt wird der Punkt, soweit gelesen, so (eine weitere Schreibstelle bei `0x60BCAC`, die den Ort des Helden übernimmt, ist nicht eingeordnet):

| Wer | Adresse | Was |
|---|---|---|
| Aufbau der Engine | `0x60DAF3` | Ort des Helden |
| `StartPosition` (45), nur im Einzelspiel (`0x182EBEC` = 0) | `0x491BA9` bis `0x491BF0` | setzt den Helden um und übernimmt den Ort |
| `SetNPCState` mit Tag 4D und Namen `HERO` | Tag bei `0x48C26C`, Aufruf `0x48C3A6`, Schreiben `0x46174E` | die genannte Zelle (Mitte) |

Im Baum der Seraphim tun das sieben Datensätze: `OMO-1leave_rg1` (3230, 2769), `QIS_OnEnter22` (3355, 2534), `OMO44nachkrahfels44` (1845, 3033), drei Funktionen der Quest 61 und `NimmtSacredSymbol73`. Der Teleport des Helden ändert den Punkt nicht: `0x54E124` schreibt dort nur die Heimat des Gefolges.

`MULTI_START_WP` ist nicht dieser Punkt. Die Exe versetzt die so benannte Stelle für einen Spieler im Todeszweig von `cCreature::receive_event` (`0x53365E`, `changeDefPos` `0x46F890`) und an einer weiteren Stelle bei `0x60C56B`; definiert ist der Name aber nur in den Mehrspielerbäumen `bin/NetScript` und `bin/Addon/NetScript`. Die Engine lädt auch im Mehrspieler den Baum der Heldenklasse des Hosts, für sie hat der Name keine Wirkung.

Umsetzung: `Combat::home()` beginnt auf der Startzelle, `GameScriptHost` schreibt ihn bei `SetNPCState "HERO" 4D`; er steht wie bisher im Spielstand (Abschnitt `COMB`). Offen: der Import eines Original-Spielstands liest den Heimatpunkt des Helden nicht.

## S9: Der erste Kampf gegen die Exe

Gegner am Start einer neuen Seraphim (belegt an `bin/TYPE_NPC_SERAPHIM`): vier Goblinkrieger 76 in `Sector51039Init` (3317,2518 bis 3295,2543), zwei Diebe in `Sector50040Init` (314 mit dem Dolch 1712, 313 mit dem kurzen Bogen 1732), Hasen 516 aus den Füllungen; Sektorstufen 1 bis 4, keine dieser Kreaturen mit Stufenmarke `1F`. Wölfe kommen erst in den Sektoren der Stufen 25 bis 38 im Westen und Norden (übernommen, `spawning.md` "The start of the Seraphim").

### Zufall je Schlag

Selbst in der GOG-Exe 2.28 gelesen (Disassembly), für einen Schlag ohne Kunst und ohne Wirkungen aus Gegenständen:

| Nr | Wurf | Stelle |
|---|---|---|
| 1 | Schaden des Getroffenen, je Schadensart mit verschiedenen Enden einer (wird nicht gelesen) | `0x56B6CC` ruft `0x568D70`, Würfe `0x569FA6`.. |
| 2 | Schaden des Angreifers ebenso, auch wenn er danach verfehlt | `0x56B965` |
| 3 | Treffer: `(rand() % 1001) * 0,001f <= Chance` | `0x56C10A`..`0x56C12E` |
| 4 | nur nach Treffer mit einer Waffe: `rand() % 100` (Betäubung 862, auch ohne die Wirkung) | `0x56D685` |
| 5 | Gift nur bei Giftschaden über dem Widerstand (`0x56DFCF`); gegen den Helden `rand() & 1` für den Niederschlag | `0x56DFFC`, `0x56E3B4` |

Um den Schlag herum, ebenfalls selbst gelesen: am Anfang jedes Schlags des Helden ein bis zwei Würfe der Angriffsvariante (oben); am Anfang eines Schlags ohne Kette `rand() & 3` jeder Kreatur (Parade, `0x4E4ED9`); an seinem Ende `rand() & 3` nur für Typen mit Marke, nach den Proben von Ziel, Sicht und Abstand (`0x4E7CB1`); beim Tod nach Beute und Erfahrung die Todesbewegung (`0x53EF90`) und, für Kreaturen, die bluten, `rand() % 101` (`0x53F38F`).

`rules::resolve_strike` zieht in dieser Folge (`rules_strike_order`). Gleich ist damit das Ergebnis eines Schlags bei gleichem Zustand des Zufalls an seinem Anfang. Die Folge über einen ganzen Kampf ist nicht erreichbar: das Original teilt einen `rand()`-Zustand mit KI, Effekten und Ton, und die Engine zieht dazu eigene Würfe (Stimme des Helden).

### Gleich befunden

Trefferchance A / (A + D), Schaden nach Widerstand und Dämpfung, Faktoren der Schwierigkeit, Schadensgrenze, Niederschlag, Kampfwerte von Seraphim, Wolf und Goblinkrieger (an `Creature.pak` und `Weapon.pak`: `rules_creatures`, `rules_heroes`), Erfahrung und Stufenaufstieg, Beutechance 350 Promille und Mischung, Trefferzeitpunkt aus `MOTIONS.PAK`, Reichweite R, Wecken, Kette des Helden.

### Korrigiert

Würfe je Schlag (oben), Treffer bei Wurf gleich Chance, Schadensenden doppelt genau abgeschnitten (3,33f gibt 332 Hundertstel), `WaffenAll` nach der Stufe des Angreifers ohne Umrechnung auf Bronze, Gift ohne Wurf bei p <= q, Reichweite der Trefferprobe (war vertauscht), Kette nach Marke, Lauf oder Gang, Flucht ohne Klasse 1 und 5, Todesbewegung, Beute vor Erfahrung, Hasen und andere friedliche Tiere nicht angreifbar, `CreateNPC`-Stufe beim Höchsten des Sektors gehalten, Stufe der Füllungen, Champions nur aus Füllungen, Typwahl der Beute nach der Stufe der Kreatur vor der Itemstufe, "mindestens 1" der Itemstufe mit zweitem Wurf.

### Beute: Arten und Würfe

Selbst gelesen (`0x55A391`..`0x55A7D0`, `0x5598B0`), je Durchgang nach dem Qualitätsschlüssel:

| Nr | Art | Wurf |
|---|---|---|
| 1 | Trank | `rand() % 1000 < DropSaft` |
| 2 | Rune, nicht für Tiere (Klasse 6) und nicht, wenn diese Kreatur die letzte Rune gemacht hat (`0xAD3FFC`) | `rand() % 1000 < r * UpgradeDrop`, dann `rand() % 123` aus der Tabelle `0x9565A0`; die Kreaturtypen 516, 592, 593 und eine Rune ohne Kunst (Items.pak `+0x6A`) geben einen Trank |
| 3 | Gold | `rand() % 1000 < DropGold`, Tiere immer; sonst ein zweiter Wurf, den nur Geister (Klasse 11) lesen: `< 600` |
| 4 | Waffe | `rand() % 1000 < DropWaffe` (auch für Geister gezogen, die keine bekommen), dann `rand() % 3` (ungleich 0: ohne Prüfung der Satzstufe) und `rand() & 1` (0: nur Teile der Heldenklasse) |
| 5 | Rüstung | `rand() % 1000 < DropRuestung`, dann `rand() % 3`, `rand() % 11` (Zaumzeug einmal neu), `rand() & 1` |
| 6 | Schmuck, sonst Dolch 1712 | hat diese Kreatur den letzten Schmuck gemacht (`0xAD4000`): Dolch ohne Wurf; sonst `rand() % 3` (1 Amulett, sonst Ring), `rand() & 1` |

r (`rules::rune_factor`): x = Heldenstufe mal `RunenProLevel` der Klasse (Sprungtabelle `0x559BC8`) durch (getragene Runen / 3 + Summe der Kunststufen); x^5 bei x > 1 oder Boss und Champion, sonst x^4 mal der Gewichtung der Kreaturstufe; in 0,01 bis 2, für Boss und Champion mal 1,5. Gold: der Haufen würfelt `rand() % 13` auch unter Stufe 5. Belegt (`rules_runes`): ohne Runen und Künste 8,3 % der Beute Runen, je Kreatur höchstens eine Rune und ein Schmuck. Nicht gezählt: Runen im Lager (die Engine hat keins). Vermutet: die Merker `0xAD3FFC` und `0xAD4000` stehen nicht im Spielstand (die Engine speichert sie nicht). Die Typwahl selbst (`0x5C7FA0`) steht in `module-rules.md`.

### Offen, für den Ausgang des ersten Kampfs wichtig

- **Waffen:** die Goblinkrieger von 51,39 halten nichts (übernommen, `items.md` "Example: a goblin's dagger"); Füllungen oben, "Waffen und Rüstung der Füllungen". Es fehlen Fernkampf und die Haltung bewaffneter Kreaturen.
- **Abwehr der Kreaturen** (`0x4E4ECF`): der Wurf `rand() & 3` am Anfang jedes Schlags ohne Kette wird gezogen. Nicht gebaut ist die Folge: bei 1, kämpfendem Helden und Platz 53 + c im Modell schlägt die Kreatur nicht, spielt die Abwehr und hat D mal 2 (braucht die Plätze des Modells aus der Szene). Für die ersten Gegner und den Wolf ändert das nichts (belegt an `models.pak`: Goblinkrieger und Wolf ohne Platz 53, die Diebe haben nur 53 und 54 und brauchen mit Dolch den fehlenden 58), dort ist der Wurf allein genau. Ebenso die Abwehr des Helden mit Umschalt.
- **Klick des Helden:** im Original beginnt der Schlag zwei Takte nach dem Klick (`ai.md`, gemessen), hier im nächsten.
- **Zeitpunkt der Stufe:** im Original beim Erzeugen, bei Füllungen eine Stufe je Lauf; hier je Kreatur beim ersten Kampfkontakt. Die Stufenmarke `1F` von `CreateNPC` wird nicht gespeichert (am Start trägt sie kein Gegner). Ein Sektor ohne Spawnwerte gibt im Original Stufe 0.
- **Beute im Kleinen:** keine Beute von den Typen 71 und 75, Unikate und Setteile als eigene Schlüssel.
- **KI im Kleinen:** der zweite Wurf beim Herankommen fällt im Original erst am nächsten Takt und nur, solange die Kreatur läuft (hier zusammen mit dem ersten), Zurückweichen näher als R - 15 und Wegschieben durch den Helden, Plätze für den zweiten bis vierten Gegner, Leine bei 2.500, Flucht nur auf gerader Linie (ist sie verbaut, bleibt die Kreatur und kämpft weiter), große Typen mit 0,357 der Trefferweite (`0x4EA281`), Todesplätze 229 bis 233, Modelle ohne Platz 174 (dort ohne den Wurf für 228), ein weiterer Wurf der Typen 140 bis 146.
- **Trefferbewegung:** im Original auch bei Fehlschlägen und über dem eigenen Schlag, beim Helden nur im Stand; mit Gewicht über der laufenden Bewegung.

## Ist der Kampf zu hart? Gemessen gegen das laufende Original

Karte 3608, 07.12.2026, Seraphim auf Bronze, Orakel unter Wine (`docs/slice.md`). Die Heldin wurde per Maus von der Kapelle über die Straße bis in die Festung der Orks gefahren, das Leben bei Bedarf im Speicher aufgefüllt, gelesen wurde aus `/proc/<pid>/mem`: Objekttabelle bei `[0xAD5C40]`, Kreaturen mit der vtable `0x891184`, Typ `+0x10`, Lage `+0x1C`/`+0x20`, KI-Zustand `+0xFC`, Ziel `+0x104`, Aktion `+0x150`, Seite `+0x1F0`, Gruppe `+0x249`, Stufe `+0x3FE`, A `+0x402`, D `+0x406`, physischer Schaden `+0x42E` bis `+0x41E` mal Faktor `+0x43E` plus `+0x44E`, Faktoren für A und D `+0x48E`, `+0x492`, Leben `+0x4D8` von `+0x4D4`.

**Ergebnis: Werte, Schaden, Regeneration und Tränke sind nicht härter als im Original.** Ausnahme ist der Takt: nach einem Schlag ohne Kette schlägt eine Kreatur hier etwa ein Zehntel früher wieder (offen, Karte 3615).

| Größe | Original | Engine |
|---|---|---|
| Heldin Stufe 1: Leben, A, D, Waffe | 119, 28, 26, 30 bis 33 | 119, 28,5, 26,4, 29,8 bis 32,6 |
| Goblinkrieger 76 (Stufen 1 bis 6), 128 (5), Ork 38 (5, 6): Leben, A, D, Schaden unbewaffnet | wie die Engine, A und D als Grundwert mal Faktor abgeschnitten | z. B. 76 Stufe 4: 82, 25, 29, 15,1 bis 27,9 |
| bewaffnete Orks der Festung (Stufe 6) | Schaden 40 bis 125 | 45 bis 121 |
| Treffer der Heldin an Goblins Stufe 1 | 24 bis 27 | 25 bis 27 |
| Treffer der Goblins an der Heldin Stufe 1 | 7 bis 11 | 7 bis 10 |
| Schläge eines Goblins neben der Heldin | etwa alle 1,5 s | alle 1,3 bis 1,4 s |
| Regeneration ohne Feind (Stufe 1) | 1 Leben je 0,73 s | 1,38 je Sekunde |
| kleiner Heiltrank, Zahl am Start | füllt von 20 auf 174 von 174, 3 Stück | voll, 3 Stück |
| gleichzeitige Angreifer | bis 14 hinter der laufenden Heldin | bis 5 |
| feindliche Kreaturen in 9 Sektoren der Goblinlager | mindestens 130 | 147, nach den Rudeln 135 |

Auf demselben Stück (3303,2545 bis 3207,2770) nahm die Heldin im Original 1.478 Schaden, in der Engine (schon ab der Kapelle gezählt) 568, bei etwa gleich vielen eigenen Treffern (71 und 69). Der Fahrer des Orakels wehrt sich schlechter als der Autopilot; die Zahl sagt nur, dass das Original dort nicht leichter ist.

Geändert: die Rudel der Füllungen (`module-flow.md` "FillSector"), die größte belegte Abweichung zu Lasten der Heldin.

Offen:

- Gezählt waren am laufenden Original 10 bewaffnete von 36 Goblinkriegern der Stufen 3 bis 7. Das widerspricht dem Code nicht, wenn die Gezählten aus `CreateNPC` kamen: eine Füllung der Lager gibt jedem Goblinkrieger eine Waffe (Regel mit 100 % auf Pool 71, Anlegen oben, kein weiterer Weg, der sie nimmt, in `0x47C610`, `0x47F8E0` und `0x480D40`). Die Sektoren des befahrenen Stücks haben aber keine Goblinfüllung (erst Spalte 49 westlich davon): im Skriptbaum der Seraphim hat kein `FillSector` der Spalten 50 bis 52 (Zeilen 38 bis 45) den Typ 76, dort stehen die 44 Goblinkrieger der `Init`-Funktionen (Sektoren 50 bis 52, Zeilen 39 bis 42), von denen nur 20 einen Gegenstand haben (45 %). Vermutet, nicht bewiesen: Ort und Herkunft der Gezählten sind nicht festgehalten. Entscheiden würde eine Zählung, die je Goblin die Lage `+0x1C`/`+0x20`, die Füllmarke Bit `0x80` von `+0x2B8` (setzt nur der Kreaturenmacher der Füllungen, `0x4811B7`) und beide Handplätze liest, `+0x1D4` (Schild, Bogen) und `+0x1D8` (übrige Waffen): tragen alle mit Marke eine Waffe, stimmt die Erklärung.
- Vermutet, nicht gemessen: der leichte Anfang eines Spielers kommt aus dem, was der Autopilot nicht tut: Beute anlegen, Heiltränke sammeln, Kampfkünste (und bis Karte 3717 Punkte verteilen).

## Bewegungen und Zeitpunkte

Plätze (übernommen, `motions.md` "The slots of the actions"): Kampfhaltung 14 + c (Klasse 13: 236), Abwehr 53 + c, Angriff 79 + 5c (Klasse 13: 241), Treffer 175, Tod 173, 174, 228 bis 233. `ActorModels::fight_slot` wählt sie mit den Rückfällen oben. Belegt (`combat_motions`): die Seraphim mit dem Bastardschwert (Klasse 1) nimmt Platz 84, Dauer 1,90 s, Treffer bei 0,392; der Wolf 1,58 s, Treffer bei 0,323.

Zeitpunkte: die Felder `+0x80`/`+0x84` (Füße), `+0x9C` (Eigenfaktor), `+0xA0`, `+0xA4` (Treffer) der MotionDesc sind in models.pak **bei keiner Bewegung gefüllt** (belegt, `combat_motions`: 0 von 3.420); die Werte stehen in MOTIONS.PAK, Satz o gehört zur Bewegung mit der Ordinalzahl o (belegt: Feld `+0x00` = o bei allen 3.423 Sätzen; 1.055 Bewegungen haben dort einen Trefferzeitpunkt). Der Client überträgt sie also beim Laden; `fight_timing` liest MOTIONS.PAK (`set_motion_table`), ohne Tabelle die MotionDesc.

## Töne

Ereignisse mit Tonprofil und Gruppe (`CombatEvent`), gespielt in `app/combat_view.cpp` über `SoundBank::pick` mit Platz `rand() & 7` wie das Original (übernommen, `sound.md` "The fight's sounds", `0x4261D0`), leiser mit dem Abstand zum Helden (Hörweite 1.500, vermutet), Seite nach der Lage im Bild. Im Hintergrundmodus ist das Gerät stumm (`core/background.h`).

| Ereignis | Profil, Gruppe | Herkunft |
|---|---|---|
| Kreatur beginnt einen Schlag ohne Kette | Stimme, ATTACK (1) | übernommen, `0x4E52D1` |
| Schlag in Reichweite | nach Waffenklasse 0/5 503, 1/2/8 500, 3 509, 4 505, 6 504, 9/10 506, WOOSH (5) | übernommen, `0x4EA6FD` |
| Treffer mit Schaden | Waffe (Items.pak `+0x24`, Fäuste 502), HIT (1) | übernommen, `0x425EC0` |
| kein Schaden | Waffe, PARADE (2) | übernommen |
| Getroffener | Stimme, NORMALHIT (2), unter 26 % Leben CRITICALHIT (3) | übernommen, `0x532161` |
| Tod | Stimme, DEATH (7) | übernommen |
| Schritt des Helden | 102, für die Typen 1, 6, 7, 9 103; Gruppe Gras (1), in Stockwerken Holz (7) | übernommen `0x68EB90`; Bodengruppe vermutet |

Vermutet: die Stimme einer Kreatur ist Items.pak `+0x24` ihres Typs (das Original wählt sie über eine Tabelle der Exe `0x68BBD0`); die Heldenstimme ist das erste der beiden Profile der Klasse (1008 Seraphim ...), sie ruft beim Treffer in einem von drei Fällen; unbewaffnete Kreaturen schlagen mit der Faust (502), bewaffnete mit dem Profil ihrer Waffe. Schritte der Kreaturen (104 Menschen, 106 Tiere) und die Wartezeiten je Stimme fehlen. Belegt (`combat_sound_events`): in 2 s Laufen 8 Schritte mit Profil 103; im Kampf mit dem Wolf die Profile 500, 502, 503 und 1008.

## Anzeige

Schadenszahlen (übernommen, im Original gesehen, `fight.md` "A strike's resolution"): gelb, was der Held anrichtet, rot, was er nimmt, etwas rechts über dem Kopf, etwa 0,7 s voll, steigen 30 Pixel je Sekunde bei Zoom 1, nach 1,8 s fort. Gezeichnet in Schrift 3 mit schwarzer Kontur (Schrift vermutet). Lebensbalken zeigt das Original nicht; es zeigt Lebensringe am Boden (Texturen 682 bis 685, `0x599910`), die hier noch fehlen (der Zeitpunkt steht schon in `CreatureFight::ring`).

## Schnittstelle zum Linksklick

Geteilt mit dem Paket interact, schmal gehalten: `app/game_shell.cpp` fragt zuerst `InteractView` (Kreaturen mit Dialog, Objekte, Bodengegenstände). Gibt die Interaktion den Klick nicht zurück, fragt `CombatView::pick` nach einer angreifbaren Kreatur unter dem Zeiger (gezeichnete Rahmen aus `ActorScene::hits`, vorderster Fußpunkt; sonst `Combat::enemy_at`) und ruft `Combat::attack`; sonst `Combat::cancel` und die Interaktion läuft zur Zelle. Solange der Held tot ist oder zuschlägt, läuft er nicht. Die gehaltene Taste meldet `Combat::set_held`.

| Aufruf | Wer |
|---|---|
| `Combat::attackable(id)`, `enemy_at(view, x, y)`, `attack(id)`, `set_held(b)`, `cancel()` | Sitzung (Klick) |
| `Combat::take_drops()` | `Interaction::update` |
| `Combat::take_events()`, `numbers()` | Sitzung (Ton, Anzeige) |
| `Combat::pose(id)`, `hero_pose()` | `ActorScene` |
| `HeroCharacter::health/set_health/add_experience/block/inventory().gold()` | Combat (Werte des Helden) |

## Kampfkünste im Spiel (#3708)

`engine/game/arts.h/.cpp` (`HeroArts`, gehört dem Kampf: `Combat::arts()`), Tests `tests/test_arts.cpp` (`combat_arts_*`). Ablauf, Zeitpunkte und Wirkungen sind aus OpenSacred `docs/re/arts.md`, `effects.md` und `sound.md` übernommen (dort am Code der GOG-Exe 2.28 gelesen, teils im Original gesehen; hier nicht selbst nachgeprüft, kein Code übernommen). Selbst an der Exe gelesen sind die Zahlen beider Kunsttabellen und die Bildnummern (`rules/art_tables.inc`, `hud/art_pieces.inc`).

### Bedienung

- Rechte Taste in die Welt: die Kunst des gewählten Platzes auf die Kreatur unter dem Zeiger oder auf den Punkt (`0x6172C0`). Ist sie nicht bereit und steht eine Kreatur unter dem Zeiger, geht der Held hin.
- Tasten 6 bis 0 oder Linksklick wählen den Kunstplatz. Die Zoom-Rückstellung liegt dafür jetzt auf Pos1.
- Rechte Taste auf einem Platz legt die nächste bekannte Kunst darauf (eigene Festlegung, die Zauberseite mit F1 bis F6 fehlt). Anfangs liegen erst die Waffenkünste, dann die Zauber auf den Plätzen. Die Belegung steht nicht im Spielstand.
- Zum Ausprobieren: Schalter `-cheat-arts` (alle umgesetzten Künste der Klasse auf Stufe 1, fünf Plätze), im Launcher "All combat arts", Stelle `kuenste` in `tools/try.txt`.

### Ablauf

- Abstand (`0x4FD0F0`): 100 bis 250 in der Tabelle heißt Reichweite der beiden; liegt der Held mehr als 10 darüber, geht er heran und beginnt ab 30 darüber. Das Zurücktreten bei zu nahem Ziel (`0x4FDB8A`) fehlt.
- Bewegung: Platz nach Kunst und Waffenklasse, Tempo Angriffstempo oder 1, Zauber 1,2, alles mal GameSpeed. Die Attacke schlägt an jedem Trefferzeitpunkt aus MOTIONS.PAK (`0x4135D0`; Seraphim, Platz 211: sieben, 0,137 bis 0,747, Test `combat_arts_flurry`).
- Schlag einer Waffenkunst: A (1,3 + 0,125 L), Schaden mal Faktor, mit zwei Waffen oder Waffenart 8 halb. Zauber und Geschosse treffen sicher, Schaden (Basis + Schritt L) mal Faktor der Zauber (`CombatBlock::spell_factor`; neue Seraphim 1,4187 wie im Original, Test `combat_arts_seraphim`).
- Regeneration: einmal je Ausführung auf alle Künste der Art (`0x562470`), Takt 0,1 s mit 1 + a3/100 bzw. 1 + a4/100, bereit bei höchstens 0,01. Zeiten und Reste stehen in `HeroCharacter::arts()` und damit im Spielstand.
- Zauber mit anhaltender Wirkung sind gesperrt, solange sie hält (`0x51D840`).
- Töne: Wirken (`0x51E110`) und Tat (`0x522480`) nach Kennung, Waffenkünste klingen wie ihre Schläge. Die Schlachtrufe fehlen.
- Effekte: Teilchensysteme nach einer Tabelle je Kunst (Treffer aller Klassen, die Zauber und Stäbe der Seraphim, Feuerball und weitere des Magiers, allgemeine Sätze für die übrigen), siehe `module-game.md` "Wirkungen der Künste" (#3713); wo die Tabelle nichts hat, bleiben Ringe, Punkte und Funken (`CombatView::draw`).
- Laufende Wirkungen, Flächen und Geschosse stehen nicht im Spielstand; Tod und Laden beenden sie.
- Ein Klick während einer Kunst: Laufen geht verloren, ein Angriff wartet bis zum Ende der Bewegung (das Original nimmt ihn ab der Tat an).

### Seraphim

Namen wie die Bilddateien der Tabellen.

| Kunst | Umgesetzt | Fehlt oder genähert |
|---|---|---|
| 1071 ATTACKE | sieben Schläge, nächster Gegner, wenn das Ziel weg ist | Bogenschüsse |
| 1070 HARDHIT | ein Schlag am Trefferzeitpunkt | Bogenschüsse |
| 1069 RUNDUM | je Takt die der Klinge nächste, nie zweimal nacheinander (eine einzelne also nur einmal) | Klinge als Kreisbahn statt Waffenknochen; Bogenschüsse |
| 1072 KICK | Schlag und Rückstoß (400 je Sekunde, 3 s still) | Funken |
| 1020 WIRBELSCHLAG | Drehung 1.000 Grad je Sekunde, Rundum mit Rückstoß | Klinge genähert, Drehsinn vermutet |
| 1054 SCHLEUDERKLINGEN | die Klinge trifft, was sie berührt | Bahn genähert (zweimal 200 hinaus und zurück) |
| 1017 KAMPFSPRUNG | Flug zum Ziel, ein Schlag, unverwundbar | Flughöhe, Abbruch an Hindernissen |
| 1018 BFG | 29,5 + 0,5 L s, ab 200 Abstand Geschoss (Satz 8), fliegt weiter | der Stab 3809 mit seinen Werten: im Nahkampf bleibt die eigene Waffe |
| 1019 ENERGIEBLITZE | 29,5 + 0,5 L s, jeder Angriff zwei Geschosse (Satz 51) | die Hände werden nicht leer |
| 13 BLITZ_SERA | sicherer Treffer auf das Ziel | |
| 15 HIMMELSLEUCHTEN | Fläche 150 am Punkt, jede Sekunde | |
| 17 LICHTKLINGEN | Fläche 110 um die Heldin | |
| 18 IRRITATION | Ziel steht still, Dauer nach Stufe (3 s bei Goblin Stufe 5) | im Original läuft es dabei umher |
| 19 BEKEHRUNG | Ziel greift andere Gegner an, Stufengrenze, keine großen Typen | Wahl der Gegner vermutet (nächster bis 1.000) |
| 20 LICHT | Fläche 200 um die Heldin gegen Untote, Dämonen, Geister | Licht bei Nacht |
| 21 GLAUBENSSTAERKE | nach 1,6 s A plus 75 Prozent des Faktors (28,5 auf 49,9; die Quelle nennt 49, die Rechnung dahinter ist nicht geprüft) | Glühen |
| 22 LICHTSCHILD | lenkt Treffer von Fernkämpfern mit der Chance des Originals ab | Kreaturen schießen noch keine Pfeile |

### Andere Klassen

Aufbau (#3708): jede Klasse hat ihre Datei `engine/game/arts_<klasse>.cpp` (gladiator, mage, dark_elf, wood_elf, dwarf, daemon, vampiress) mit ihrer Bewegungstabelle (`<klasse>_motion`) und Teilen von `HeroArts` (`run_<klasse>`, `cast_<klasse>`, `may_make_<klasse>`, `tick_<klasse>`); `arts_classes.cpp` verteilt und führt die Plätze und Anteile der Zauber (Quelle `arts.md` "The spells' cast"). Beim Ändern einer Kunst nur die Datei der Klasse anfassen. Quelle aller Angaben unten ist OpenSacred `arts.md` (dort an der Exe gelesen), hier nicht selbst nachgeprüft; Wirkungen sind einfach (Ringe, Funken, Flächen, Geschosse der Kunst).

| Klasse | Belegt umgesetzt | Vermutet umgesetzt | Fehlt |
|---|---|---|---|
| Gladiator | 1057, 1058, 1059, 1060, 1003, 1013, 1012 (Ziel und Gegner im Umkreis der Reichweite, 0,65 der Bewegung), 1014 (Rückstoß mit Halten 3 + 0,35 L), 1015 (A und D 0,5 + 0,2 L), 1016 (Wirkung 18, Schlag je Sekunde) | 1010 (genähert: das Ziel steht still statt am Hals zu hängen, der Wurf ist eine Strecke vom Helden weg) | Schlachtrufe |
| Kampfmagier | 1 (nach 2,8 s am Ziel), 2, 4 (Kreaturen nehmen den Helden nicht zum Ziel), 5, 7, 11, 16 (Zone 5 Zellen, Flucht als Rückstoß 700), 23, 25, 26, 29, 32, 34, 35 | 24, 27, 28, 30, 31 (Wirkungspaare), 33 (ohne Kette) | Verlangsamung im Frostring (Wirkung 15 der Kreaturen), Ketten des Blitzschlags, Entwaffnen der Windböe, Wirkungen 28 (Katarakt) |
| Dunkelelf | 1042, 1043, 1044 (Seelen heilen 2 s nach dem Tod, das Vergehen der Leichen ist nicht nachgebildet), 1045, 1046 (nur die Frist, Kreaturen wirken noch keine Zauber), 1047 (A), 1048 (D und Regeneration als Faktor vermutet), 1049 bis 1053, 1065 bis 1068 | Faktor der Fallen ohne Fertigkeit 26 (Annahme), Wurfbahn der Kugel (fliegt nicht, 2/3 s Verzögerung) | Gift der Wirkung 1047 (Wirkung 6), Töne der Wirkungen |
| Waldelfe | 1061 bis 1064 (im Nahbereich), 1004, 1007, 1008 (der Pfeil fliegt als Geschoss der Kunst, nur mit Bogen oder Armbrust in der Hand), 1005 (nur die Frist, es gibt keine gewöhnlichen Schüsse), 38, 39, 40, 41; 1006 (Pfeil ohne Schlag, am Ziel `⌊(10 + 130 L) / (50 + 20 L)⌋` Spinnen vom Typ 71 der Stufe `min(5 L, M)`, nach 15 s Leben 0) und 3 (nach 1,5 s ein Einhorn vom Typ 72 der Stufe 5 L, höchstens 250, als Gefolge, eines zugleich) | 36 (die Kreaturen stehen still, statt zu Tieren zu werden), 37, 42; was die Gerufenen tun: sie greifen das Ziel des Pfeils, dann den nächsten Feind bei sich an, das Einhorn einen Feind, der den Helden angreift, sonst das Ziel des Helden (Quelle nennt dafür Vermutung, siehe "Gerufene Kreaturen"); Seite 3 und Bit 0 des Flagworts gibt es hier nicht (die Gerufenen sind nicht feindlich und nicht angreifbar) | Pfeile der Waffenkünste, Fächer des Multipfeils, Erfahrung der Tötungen der Gerufenen für den Helden |
| Vampirin | 1073 bis 1076, 1022, 1023 (Nachtform nur als Wirkung 22, Klasse 6 oder 7 am Start, kein Modell- und Wertewechsel), 1024, 1025, 1028, 1029, 1030, 1031, 1032, 1033; Regel von Tag und Nacht: 1022, 1024, 1028 nur in der Tagesform, 1025, 1029, 1030 bis 1033 und 1038 bis 1041 nur in der Nachtform (`0x51D840`, `0x51327F`); 1026 (Tag) und 1027 (Nacht) Wolfsruf: Platz 147, nach 0,4 der Bewegung der erste Punkt 20 bis 200 um den Punkt der Order mit gerader Linie, 1,5 s später ein Wolf (Typ 588) der Stufe `⌊0,4 l + ⌊k L⌋⌋` (k 2,5 Tag, 3,0 Nacht) als Gefolge, eines zugleich, Wartezeit läuft auch ohne Punkt (Tabelle `30 + 18 L` selbst gelesen); 1034 Erweckung (nur Nacht, Leiche bis 400 weit, nicht Klasse 10, Typ 55, Dialog, Gefolge): Leiche steht als Gefolge auf, Stufe `⌊3 L + 0,4 l⌋`, nach `2 (27 + 3 L)` s Leben 0; 1035 bis 1037 Fledermäuse (nur Nacht, Platz 145, Typ 594 bis 596 beim Helden mit Versatz bis 50, Zahl `5 L` bzw. `⌊(34 L + 8) / (7 L + 35)⌋`, die ältesten darüber hinaus sterben, Stufe die größere von Heldenstufe und Mitte der Sektorstufen); die Blutfledermaus gibt ihm die Hälfte ihres Schadens zurück | 1033 als Blutung auf bis zu drei Gegner ohne Schädel und ohne die Wirkungen 1, 2; 1028 und 1029 ohne die Linie bis zur Reichweite jenseits; Wen die Gerufenen angreifen (siehe "Gerufene Kreaturen"); der Platz 199 im Sattel; die Leiche wird mit `rise` aufgestellt, ohne Haut `FX_BLOODLINES`, Kette der Erweckten, Bossregeln; 1034 wählt die nächste Leiche bis 100 um den Punkt der Order (die Oberfläche kennt keine Leichen unter dem Zeiger) | Tageszeit der Uhr (Tag und Nacht folgen der Form), Blutrausch, Nachtmodell, Ende der Erweckten mit der Nachtform, Zerstreuung (595) und Wächter (596: nimmt Schläge auf sich, `0x54E350`), Wolf und Fledermäuse nicht beim Laden |
| Zwerg | 1078 bis 1080, 1082 (Wutanfall: Schaden mal 1 + p / 100 (1 - H / M), das Angriffstempo fehlt), 1083, 1084 (nur mit Zweihandwaffe), 1085 bis 1087 (nur mit Kanone im Platz 14, -cheat-arts legt eine an), 1089 (ohne Gefolge), 55 (Beute der Kills fehlt), 56, 57 | 58, 59; 1083: Flug als Rückstoß, ohne Umwerfen anderer; 1085: Brenndauer 2 + L vermutet; Mörser, Kanone ohne Flugbahn | Schusswaffen (Pistole, Muskete) bei 1078 bis 1080 |
| Dämonin | 1092, 1091 (nur in der Gestalt 1094), 1094, 1097 bis 1100 (Widerstände und Wirkungen ohne Umwandlung des Schadens, Wirkung 53), 1101 bis 1103 (nur in der passenden Form), 60, 62, 64, 65, 66, 67 (Höllenfurcht: fünf Stellen 160 um ihn bei `0,733 + k 2π/5`, je 25 s, wer im Umkreis 150 steht und die Wirkung nicht trägt, hat 1 s lang A und D mal `100 / (110 + 10 L)`; Ton 2122) | 63; 1102 ohne Feuerlinien am Ende, 1103 mit n = 1 + L / 5, 1101 und 1102 mit Brenndauer 2 + L, 66 ohne Verlangsamung, 62 mit Wert aus Toden und Zeit; 67: die Stellen stehen fest, wo er beim Wirken stand (die Quelle nennt sie "about him", ob sie folgen, ist nicht gelesen), A und D werden im Kampfblock der Kreatur verändert und danach zurückgesetzt (`HeroArts::weaken`), der Faktor nach der Weise der Wirkungen des Helden (Faktor + Wert) / Faktor | Beute der Tode |

### Gerufene Kreaturen

`engine/game/arts_summons.cpp` (Tests `combat_arts_wood_elf`, `combat_arts_vampiress`): Spinnenpfeil 1006, Einhorn 3, Wolf 1026 und 1027, Fledermäuse 1035 bis 1037 und Erweckung 1034 rufen eine echte Kreatur der Welt (`Population`), die für den Helden kämpft. Aus OpenSacred `arts.md` (dort an der Exe gelesen, hier nicht selbst nachgeprüft, kein Code): Wolf und Einhorn immer nur eines, ein neues lässt das alte sterben (Leben 0), das Einhorn entsteht 1,5 s nach der Tat am Punkt der Order; Spinnen tragen die Wirkung 29 (15 s, dann Leben 0). Eigene Festlegung (vermutet): die Kreatur ist weder feindlich noch angreifbar (kein Bit 0 im Flagwort; das Original bestimmt Feindschaft über Seiten, Seite 3), Gefolge wird per `hire` angeworben und folgt dem Helden wie die Begleiter. Wen sie angreift: Spinnen das Ziel des Pfeils, danach den nächsten Feind bei sich (bis 600), Gefolge einen Feind, der den Helden angreift (bis 800 um ihn), sonst das Ziel des Helden; das ist die vereinfachte Fassung dessen, was die Quelle für Gefolge beschreibt ("by the alert of a creature coming at her, by the tail of a strike at her, and by her own fight"). Der Kampf läuft über `Combat::script_attack` und die Schläge der Kreaturen gegeneinander; die Erfahrung der Tötungen geht nicht an den Helden. Tracking der Gerufenen steht nicht im Spielstand (die Kreaturen schon, ohne Zeit).

Nicht am Bild geprüft: mit `-cheat-arts` auf Stufe 1 liegen fünf Kunstplätze über der Schiene für einen.

Stand der Reste (09.12.2026): Runen lesen gibt es schon (`HeroCharacter::read_rune`, Aufruf im Rucksack in `hud/hud.cpp`, Test `test_uniques.cpp`), die Angabe "Runen lesen offen" war überholt. Kombos und die Zauberseite brauchen Oberfläche (Fenster des Kampfmeisters, Kombos auf den Plätzen der Leiste, Zauber binden mit F1 bis F6, alles in `engine/hud` und `engine/ui`) und sind nicht gebaut; die Spielseite wäre: vier Kombos je Held mit Kunst und Stufe je Schritt, Zeit `1 +` Summe der Zeiten der Schritte, Tempo `1 +` Mittel der Regenerationswerte, Ablauf mit dem nächsten Schritt unter 0,3 der Bewegung (OpenSacred `arts.md` "A hero's combos", "A combo's run"). Die in der Karte genannten Lücken (Waldelfe 3 und 1006, Vampirin 1026, 1027, 1034 bis 1037, Dämonin 67) sind geschlossen; offen bleiben die Nebenpunkte in den Tabellen oben.

Noch offen für alle: Zauberseite und Kombos, Bonusstufen und Regenerationsboni (813, 814) aus Gegenständen, Künste der Kreaturen, Reiten. Neue Helden beginnen nur mit den Künsten der Vorlage, deren Bit 0 frei ist (`HeroCharacter`, OpenSacred `arts.md` "The heroes' starting arts"): die Seraphim also nur mit 1071, nicht mehr mit Zauber 18. Die angenäherten Stellen der Seraphim (Klinge als Kreisbahn, Flughöhe, Stab 3809) sind nicht überarbeitet.

## Testskript

Neu (nur für Tests und Bilder): `attack [R]` greift die nächste angreifbare Kreatur bis R Einheiten an, bis sie tot ist; `spawn TYP CX CY [N]` setzt N feindliche Kreaturen um die Zelle.

## Tests (`tests/test_combat.cpp`)

| Fall | Prüft |
|---|---|
| `combat_reach_sizes` | Größen und Reichweite (ohne Spieldaten) |
| `combat_exe_rolls` | Marken der Kette, Würfe beim Herankommen, für die Todesbewegung und die Angriffsvariante (ohne Spieldaten) |
| `combat_hit_reach` | Trefferweite 1,5 R für den Helden, 3 R für Kreaturen |
| `combat_thief_chains` | Diebe ketten jeden Schlag |
| `combat_champion_and_flight` | Champions nur aus Füllungen, Flucht nicht für Untote |
| `combat_motions` | MOTIONS.PAK Satz = Bewegung, MotionDesc leer, Angriffsplatz und Zeitpunkte der Seraphim und des Wolfs |
| `combat_hero_kills` | Werte über HeroCharacter, Wolf stirbt nach den Schlägen der Regeln, Schlagabstand, Leiche liegt und verschwindet, Ereignisse, Hase nicht angreifbar |
| `combat_creature_attacks` | Wolf bemerkt, kommt heran, beißt, Band R + 15, Heldin tötet ihn, Hase bleibt bei der Tier-KI |
| `combat_experience_loot` | Erfahrung nach der Regel, Stufenaufstieg, Beute als Bodengegenstände der Interaktion |
| `combat_variants_and_ticks` | Angriffsvariante je Schlag aus demselben Zufall wie die Regeln, Beginn und Treffer auf dem Takt, Schlagabstand |
| `combat_thief_weapons`, `combat_weapon_skill` | Waffen der Diebe: Hände, Schaden und A aus der Waffe, Angriffsplatz; Fertigkeit zur Waffe |
| `combat_hero_death` | Tod, Goldverlust, Liegen, Gegner lässt ab, Rückkehr an die Startzelle |
| `waypoint_resurrection` | ein Skript versetzt den Heimatpunkt, er bleibt im Spielstand, dort steht die Heldin wieder auf |
| `combat_regeneration` | RegNoEnemy und RegEnemyNear |
| `combat_sound_events` | Schritte, Kampfgeräusche mit Profilen |

## Bilder

Unter `docs/images/`, aufgenommen mit dem Testskript im Hintergrundmodus über Direct3D 9 in 1920 x 1080 (`sacred.exe -class 1 -no-intro -script ...`), BMP mit ffmpeg nach PNG:

| Bild | Zu sehen |
|---|---|
| `combat-wolves.png` | drei Wölfe kommen auf die Seraphim zu |
| `combat-fight.png` | die Seraphim kämpft mit den Wölfen, Schadenszahlen gelb (ihre Treffer) und rot (Bisse) |
| `combat-loot.png` | Leiche am Ende der Todesbewegung, ihr Gold mit Namensschild (Paket interact) |
| `combat-levelup.png` | nach drei Wölfen und acht Goblinkriegern Stufe 2 im Statistikfenster (Leben 102 von 137), ein magischer Zweihänder als Beute am Boden |

## Vermutet

- Stufe 1 ohne Spawnwerte.
- Trefferbewegung ersetzt statt überlagert.
- Stimme aus Items.pak `+0x24`, Heldenstimme, Bodengruppe der Schritte, Hörweite.
- Ort der Beute ±R(5, 25).

## Offene Punkte

- Lebensringe am Boden, Seelenfunken, Blutlache, Musik beim Tod.
- Abwehr (Platz 53 + c, Parade der NPCs in einem von vier Fällen), Fernkampf, die Lücken unter "Kampfkünste im Spiel".
- Gezeichnete Rüstung der Kreaturen, Haltung bewaffneter Kreaturen; Tabelle der Stimmen `0x68BBD0`; Wartezeiten der Stimmen.
- Mitkämpfende NPCs, Kreaturen gegeneinander, Gefolge, Mehrspieler-Treffer.
- Leine bei 2.500, Ausweichen um andere Kreaturen (Plätze rund um das Ziel), Türen im Weg.
- Detailstufe für die Leichenzeit, Flugbahn der Beute, Goldmaßstab 0,33.

## Integration

Geänderte bestehende Dateien (nur ergänzt):

- `engine/game/actors.h`: `Creature::fighting`; `engine/game/actor_ai.cpp`: keine Entscheidungen für kämpfende Kreaturen.
- `engine/game/game.h/.cpp`: `Game::face`.
- `engine/game/session.h/.cpp`: `GameSession::combat()`, `has_combat()`, angelegt in Ladeschritt 3 nach `HeroCharacter`, `update` ruft `Combat::update` nach der KI.
- `engine/scene/actor_models.h/.cpp`: Kampfbewegungen und Zeitpunkte, `ActorModel::entry` und `fight`; `engine/scene/actor_scene.cpp`: Kampfpose.
- `engine/interact/interaction.h/.cpp`: öffentliches `drop_loot`, `update` holt die Beute des Kampfs.
- `engine/flow/script.h/.cpp`: Befehle `attack` und `spawn`.
- `app/game_shell.cpp`: Klick auf Gegner nach der Interaktion, gehaltene Taste, Töne, Schadenszahlen, Bewegungsabfrage nach dem Laden, Skriptbefehle.
- `progress/features.txt`: "Creature AI and attacks", "Combat in the game", "Sounds in the game (steps, combat)".
- `README.md`: Stand, Bilder.

Neue Dateien: `engine/game/combat.*`, `app/combat_view.*`, `tests/test_combat.cpp`, diese Datei, Bilder `docs/images/combat-*.png`. Keine neue Bibliothek, keine Windows-API über XP SP3 hinaus.

Für den Integrations-Agenten: `docs/xp-build.md` Tabelle "Aufbau" bei `engine/game/` den Kampf nennen, Testliste um `test_combat`, Stand Meilenstein 7 und 8 (erster Gegner besiegt, Gegner greifen an).
