# Paket combat: Kampf im Spiel

Stand 06.12.2026, GOG 2.28. Der Held greift per Linksklick eine feindliche Kreatur an, läuft hin und schlägt mit der Bewegung seiner Waffe zu; der Treffer fällt am Trefferzeitpunkt der Bewegung und wird mit `rules::resolve_strike` gerechnet. Feindliche Kreaturen bemerken den Helden, kommen heran und schlagen zurück, getroffene Figuren spielen ihre Trefferbewegung, Tote ihre Todesbewegung, die Leiche bleibt 20 s. Erfahrung und Stufenaufstieg laufen über `game::HeroCharacter` (Paket hud), Beute fällt über `rules::roll_drops` an die Leiche und wird vom Paket interact als Bodengegenstand abgelegt. Stirbt der Held, verliert er Gold und steht nach 5 s an seinem Heimatpunkt wieder auf. Leben regeneriert nach den Regeln, Töne laufen über die Tonprofile, Schadenszahlen steigen über den Köpfen auf.

"Übernommen" heißt: aus OpenSacred `docs/re/*.md` (dort am Code der GOG-Exe 2.28 gelesen oder im laufenden Original gemessen), hier nicht selbst in Ghidra geprüft, kein Code übernommen. "Belegt" heißt: an den Spieldaten oder im Programm nachgeprüft (`tests/test_combat.cpp`, Fall in Klammern). "Vermutet" heißt: eigene Festlegung. Die Formeln selbst (Treffer, Schaden, Erfahrung, Beute, Regeneration) stehen mit Herkunft in `docs/module-rules.md`; dieses Paket ruft sie nur. Bauweise nach dem eigenen Projekt re-silver (`engine/game/combat*`, `docs/module-kampf.md`).

Weitere Abschnitte in eigenen Dateien:

- [combat/kampfkuenste.md](combat/kampfkuenste.md): "Kampfkünste im Spiel (#3708)"
- [combat/nachtform.md](combat/nachtform.md): "The Vampiress's night form" (Werte, Sonne, Blutrausch)
- [combat/region-bosses.md](combat/region-bosses.md): kill counters of the regions and their final battles
- [combat/messung-original.md](combat/messung-original.md): "S9: Der erste Kampf gegen die Exe", "Ist der Kampf zu hart? Gemessen gegen das laufende Original"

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

- Linksklick (übernommen, `fight.md` "The hero's attack", `0x6172C0`): auf eine lebende feindliche Kreatur ohne Dialog greift der Held an. Ein Klick gibt einen Schlag, gehalten schlägt er weiter;
- A left click on the ground gives up the attack and walks, also in the middle of a stroke: the stroke is cut and a hit not yet fallen is lost (`Combat::cut_for_walk`). The walk order is written by `0x52F13D` (dropped only with `+0x200` bit `0x10`, or for a hero in actions 7 and 10), and `0x4EE030` makes it the action in any action but 6, so the melee update `0x4E4CF0` runs no longer. Seen in the running original (`tools/oracle/scenarios/stroke-walk.txt`, Seraphim against a goblin warrior): a click 150, 300 or 450 ms after the click on the foe set off the walk about 0.3 s later and no blow of the hero was resolved. Proven (`combat_walk_cuts_the_stroke`, `app_click_on_ground_in_a_stroke`).
- Held on a foe, the button keeps the attack on it when the pointer slides onto the ground: in the original the Seraphim struck on until the button was released (same scenario, `stroke-held`). Not checked: sliding onto another foe (the engine attacks that one).
- Angreifbar sind nur feindliche Kreaturen (nach der Seite, siehe "Seiten") mit Creature.pak-Satz (übernommen, `fight.md` "Sides", "The hero's attack"): die Tiere der Seite 6, darunter die Hasen des Starts, sind Freunde der Helden, und ein Schlag auf einen Freund bleibt ohne Wirkung (`0x531E62`). Ausnahme sind vier Unikate mit Bonus 864, die den Träger zum Feind der Tiere machen (nicht umgesetzt). Belegt (`combat_hero_kills`): der Hase ist nicht angreifbar.
- Coming on: the hero runs along the way of the path search into the band R + 45 (taken over, "The hero's attack"). A new way is ordered every 0.3 s only while the target moves (the 0.3 s are our own value). In the original the melee state orders none at all: each tick it writes the target's place into the walk (read in the exe, `0x4E4726` to `0x4E4791`), and the walk searches again when that place has changed (taken over, `movement.md` "Searching again", `0x4F5EF3`) or by its own rules. Until 30.12.2026 the engine ordered the way again every 0.3 s for a target that stood still, too. Beside a corner each new search could turn him round: from 60 places around 4499,567 and 4500,568 he reached a foe at 4506,575 only 18 times within 15 s, now 60 times. The walk to a combat art (`HeroArts::walk_to_action`) had the same fault (26 of 60, now 60). Test `combat_hero_gets_round_a_corner` (SAC-7761).
- Reichweite R (übernommen, `fight.md`, `0x4DBC60`): ganzzahliges Mittel der Größen beider Typen, 130 ohne eigene Größe, Seraphim 100, Gladiator 120, Dunkelelfe 80 (110 mit Waffe), große Kreaturen bis 480; die Liste der Quelle steht als Daten in `Combat::type_size` (belegt `combat_reach_sizes`: Seraphim gegen Wolf R = 115).
- Schlag: Bewegung des Angriffsplatzes 79 + 5c der Waffenklasse c (Waffenart der Waffe in der rechten, sonst linken Hand, Weapon.pak `+0x1E`, 14 zählt als 12; fehlt der Platz: 89, 84, 79; übernommen `motions.md`, `0x5467A0`, `0x4118B0`). Tempo der Bewegung Angriffstempo / 100 · Kette 1,0 · GameSpeed · Eigenfaktor (`rules::attack_clip_rate`, `0x584FE0`, `0x4E5229`).
- Angriffsvariante (selbst gelesen, `0x546AF9`..`0x546BC1`): belegt das Modell ab 79 + 5c mehr als einen Platz am Stück (höchstens fünf), würfelt jeder Schlag des Helden, auch in der Kette (`0x4E500A`, `0x4E7D15`), `rand() / 32767 <= 0,2` und nur dann eine der anderen Varianten, `_ftol(rand() / 32767 * (n - 1) + 1)`. Der Wurf kommt vor der Auflösung des Schlags; Kreaturen würfeln nicht (`0x546BCE`). Jede Variante hat ihren Trefferzeitpunkt. Aufrufer von `0x5467A0` mit Aktion 4 im Angriff (selbst gelesen): `0x4E500A` (Beginn), `0x4E698D`, `0x4E6DEC`, `0x4E76DF`, `0x4E7D15`, `0x4E837E`, `0x4E854C` (Folgeschläge), `0x4E6093`, `0x4E6244` (Unterzustand 3) und `0x4E6396`..`0x4E63DF` (Unterzustand 1, nur wenn die Figur noch die Standbewegung zeigt). Dass je Schlag genau einer davon läuft, ist vermutet (nicht am laufenden Original gezählt). Belegt (`combat_motions`, `combat_variants_and_ticks`): die Seraphim hat mit dem Bastardschwert die Plätze 84 und 85 (Treffer bei 0,392 und 0,417).
- Trefferzeitpunkt (übernommen, `fight.md` "Melee", `0x4EA1F0`): Anteil der Bewegung aus MotionDesc `+0xA0`, 0 heißt 0,5; ein zweiter Treffer bei `+0xA4`, wenn gesetzt, nur für die Klasse der Helden. Die Probe der Reichweite (selbst gelesen, `0x4E6706`..`0x4E6720`, `0x4EA334`): der Angreifer mit Kennung bis 16 (Spieler) trifft bis 1,5 R, jede Kreatur bis 3 R (Grundlage R ist in der Quelle Hypothese). Belegt (`combat_hit_reach`): bei 2 R trifft nur die Kreatur.
- Chain: while the attack is held the next strike starts 0.2 / (speed / 100) s before the end of the running one, the time both motions blend (`0x593320`). It does not wait for the tick: the strike is queued (`+0x214`, blend time `+0x221`) and starts in the first frame in which the running motion has no more left than that (`0x594763`). Measured frame by frame in the original (SAC-3416): the Seraphim with speed 154 starts a strike every 52 frames of 1/60 s, 0.867 s. Proven (`combat_variants_and_ticks`).
- Belegt (`combat_hero_kills`): der Wolf (Stufe 1, 37 Leben) stirbt nach so vielen Schlägen, wie `rules::resolve_strike` mit dem gleichen Zufall und den gleichen Kampfwerten ergibt (hier 2).

Takt (übernommen, `ai.md` "The world's tick", dort an der laufenden Exe gemessen; `0x5375C0`): Beginn, Treffer und Ende eines Schlags fallen auf den Takt der Welt, für Held und Kreaturen, der Treffer im ersten Takt nach seinem Anteil; nur ein Folgeschlag des Helden beginnt im Bild (oben, "Chain"). Die Engine nimmt feste Takte von 0,1 s, das Original 0,1 bis 0,117 s (je nach Bildrate). Belegt (`combat_variants_and_ticks`): die Seraphim schlägt gehalten alle 0,867 s, die Treffer liegen deshalb 0,8 oder 0,9 s auseinander, wie im Original. Nicht gebaut: nach einem Klick vergehen im Original zwei Takte bis zum Schlag.

### Fernkampf des Helden

- Fernkämpfer ist der Held mit Waffenklasse 7 (Bogen) oder ab 12 (Armbrust, Schusswaffen). Ein Klick auf einen Gegner schießt von dort, wo er steht (übernommen, `fight.md` "At range: the AI's state 8", AI-Zustand 8 bei `0x53AB68`, dort mit 107 und 537 Einheiten Abstand gesehen). Weiter als 800 oder ohne freie Sicht läuft er heran, bis 450 (dass das Band dem der Bogenschützen entspricht, ist in der Quelle Hypothese).
- Der Pfeil verlässt die Sehne am ersten Trefferzeitpunkt der Bewegung (MotionDesc `+0xA0`) und trifft den ersten Gegner im Weg; der zweite Treffer entfällt. Flug: 600 Einheiten je Sekunde, 1,5 s (Tempo aus dem Schuss der Waldelfe, dort gesehen).
- Strg+Klick (übernommen, `0x52EE90`): der Held schlägt oder schießt sofort von der Stelle, auf die Kreatur unter dem Zeiger oder auf den Bodenpunkt, ohne hinzulaufen. `Combat::attack_here`. Das Testskript kennt kein Strg.
- Umschalt heißt im Original Gehen statt Laufen (`0x4F5193`), nicht Anhalten; dazu gehört die Abwehrbewegung im Stand (`0x546422`), die fehlt.
- Schusston: Gruppe SHOOT (3) des Waffenprofils am Schützen (übernommen, `sound.md` "The weapons", `0x4DF047`), auch bei den Pfeilkünsten 1004, 1006, 1007 und 1008.
- Multipfeil (1005): solange die Wirkung läuft, schießt jeder gewöhnliche Schuss `⌊(50 + 144 L) / (77 + 20 L)⌋` Pfeile, der i-te nach dem ersten um `⌈i/2⌉ · 0,05` rad abwechselnd gedreht, jeder mit Schaden mal `0,83^n` (übernommen, `fight.md`, Wirkung `0x15`, `0x56D173`).
- Belegt durch Test (`combat_bow`): die Waldelfe steht beim Schießen, Pfeile treffen, der Schuss hat Profil und Gruppe, die Lebensringe erscheinen, Strg+Klick trifft von der Stelle.
- Abweichungen: der Pfeil ist ein leuchtender Punkt statt des Pfeilmodells; Schusswaffen (Klassen 13, 14) schießen hier ebenfalls ein Geschoss, das Original trifft mit ihnen sofort; der Trefferton des Pfeils ist der des Waffenprofils (im Original ist der Pfeilton selbst unhörbar, hörbar sind die des Kampfes); Ablenkung (Wirkung `0x19`), Steckenbleiben und Durchschlag bei Geistern fehlen; Multipfeil vervielfacht keine Pfeilkunst.

### Kreaturen kämpfen

- Wecken (übernommen, `ai.md` "Dormant and awake", `fight.md` "Who fights"): beim Umsehen des Helden alle 0,3 s jede feindliche Kreatur bis 800 Einheiten (400, solange der Held läuft), wach bis 1.500 entlang x und 1.000 entlang y, die den Kampftest besteht (`rules::creature_engages`, `0x542B20`; Bosse und Champions immer) und den Helden in gerader Linie sieht (`0x4FCC80`). Belegt (`combat_creature_attacks`): ein Wolf in 6 Zellen bemerkt die stehende Heldin nach 0,30 s.
- Während des Kampfs ruhen die Entscheidungen der Kreaturen-KI (`Creature::fighting`); der Kampf befiehlt die Wege über `CreatureBrain::order_walk`. Tiere und neutrale Kreaturen bleiben bei der KI aus `actor_ai` (belegt: ein Hase ohne Kampfzustand flieht wie bisher).
- Herankommen (übernommen, `fight.md` "Places", "Melee: the AI's state 4"): Ziel ist der Ort des Helden, neu, wenn er sich weiter als 20 bewegt hat. Lauf oder Gang (selbst gelesen): `rand() % 11 > 3` (`0x4E13CD`), dann für jede Kreatur außer der Klasse 5 noch `rand() % 3 != 0` (`0x4E2130`); Schlag, sobald der Held im Band R + 15 steht. Belegt: der Wolf steht beim Beißen 117 vom Helden bei R = 115; die Würfe (`combat_exe_rolls`).
- Schlag: Angriffsplatz 79 + 5c der Waffenklasse c ihrer Waffe (0 ohne), Tempo nach `rules::attack_clip_rate` mit dem Angriffstempo des Kampfblocks (140, mit Waffe und Fertigkeit mehr, mit einer Waffe über der eigenen Stufe weniger), ein Treffer je Schlag am ersten Zeitpunkt (übernommen: "The second hit is the heroes' class's alone"). Treffer auf den Helden mit `rules::resolve_strike` (Schwierigkeit, Schadensgrenze an Spielern), danach Niederschlag (`rules::knockdown`).
- Kette (übernommen, `fight.md` "The strike's end and its chain"): steht der Held näher als R + 30 und sieht ihn die Kreatur, schlägt sie sofort wieder; ein Schlag ohne Kette braucht danach zwei Takte der KI, bevor der nächste beginnt (übernommen, im Original 89 bis 93 statt 77 bis 82 Bilder zwischen den Anfängen; `combat_unchained_pause`). Typen mit Marke `+0x25F` (Liste der Quelle als Daten in `Combat::chain_marked`, darunter Goblinkrieger 76 und Wolf 512) nur bei `rand() & 3 == 0`, alle anderen immer, darunter die Diebe 313 und 314 des Starts. Belegt (`combat_thief_chains`): sechs Schläge des Diebs, fünf davon gekettet.
- Flucht (übernommen, `fight.md`, `ai.md`): bei höchstens einem Drittel des Lebens, Held näher als 199, kein Boss, nicht Klasse 1 oder 5, einmal je Kampf, in einem von acht Takten, solange der Held nicht zuschlägt: 700 Einheiten weg im Lauf. Belegt (`combat_champion_and_flight`): der Goblin flieht, das Skelett 32 nicht.
- Kreatur gegen Kreatur: nur auf Befehl eines Skripts (`Attack` 92) und als Gegenwehr, siehe `module-script.md` "SetHP, Attack und SetGroupState". Tiere und Gefolge suchen sich keine Gegner.
- Aufgeben: Held weiter als 2.000 oder Kreatur weiter als 5.000 von zu Hause (übernommen, Leine `0x4E4023`; die Bedingungen bei 2.500 und voller Gesundheit sind nicht umgesetzt), dann geht sie nach Hause und wird wieder Teil der KI.
- Stufe einer Kreatur (übernommen, `spawning.md`): beim ersten Kampfkontakt nach den Spawnwerten ihres Sektors, aus `CreateNPC` mit `rules::spawn_level`, aus `FillSector` mit `rules::fill_level` schon beim Füllen, einmal für den ganzen Lauf (`0x47D1AF`, Karte 3615; Spielstandabschnitt `CLVL`); ohne Spawnwerte 1 (vermutet). Champions macht nur `FillSector` (`0x47E6B7`), ihre Stufe ist die des Gegners + 2 im Band des Sektors (`rules::champion_level`, `0x550E50`). Kampfblock `rules::compute_creature_block`. Belegt (`combat_champion_and_flight`, `rules_first_levels`).

### Waffen der Kreaturen

- Ausrüstung: die `02` eines `CreateNPC` nach der Kreatur und `EquipNPC`. Hände (übernommen, `equipment.md`, `0x54B130`, `0x54ACC0`): Bögen und Armbrüste (Waffenart 7, 12) und Schilde links, jede andere Waffe rechts, eine zweite links (`creature_hands`).
- Gezeichnet wird bei Kreaturen neben den Händen auch die Rüstung: jedes Teil in den ersten freien Platz seiner Kategorie (`0x54ACC0`, `0x54B130`), dieselben 19 Plätze wie beim Helden (`0x401A70`, übernommen `equipment.md`). Test `creature_armour_drawn`.
- Machen (selbst gelesen, `0x484995`..`0x4849EA`): auf der Stufe der Kreatur im Bronze-Maßstab (`0x5522D0`), je Gegenstand zwei Würfe `rand() & 3` vor dem Macher `0x5D5080` (der zweite ist der Qualitätsschlüssel, `module-rules.md`, "The quality pass"). Hier wie die Stufe beim ersten Kampfkontakt.
- Kampfblock (selbst gelesen, `0x5796C7`..`0x5796F7`, `0x57B8F6`): bewaffnet ist, wessen Waffenklasse nicht 0 ist oder wer etwas rechts hält; dann zählen die Schadensboni aus `Creature.pak` und der waffenlose Schaden nicht, die Widerstandsboni weiter. Dazu Schaden, Widerstand, A, D und Boni der Gegenstände (wie beim Helden), mit Fernwaffe die Geschicklichkeit im physischen Faktor, die Fertigkeit zur Waffe (`rules::weapon_skill_for`, übernommen `0x578ED0`) und das Tempo gesenkt, wenn die Waffe mehr Stufe verlangt (übernommen, `0x57C6BB`).
- Gezeichnet in der Hand wie beim Helden (`ActorScene::weapons_of`), Töne mit dem Profil der Waffe, Reichweite mit der Größe "bewaffnet" (Dunkelelfen).
- Belegt (`combat_thief_weapons`): die Diebe aus `Sector50040Init` halten verschiedenes, 314 den Dolch 1712 (`DAGGER.GRN`, Klasse 5, rechts), 313 den **kurzen Bogen** 1732 (`BOW_SHORT.GRN`, Klasse 7, links). Dolch auf Stufe 1: physisch 28,9 bis 32,5 statt 10,2 bis 18,1 waffenlos, A 30,5 statt 22,5. Im Bild gesehen: Dolch in der Hand, der Bogen beim Schuss.
- Offen: im Stehen und Gehen spielen bewaffnete Kreaturen noch die Haltung ohne Waffe (Plätze 1 + c, 27 + c, 40 + c), dadurch liegt der Bogen schief in der Hand; getragene Rüstung zählt im Kampfblock, wird aber nicht gezeichnet.

### Creatures that shoot

A creature with a weapon of class 7 (bow), 12 or 14 (crossbow, musket) or 13 (pistol) in either hand (`0x54A2A0`) fights in the AI's state 8 (`0x4DBFC0`) instead of the melee state 4 (`0x4E0300`, which hands over at `0x4E03B8`). Read in the exe for SAC-6717. Engine: `engine/game/creature_archer.cpp`, the arrow is `kBowShot` of `creature_arts.cpp`, the same as the dryads'. d is the distance to the target, R the reach (`0x4DBC60`).

- A fight, and each shot after the first, begins with the look for the target (`0x542B20`), which asks for a free line (`0x4FCC80`). Then with 250 <= d <= 650 the creature shoots at once.
- d < 300: it steps back to the point as far away again (its own place mirrored, 2 own - target), by a coin running, else walking backwards; class 5 always walks. After ten such steps it shoots from where it stands, then without asking for the sight.
- d > 800: it walks to the target and stops at 450. d > 2,000: it gives up.
- From 300 on without a free line it walks along the circle about the target, turned by `rand() % 61 - 30` degrees (`0x4DC8B6`), until it sees the target.
- Otherwise it shoots (`0x4DC9A3`): the attack motion of the weapon at its attack speed, the arrow leaves at the hit point (`Projectile_FireShot`, `0x4DCB80`). Shots do not chain: the look and the start take two ticks of the AI (`0x53AB6F`), like after an unchained strike.
- Blade (`0x4D4B70`): with d <= 1.5 R and a target that fights this very creature, by a coin the bow goes and a blade comes: type 1753 in one of four, else 1712 in one of three, else 1724 or 1719 by a coin. In three of four it notes to take a bow again (+0x2B8, bit 0x10); class 5 never does (but type 256), goblins (76) only in one of three before that roll. With the note and d > R + 100 it gets a new bow, 1732 or 1733 (`0x4D4A80`, called from the melee state).
- Class 5 with d < 150 lets its bow fall to the ground in one decision of four and fights on by hand.
- Confused it stands and does not shoot (`0x4DC293`).
- Proven by test: `combat_creature_archer_shoots` (13 shots in 15 s from 429 away, two ticks between them, no step), `_wall`, `_distance`, `_blade`, `_undead`, `net_world_creature_arrow`.
- Assumptions: the pace on the way to the target is that of the other creatures; without a free line at the start of a fight the creature goes round at once.
- Differences: whoever steps back walking turns his back, the original walks backwards. A gun shoots a missile here, in the original it strikes at once. Against another creature an archer still fights by hand. Against another player's hero the host does not know whom he fights, so no blade is drawn. A confused archer still comes up. A mounted creature shoots from under 800 at any distance (`0x4DBFC0`), here it steps back.

### Waffen und Rüstung der Füllungen

Karte 3615, selbst gelesen, wo nicht anders vermerkt. `FillSector` ruft für jede Kreatur gleich nach der Typwahl `0x47F8E0` (`0x47D625`) und gibt ihr bis zu drei Gegenstände: Waffe, zweiten Gegenstand, getragenes Stück. Der Kreaturenmacher `0x480D40` legt sie in dieser Reihenfolge an (`0x54B130`, Platz aus `0x54ACC0`) und zerstört, was keinen Platz bekommt (`0x48111A` bis `0x481174`). Umsetzung `engine/game/fill_packs.cpp`.

- **Mit Regel:** die erste `MakeGroup`-Regel des laufenden `Enter`, die den Typ nennt, gilt, auch wenn sie nichts gibt. Je Platz `rand() % 100` unter der Chance, dann ein Eintrag des Pools aus `wea.bin` (`0x47FA86` bis `0x47FC15`).
- **Ohne Regel** (`0x47FD72` bis `0x480547`): die Waffenart nach den Angriffsbewegungen des Modells in `models.pak` (`0x4117B0`), je vorhandener Bewegung ein Wurf in fester Folge: Armbrust (`0x8B`, 1 von 7), Bogen (`0x72`, Elfen jeder zweite, sonst 1 von 7), einhändig (`0x54`, 1 von 5), Art 2 (`0x59`), zwei Waffen (`0x77`), Art 3 (`0x5E`), Art 5 (`0x68`, `0x6D`). Die Waffe wählt die Typwahl der Beute `0x5C7FA0` (Kategorie 5, die Art, Stufe des Laufs, Qualität 14, ohne Setteile; das dritte Argument, 100 oder die Stufe, liest sie nicht; wie bei der Beute gewinnt in einem Teil der Fälle, was der Held tragen kann). Zur einhändigen kommt ein Schild bei `rand() & 3 == 1`, sonst bei ungeradem Wurf, wenn die Stufe des Laufs unter der des Helden liegt (`0x47FFF5`; das fünfte Argument von `0x47F8E0` ist die Heldenstufe, `0x47C6BA`). Die Elfen erkennt das Original am Namen mit `ELVE`: die Typen 4, 5, 105, 108, 133, 134, 319 bis 321, 326, 327 und 693 (Namenstabelle `0x8EC328`).
- **Getragenes Stück ohne Regel:** `rand() % 21` in der Liste des Typs, darüber hinaus nichts: 38 hat 3785 bis 3792, 39 und 40 3776 bis 3784, 76, 118 und 127 bis 129 3089 bis 3094, 4 und 319 bis 321 3754 bis 3761 und 3160 bis 3164, 259 und 304 bis 306 3810 bis 3825, 260, 307 und 308 3826 bis 3836.
- **Gemeinsamer Schluss** (`0x480547` bis `0x48086E`): eine Armbrust oder Muskete (Art 12, 14) ohne Bewegung `0x8B` wird ein Bogen (mit `0x72`) oder eine einhändige Waffe. Eigene Listen: Oger 39, 40 eine von 1800 bis 1804; Trolle 49, 51 die 1801 oder 1802; 202, 344, 359 die 1800, 1803 oder 1804; Wachen 187, 204 bis 208, 253 bis 255, 330 bis 332 eine von 3651, 3652, 3655 bis 3657 und als zweites 3653 oder 3654; Goblins behalten alles; bei allen anderen werden aus 1800 bis 1804 die 1723, 1720, 1759, 1729, 1752. Den zweiten Gegenstand gibt es nur nach einer Waffe, die nicht von den Arten 2, 3, 4, 7, 12 ist.
- **Rüstungswechsel** (`0x43CA20`, `Rust.bin`): abgeleitete Gegenstände (2000 bis 2999, 6500 bis 7999) zählen mit ihrem Elterntyp, verwandte Kreaturtypen sind zusammengelegt (etwa 118 und 127 bis 129 auf 76). Items.pak `+0x74` des Gegenstands nennt die Liste in `Rust.bin` (Lader `0x42FE7F`, Eintrag = Listennummer), Paare (Kreaturtyp, Gegenstand). Ringe, Amulette und Stücke ohne Liste bleiben; nennt die Liste den Typ nicht, gibt es nichts; Typen unter 32 behalten das Stück.

Belegt an den Daten (`combat_fill_armour`): Pool 71 der Goblinregel sind nur Waffen, alle elf Stücke ihres Pools 19 bestehen den Wechsel, in den Lagern tragen 23 von 83 Goblinkriegern eines (Chance 25 %). Würfe und Listen ohne Daten: `combat_rule_items`, `combat_general_items`.

Nicht gebaut: Name und Zauber der Regel; die Regeln für `CreateNPC` mit Operand `54` (Aufruf `0x484903`); der Macher `0x5D5080` läuft für Füllungen im Original sofort auf der Stufe des Laufs mit dem Byte `8B` der Regel, hier wie bei `CreateNPC` beim ersten Kampfkontakt auf der Stufe der Kreatur; Kreaturen der Klasse 4 nehmen im Original außer auf Platz 0 nichts an (`0x555F95`).

### Gruppenalarm

Karte 3615, selbst gelesen. Die Gruppennummer steht an der Kreatur in `+0x249`, die Mitgliederlisten beim Skriptmanager (`0x4A9EF0` trägt ein). Sie kommt aus `CreateNPC` mit Marke `11` oder von `FillSector`: wer neben seinen Anführer rückt, übernimmt dessen Nummer, und der erste würfelt sie mit `rand() % 5001 + 5000`, neu, solange eine lebende Kreatur sie hat (`0x47E298` bis `0x47E3A4`, Eintrag `0x47EFD0`). Ein Anführer ohne Gefolge bleibt ohne Gruppe.

Der Alarm `0x46AE70` (Gruppe, Rufer) geht an jedes andere Mitglied im KI-Zustand 0: es bekommt das Ereignis `0x100` mit dem Ziel des Rufers, wenn der kämpft (Zustand 4 oder 8: `+0x104`; Aktion 3 oder 5 oder Zustand 6 oder 11: `+0x158`), den Helden, wenn der Rufer tot ist, und wird sonst geweckt (`0x59F580`). Ausgelöst wird er:

- beim Aufnehmen eines Ziels, in einem von zwei Fällen (`0x5442B4` bis `0x5442DC`),
- wenn ein Mitglied von einem Schlag erreicht wird, in einem von drei Fällen (`0x535DA6` bis `0x535DD3`, Wurf `0x443B20`(0, 2)),
- beim Tod eines Mitglieds immer, außer bei Bit `0x40` in `+0x200` (`0x5337AB` bis `0x5337CE`),
- von einem stehenden Mitglied, dessen Gruppe kämpft (`0x54EB19`); er weckt nur.

Umsetzung `engine/game/combat_group.cpp`, Test `combat_fill_packs`. Nicht gebaut: das bloße Wecken (ein geweckter Feind ohne Ziel und ohne Verhalten tut hier nichts) und die Ausnahme durch Bit `0x40` (Bedeutung offen, hier ruft jeder Tod). Eigene Festlegung: wer einem Skript folgt, gehalten oder bekehrt ist, folgt dem Ruf nicht.

### Treffer, Tod und Leichen

- Treffer: der Getroffene spielt Platz 175 mit Tempo 3,0, solange er nicht selbst zuschlägt (übernommen, "The struck creature's hit clip"). Das Original legt die Bewegung mit Gewicht 0,25 (am Helden 0,1) über die laufende; hier ersetzt sie sie (vermutet, es gibt noch keinen Mischer).
- Tod (übernommen, "The bodies' end", `0x53EF90`): Platz 174 bei `rand() % 100 + 1 >= 20` (>= 50 bei einem Modell ohne 228), sonst 173; 228 in fünf von sechs Würfen, wenn das Modell sie hat. Gewürfelt wird nach Beute und Erfahrung, weil im Original erst die Sterbeaktion würfelt. Die Todesbewegung wird kurz vor ihrem Ende gehalten (es gibt keinen Platz "liegt tot").
- Leiche: mit Dialog, Flag `0x2000` oder Funktion bleibt sie liegen (`0x542937`). Sonst verschwindet sie 20 s nach dem Tod (DETAILLEVEL 2; bei 1 nach 5 s, bei 0 nach 2 s; übernommen). Belegt (`combat_hero_kills`): nach 4 s liegt die Leiche, nach 21 s ist sie fort. Seelenfunken (Objekt 780) und Blutlache (907) fehlen.

### The undead that rise again

Read in the exe (SAC-9339): the decision at `0x532BD6` to `0x533050`, the rising at `0x541E8D` and its three sisters (`0x541A0D`, `0x54233F`, `0x5424C9`). Engine: `rules/second_life.cpp`, `game/combat_second_life.cpp`, tests `second_life_*`.

- Types 48, 80, 81, 142 and 143 stand up once (`0x532E5A`, `0x532E8D`; bit `0x200` of `+0x1F4` marks the used life, champions and bosses do not rise in their own body). The warrior 32 stands up as 113, 116 or 112 (two draws of one in three), 112 as 114 or 117, 113 as 114, 116 as 117, 114 and 117 as 115 (`0x53305B` to `0x53338A`). Every other undead (class 5 of Creature.pak) dies for good at the first death.
- Chance against a roll of 0 to 100: 90, or 45 when the field `+0x14` of the blow is set. That this field means a combat art or an arrow is an assumption.
- Halved when R(0, damage) is below the fire damage of the blow (`0x532C03`), and halved again after a hit with an item bonus against the undead (bit `0x80` of `+0x2B7`, set at `0x56AE38`). None when the killer has bit `0x80000` in `+0xB0` (`0x532C48`, set at `0x584298` by the purple potion, event 6 of `0x52E590`).
- Six pieces of set 1 and eight of set 18 each take 30 % times the factor of the difficulty off the chance of the local hero (`0x532C5A`, `0x532CC1`).
- Exorcism (effect 863, sets 54 and 61) kills for good (`0x532D39` to `0x532E36`, its chance against R(0, 99)). In a network game every death is final (`0x532DE1`). The rolls for fire and exorcism are drawn at the death of every undead.
- It lies for more than 4 s from its death, then stands up with a half, a third or a quarter of its full health (`0x541EBC`).
- The first death gives no loot, no experience and no count, neither for `SetOnKill` nor for the region (`0x533C78`; `0x534786` jumps over both to `0x5337AB`). The alarm of the group and the death function come at the first death already (`0x5337CE`, `0x53E915`). A death without a killer (`SetHP` 0) is final.
- The purple potion sets `rules::LastBlow::purple_potion` while it works (`module-rules.md` "Potions"). Open: a bonus against the undead does not reach `rules::LastBlow::bonus_undead` yet. Missing too are the effect at the rising (object `0x30D`) and the health that types 48, 80 and 81 take from a killer of a lower level when they fall (`0x532EDF` to `0x53302E`).

### Erfahrung, Stufen, Beute

- Erfahrung je Tötung `rules::kill_experience` (Stufe der Kreatur auf Bronze-Maßstab, Boss, Champion, Schwierigkeit), gutgeschrieben über `HeroCharacter::add_experience`; über einer Stufengrenze rechnet `HeroCharacter` Stufe, Punkte und Werte neu und füllt das Leben (übernommen `0x564D60`, `0x57E160`). Belegt (`combat_experience_loot`): Goblinkrieger Stufe 2 gibt 45 Erfahrung wie die Regel; knapp unter 300 bringt die nächste Tötung Stufe 2, Höchstleben 119 → 137, Leben voll, ein Attributpunkt, ein Fertigkeitspunkt.
- Tötet Gefolge (Gerufene, Angeworbene, Erweckte) oder ein Bekehrter, bekommt der Held Erfahrung und Beute wie bei einem eigenen Schlag. Exe: die Todesbehandlung ersetzt einen Töter mit Flag `0x40000` in `+0x1F4` (Wirkung 14, gesetzt `0x5830B9`) durch den Helden (`0x533C0F`) und belohnt sonst Töter mit Kennung bis 16 oder aus der Gefolgeliste des Helden `+0x39C` (`0x533CD2..0x533D07`, Suche `0x4FC900`); `sdk_HIRE` trägt dort ein (`0x54CFF1` ruft `0x54B200`). Nicht umgesetzt: der Zuschlag auf diese Erfahrung aus dem Heldenwert `0x34B` (`0x5347B5..0x534833`). Test `combat_arts_vampiress`.
- Beute `rules::roll_drops` beim Tod (Spielertötung), **vor** der Erfahrung (übernommen, `items.md` "Who drops", `0x533BA8`): eine Tötung, die den Helden aufsteigen lässt, würfelt noch mit der alten Stufe. `Combat` legt jeden Gegenstand mit dem Ort der Leiche in `drops()`; `Interaction::update` holt sie mit `take_drops()` ab und legt sie mit `Interaction::drop_loot` als Bodengegenstände (Objekt der Population mit Modell des Typs und `interact::GroundItem`) ab, aufheben wie jeden Bodengegenstand. Belegt: nach sieben Tötungen drei Beutestücke, alle drei als Bodengegenstand bei ihrer Leiche, Beute-Ereignis vor Erfahrung.
- Ort (übernommen, `items.md` "On the ground"): im Original landet die Beute durch einen Fehler etwa eine Einheit neben der Leiche; hier je Achse ±R(5, 25) um die Leiche, damit mehrere Teile einzeln anklickbar bleiben (vermutet). Flugbahn, Drall und der Goldmaßstab 0,33 fehlen.

### Regeneration

`rules::RegenAccumulator` je Takt der Welt (übernommen, `fight.md` "Health", `0x562730`): Wert 2 a3 mal Faktor der Fertigkeit 10 (Kurve HP_VW wie beim Leben, vermutet); der Held mit RegInFight, solange ein Feind bis 350 steht oder er in den letzten 2 s geschlagen hat oder getroffen wurde, RegEnemyNear mit einem wachen Feind bis 1.000, sonst RegNoEnemy; Kreaturen immer RegInFight. Belegt (`combat_regeneration`): ohne Feind 60 → 73 Leben in 10 s (Wert 44, 1,38 je Sekunde), mit einem Feind in 16 Zellen 60 → 65.

Sacred hat kein Mana; die zweite Regeneration des Originals ist die der Kampfkünste (`rules::tick_arts`), sie läuft in "Kampfkünste im Spiel". Den Heiltrank auf der Leertaste trinkt das Paket hud (`Hud::drink` über `HeroCharacter::set_health`). Welchen Trank die Taste nimmt: `module-rules.md` "Potions".

### Tod und Rückkehr des Helden

Übernommen: Leben 0 spielt die Todesbewegung, der Held liegt 5 s (gesehen 4,8 s) und steht dann an seinem Heimatpunkt (`+0x2B9..+0x2C5`) mit vollem Leben auf; Stufe, Erfahrung und Gegenstände bleiben, Gold verliert er 1/20 (Bronze) bis 1/2 (Niob) (`0x53E4A8`, `rules::death_gold_toll`). Kreaturen lassen ab. Wo der Heimatpunkt liegt, steht unter "Auferstehungspunkt". Belegt (`combat_hero_death`): ein Goblinkrieger auf Stufe 40 tötet die Heldin nach 8,2 s, von 5.000 Gold (im Test gesetzt, ein neues Spiel hat 0) bleiben 4.750, nach 4 s liegt sie noch, nach 5 s steht sie an der Startzelle (3236, 2511, 1) mit vollem Leben. Musik `MUSIC_DEATH` und Stimme `ENEMYKILLME` fehlen.

A hardcore hero does not come back: the check of his flag at `0x541073` stands before the whole way home, he stays where he fell (`combat.cpp` `update_hero`, tests `hero_save_hardcore_death` and `original_save_dead_hero`). The flag: [module-savegame.md](module-savegame.md) "Hardcore heroes".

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

## Counted fights

The first fight, counted in the running original on 30.12.2026 (SAC-3416): scenario `tools/oracle/scenarios/s9-kampf.txt`, three runs, 323 goblin warriors (type 76; 163 on level 1 with 52 health, 160 on level 2 with 61) killed before the chapel by a new Seraphim on level 1 with her bastard sword, on Bronze. Counted with `tools/oracle/fight_count.py`. The hits of both sides include those on goblins that were not killed. In brackets the 99 % confidence range of the mean (Wilson for shares, normal for the others), for damage also the smallest and largest hit. The engine kills 1000 goblins in `combat_first_fight_vs_original`; each value has to lie within the range.

| | Level 1, original | Engine | Level 2, original | Engine |
|---|---|---|---|---|
| hero's share of hits | 70.8 % (65.5 % to 75.6 %) | 68.2 % | 63.6 % (59.0 % to 68.0 %) | 66.0 % |
| hero's damage per hit | 25.98 (25.87 to 26.09), 24 to 28 | 26.02, 24 to 28 | 25.57 (25.46 to 25.67), 24 to 27 | 25.60, 24 to 27 |
| goblin's share of hits | 32.2 % (27.1 % to 37.8 %) | 29.7 % | 32.8 % (28.3 % to 37.7 %) | 33.6 % |
| goblin's damage per hit | 8.75 (8.42 to 9.08), 6 to 11 | 8.69, 6 to 11 | 8.83 (8.52 to 9.14), 6 to 12 | 9.05, 6 to 12 |
| blows per kill | 3.30 (3.04 to 3.56) | 3.40 | 4.72 (4.41 to 5.03) | 4.55 |
| seconds per kill (in the chain) | 1.99 (1.78 to 2.21) | 2.10 | 3.14 (2.88 to 3.41) | 3.10 |
| seconds between two blows | 0.88 (0.87 to 0.89) | 0.88 | 0.88 (0.87 to 0.88) | 0.87 |
| drops per kill | 0.29 (0.19 to 0.40) | 0.35 | 0.33 (0.23 to 0.43) | 0.34 |

- Drops: 101 items from 323 kills (27 weapon, 23 armour, 23 special, 14 upgrade, 10 potion, 2 ring, 2 shield). "Upgrade" are the smith's parts (`cItemUpgrade`), "special" is mostly type 5132. The classes are those of the exe's type information.
- Seconds per kill: only the time between two blows on the same goblin, one after the other. In the original four goblins stand around her, and she changes between them or walks after one. With that a kill takes 2.06 s (1.82 to 2.30) on level 1 and 3.45 s (3.12 to 3.78) on level 2, the engine's duel 2.10 and 3.10 s. The rest is no comparison of equal things, see `abweichungen.md` section 2.
- The count changed two things in the engine: the next strike of a chain does not wait for the tick (above, "Chain"), and the damage of a player grows with the time he survives (`module-rules.md`, "Kampf", step 5). In the recordings she was in combat stance for 420 and 447 s in the end, so her damage grew by up to 2.4 %; the 1000 goblins of the test are spread over the same time.
- Between two blows lie 0.8 or 0.9 s, seldom more: 52 frames, and the hit falls on the next tick of 0.1 s.

## Seiten: wer wessen Feind ist

- Feindschaft folgt allein aus der Seite der Kreatur (`+0x1F0`), nicht aus dem Flagwort: `0x548F60` und `0x549000` fragen `0x423580`, das die Tabelle mit 16 x 16 Bytes bei `0x890A30` liest (0 Feind). Spalte 1, die Helden: Feinde sind die Seiten 2, 5 und 8 bis 15, Freunde 0, 1, 3, 4, 6 und 7 (Bytes aus der Exe gelesen). Bei uns `side_hostile` (`engine/game/actors.cpp`) und `Creature::hostile`. Flagbit 0 heißt nur "wach".
- Seite beim Erzeugen: die Klasse aus `Creature.pak` (`0x43ADC0`, gesetzt mit `0x52E420`).
- Füllungen (`0x480D40`, `0x480FB9` bis `0x4810A7`): Feindlichkeit des Eintrags über 0 feindlich, 0 friedlich, unter 0 nach der Klasse. `08` und `0E` des Datensatzes gehen vor (bestehendes Verhalten).
- `CreateNPC` (`0x482510`): `08` feindlich, `0E`, `2B`, `2E`, `30`, `32` und `42` friedlich, die letzte Marke zählt. Ohne Angabe sind die Modi `46` und `4C` friedlich (`0x483616`), `85` ist Seite 2 (`0x48344E`), sonst bleibt die Klasse.
- `SetNPCState` (`0x461540`, Leser `0x48BB40`): `85` ist Seite 2 (`0x461776`), danach `08` (Seite 2 oder 14) und `0E` (Seite 3 oder 7); ohne beide bleibt die Seite.
- Spielstände ohne den Abschnitt `SIDE` wurden mit Flagbit 0 als Feindmarke geschrieben und werden so gelesen.
- Item effect 864 (`0x42370C` to `0x42381A`): while the hero wears it, creatures of class 6 (`0x426A30`) are his foes, except those that follow somebody; horses are class 4. An animal keeps its flag word, so it grazes or flees as before and only can be struck; one that appears without a word gets bit 0 and fights (`0x542B20`, `0x544590`). Engine: `game/animal_foes.cpp`, `Creature::foe_by_item`, which the save does not hold. The original asks per pair of creatures. With us a creature has one side for all, so in a network game the host's piece counts for every player and a guest's for none.
- Nicht umgesetzt: die Ausnahmen für befreundete Paare in `0x423580` (Typ 75 gegen alle außer 75, 99, 109; 189 und 334 gegen 245 und 188; Reiter eines Pferds), `8D` (friedlich bis zum Ende der Auftauch-Animation, die wir nicht spielen) und die Seite 9 des stehenden großen Dämons (Typ 53, `0x546038`).

## Bewegungen und Zeitpunkte

Plätze (übernommen, `motions.md` "The slots of the actions"): Kampfhaltung 14 + c (Klasse 13: 236), Abwehr 53 + c, Angriff 79 + 5c (Klasse 13: 241), Treffer 175, Tod 173, 174, 228 bis 233. `ActorModels::fight_slot` wählt sie mit den Rückfällen oben. Belegt (`combat_motions`): die Seraphim mit dem Bastardschwert (Klasse 1) nimmt Platz 84, Dauer 1,90 s, Treffer bei 0,392; der Wolf 1,58 s, Treffer bei 0,323.

Zeitpunkte: die Felder `+0x80`/`+0x84` (Füße), `+0x9C` (Eigenfaktor), `+0xA0`, `+0xA4` (Treffer) der MotionDesc sind in models.pak **bei keiner Bewegung gefüllt** (belegt, `combat_motions`: 0 von 3.420); die Werte stehen in MOTIONS.PAK, Satz o gehört zur Bewegung mit der Ordinalzahl o (belegt: Feld `+0x00` = o bei allen 3.423 Sätzen; 1.055 Bewegungen haben dort einen Trefferzeitpunkt). Der Client überträgt sie also beim Laden; `fight_timing` liest MOTIONS.PAK (`set_motion_table`), ohne Tabelle die MotionDesc.

## Töne

Ereignisse mit Tonprofil und Gruppe (`CombatEvent`), gespielt in `app/combat_view.cpp` über `SoundBank::pick` mit Platz `rand() & 7` wie das Original (übernommen, `sound.md` "The fight's sounds", `0x4261D0`), leiser mit dem Abstand zum Helden (Hörweite 1.500, vermutet), Seite nach der Lage im Bild. Im Hintergrundmodus ist das Gerät stumm (`core/background.h`).

| Ereignis | Profil, Gruppe | Herkunft |
|---|---|---|
| Kreatur beginnt einen Schlag ohne Kette | Stimme, ATTACK (1) | übernommen, `0x4E52D1` |
| Schlag in Reichweite | nach Waffenklasse 0/5 503, 1/2/8 500, 3 509, 4 505, 6 504, 9/10 506, WOOSH (5) | übernommen, `0x4EA6FD` |
| Schuss des Helden oder einer Kreatur | Waffe, SHOOT (3) | übernommen, `0x4DF047` |
| Treffer mit Schaden | Waffe (Items.pak `+0x24`, Fäuste 502), HIT (1) | übernommen, `0x425EC0` |
| kein Schaden | Waffe, PARADE (2) | übernommen |
| Getroffener | Stimme, NORMALHIT (2), unter 26 % Leben CRITICALHIT (3) | übernommen, `0x532161` |
| Tod | Stimme, DEATH (7) | übernommen |
| Schritt des Helden | 102, für die Typen 1, 6, 7, 9 103; Gruppe Gras (1), in Stockwerken Holz (7) | übernommen `0x68EB90`; Bodengruppe vermutet |

Vermutet: die Stimme einer Kreatur ist Items.pak `+0x24` ihres Typs (das Original wählt sie über eine Tabelle der Exe `0x68BBD0`); die Heldenstimme ist das erste der beiden Profile der Klasse (1008 Seraphim ...), sie ruft beim Treffer in einem von drei Fällen; unbewaffnete Kreaturen schlagen mit der Faust (502), bewaffnete mit dem Profil ihrer Waffe. Schritte der Kreaturen (104 Menschen, 106 Tiere) und die Wartezeiten je Stimme fehlen. Belegt (`combat_sound_events`): in 2 s Laufen 8 Schritte mit Profil 103; im Kampf mit dem Wolf die Profile 500, 502, 503 und 1008.

## Anzeige

Schadenszahlen (übernommen, im Original gesehen, `fight.md` "A strike's resolution"): gelb, was der Held anrichtet, rot, was er nimmt, etwas rechts über dem Kopf, etwa 0,7 s voll, steigen 30 Pixel je Sekunde bei Zoom 1, nach 1,8 s fort. Gezeichnet in Schrift 3 mit schwarzer Kontur (Schrift vermutet). Lebensbalken zeigt das Original nicht.

Lebensringe am Boden (übernommen, `fight.md` "The health rings", `cCreature_render` `0x599910`; `engine/scene/health_ring.cpp`, `Combat::health_ring`): Texturen 682 (`UI_DISPLAY_GROUNDSYMBOL01`, Füllung bis zum Lebensanteil) und 683 (`02`, Rahmen), für den Helden und feindliche Kreaturen. Dauer: Held 4 s, solange er kämpft, 1 s bei einem Feind bis 350 (mit Fernwaffe 1.000); Kreatur 7 s nach einem Treffer des Helden (`0x56B610`) und mindestens 1 s unter dem Zeiger (`0x61258A`; hier nur bei Kreaturen, die der Kampf schon kennt, weil das Anlegen des Kampfzustands Zufall verbraucht). Deckkraft voll ab 0,5 s Rest, darunter `floor(512 t)`. Halbe Seite: halbe Typgröße (50 ohne eigene), wo das genau 50 ist, ein Drittel der Reichweite gegen sich selbst; beim Helden mal 3/2. Heldenfarbe `0xFF8030`; bei Kreaturen ist der Rahmen rot (die rote Zielmarke des Originals) und die Füllung nach dem Stufenverhältnis grau, grün-gelb, gelb-rot oder rot (`rules::ring_colour`). Fehlt: Zeichen für Champions und Bosse (684, 685), Alt zeigt alle Ringe.

## Schnittstelle zum Linksklick

Geteilt mit dem Paket interact, schmal gehalten: `app/world_control.cpp` fragt zuerst `InteractView` (Kreaturen mit Dialog, Objekte, Bodengegenstände). Gibt die Interaktion den Klick nicht zurück, fragt `CombatView::pick` nach einer angreifbaren Kreatur unter dem Zeiger (gezeichnete Rahmen aus `ActorScene::hits`, vorderster Fußpunkt; sonst `Combat::enemy_at`) und ruft `Combat::attack`; sonst `Combat::cancel` und die Interaktion läuft zur Zelle. Solange der Held tot ist oder zuschlägt, läuft er nicht. Die gehaltene Taste meldet `Combat::set_held`.

| Aufruf | Wer |
|---|---|
| `Combat::attackable(id)`, `enemy_at(view, x, y)`, `attack(id)`, `set_held(b)`, `cancel()` | Sitzung (Klick) |
| `Combat::take_drops()` | `Interaction::update` |
| `Combat::take_events()`, `numbers()` | Sitzung (Ton, Anzeige) |
| `Combat::pose(id)`, `hero_pose()` | `ActorScene` |
| `HeroCharacter::health/set_health/add_experience/block/inventory().gold()` | Combat (Werte des Helden) |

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
| `combat_variants_and_ticks` | Angriffsvariante je Schlag aus demselben Zufall wie die Regeln, Treffer auf dem Takt, Folgeschläge nach 52 Bildern |
| `combat_first_fight_vs_original` (`tests/test_oracle_combat.cpp`) | 1000 goblin warriors against the numbers counted in the original, "Counted fights" |
| `combat_thief_weapons`, `combat_weapon_skill` | Waffen der Diebe: Hände, Schaden und A aus der Waffe, Angriffsplatz; Fertigkeit zur Waffe |
| `combat_hero_death` | Tod, Goldverlust, Liegen, Gegner lässt ab, Rückkehr an die Startzelle |
| `waypoint_resurrection` | ein Skript versetzt den Heimatpunkt, er bleibt im Spielstand, dort steht die Heldin wieder auf |
| `combat_regeneration` | RegNoEnemy und RegEnemyNear |
| `combat_sound_events` | Schritte, Kampfgeräusche mit Profilen |

## Bilder

Unter `docs/images/`, aufgenommen mit dem Testskript im Hintergrundmodus über Direct3D 9 in 1920 x 1080 (`sacred.exe -class 1 -no-intro -script ...`), BMP mit ffmpeg nach PNG:

| Bild | Zu sehen |
|---|---|
| `combat-wolves.jpg` | drei Wölfe kommen auf die Seraphim zu |
| `combat-fight.jpg` | die Seraphim kämpft mit den Wölfen, Schadenszahlen gelb (ihre Treffer) und rot (Bisse) |
| `combat-loot.jpg` | Leiche am Ende der Todesbewegung, ihr Gold mit Namensschild (Paket interact) |
| `combat-levelup.jpg` | nach drei Wölfen und acht Goblinkriegern Stufe 2 im Statistikfenster (Leben 102 von 137), ein magischer Zweihänder als Beute am Boden |

## Vermutet

- Stufe 1 ohne Spawnwerte.
- Trefferbewegung ersetzt statt überlagert.
- Stimme aus Items.pak `+0x24`, Heldenstimme, Bodengruppe der Schritte, Hörweite.
- Ort der Beute ±R(5, 25).

## Offene Punkte

- Seelenfunken, Blutlache, Musik beim Tod; Champion- und Boss-Zeichen der Lebensringe, Alt für alle Ringe.
- Abwehr (Platz 53 + c, Parade der NPCs in einem von vier Fällen), Dauerschleifen der Zauber (Feuerspirale, Fegefeuer, Verlorene Seelen), die Lücken unter "Kampfkünste im Spiel".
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
- `app/world_control.cpp`: Klick auf Gegner nach der Interaktion, gehaltene Taste, Kampfkunst. `app/game_shell.cpp`: Töne, Schadenszahlen, Bewegungsabfrage nach dem Laden, Skriptbefehle.
- `progress/features.txt`: "Creature AI and attacks", "Combat in the game", "Sounds in the game (steps, combat)".
- `README.md`: Stand, Bilder.

Neue Dateien: `engine/game/combat.*`, `app/combat_view.*`, `tests/test_combat.cpp`, diese Datei, Bilder `docs/images/combat-*.jpg`. Keine neue Bibliothek, keine Windows-API über XP SP3 hinaus.

Für den Integrations-Agenten: `docs/xp-build.md` Tabelle "Aufbau" bei `engine/game/` den Kampf nennen, Testliste um `test_combat`, Stand Meilenstein 7 und 8 (erster Gegner besiegt, Gegner greifen an).
