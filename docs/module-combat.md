# Paket combat: Kampf im Spiel

Stand 05.12.2026, GOG 2.28. Der Held greift per Linksklick eine feindliche Kreatur oder ein Wildtier an, läuft hin und schlägt mit der Bewegung seiner Waffe zu; der Treffer fällt am Trefferzeitpunkt der Bewegung und wird mit `rules::resolve_strike` gerechnet. Feindliche Kreaturen bemerken den Helden, kommen heran und schlagen zurück, getroffene Figuren spielen ihre Trefferbewegung, Tote ihre Todesbewegung, die Leiche bleibt 20 s. Erfahrung und Stufenaufstieg laufen über `game::HeroCharacter` (Paket hud), Beute fällt über `rules::roll_drops` an die Leiche und wird vom Paket interact als Bodengegenstand abgelegt. Stirbt der Held, verliert er Gold und steht nach 5 s an seinem Heimatpunkt wieder auf. Leben regeneriert nach den Regeln, Töne laufen über die Tonprofile, Schadenszahlen steigen über den Köpfen auf.

"Übernommen" heißt: aus OpenSacred `docs/re/*.md` (dort am Code der GOG-Exe 2.28 gelesen oder im laufenden Original gemessen), hier nicht selbst in Ghidra geprüft, kein Code übernommen. "Belegt" heißt: an den Spieldaten oder im Programm nachgeprüft (`tests/test_combat.cpp`, Fall in Klammern). "Vermutet" heißt: eigene Festlegung. Die Formeln selbst (Treffer, Schaden, Erfahrung, Beute, Regeneration) stehen mit Herkunft in `docs/module-rules.md`; dieses Paket ruft sie nur. Bauweise nach dem eigenen Projekt re-silver (`engine/game/combat*`, `docs/module-kampf.md`).

## Dateien

| Ort | Inhalt |
|---|---|
| `engine/game/combat.h/.cpp` | `game::Combat`: Ablauf für Held und Kreaturen, Wecken, Herankommen, Schlag, Treffer, Tod, Leichen, Flucht, Erfahrung, Beute (`LootDrop`), Regeneration, Tod und Rückkehr des Helden, Ereignisse für Töne (`CombatEvent`), Schadenszahlen (`DamageNumber`), Posen für die Darstellung (`FightPose`) |
| `engine/scene/actor_models.h/.cpp` | erweitert: Kampfbewegungen je Modell (`fight_motion`, `fight_slot`), Dauer und Zeitpunkte (`fight_timing`) aus Granny-Datei und MOTIONS.PAK, `fight_motion_lookup` für `Combat::set_motion_lookup` |
| `engine/scene/actor_scene.cpp` | erweitert: Held und Kreaturen spielen die Kampfpose statt Stehen, Gehen, Laufen |
| `app/combat_view.h/.cpp` | `CombatView`: Klick auf einen Gegner, Töne der Ereignisse, Schadenszahlen |
| `tests/test_combat.cpp` | 8 Fälle, 49 Prüfungen (7 mit Spieldaten) |

`engine/game` bleibt ohne Windows-Header; der ganze Kampf läuft im Test ohne Fenster mit festem Zufallsstart.

## Ablauf

Takte (übernommen, `docs/re/ai.md` "The world's tick", "Dormant and awake"): Entscheidungen der Kreaturen und die Regeneration auf dem Takt der Welt alle 0,1 s, Bewegungen und Schläge in jedem Bild, der Held sieht sich alle 0,3 s um (`0x547070`). `Combat::update` läuft in `GameSession::update` nach der Kreaturen-KI.

### Der Held greift an

- Linksklick (übernommen, `fight.md` "The hero's attack", `0x6172C0`): auf eine lebende feindliche Kreatur ohne Dialog greift der Held an. Ein Klick gibt einen Schlag, gehalten schlägt er weiter; ein Klick während eines Schlags wartet ihn ab. Ein Klick auf den Boden gibt den Angriff auf und läuft.
- Angreifbar sind feindliche Kreaturen (Feindmarke 08 oder Bit 0 des Flagworts) und Wildtiere (Flag 0x40 oder 0x80) mit Creature.pak-Satz. Wildtiere als Ziel sind vermutet (Hasen lassen sich im Original töten, die Regel dafür ist nicht gelesen); Nutztiere, Bürger und NPCs nicht.
- Herankommen: der Held läuft auf dem Weg der Wegsuche bis in das Band R + 45 (übernommen, "The hero's attack"), neu berechnet alle 0,3 s, solange das Ziel sich bewegt.
- Reichweite R (übernommen, `fight.md`, `0x4DBC60`): ganzzahliges Mittel der Größen beider Typen, 130 ohne eigene Größe, Seraphim 100, Gladiator 120, Dunkelelfe 80 (110 mit Waffe), große Kreaturen bis 480; die Liste der Quelle steht als Daten in `Combat::type_size` (belegt `combat_reach_sizes`: Seraphim gegen Wolf R = 115).
- Schlag: Bewegung des Angriffsplatzes 79 + 5c der Waffenklasse c (Waffenart der Waffe in der rechten, sonst linken Hand, Weapon.pak `+0x1E`, 14 zählt als 12; fehlt der Platz: 89, 84, 79; übernommen `motions.md`, `0x5467A0`, `0x4118B0`). Tempo der Bewegung Angriffstempo / 100 · Kette 1,0 · GameSpeed · Eigenfaktor (`rules::attack_clip_rate`, `0x584FE0`, `0x4E5229`).
- Trefferzeitpunkt (übernommen, `fight.md` "Melee", `0x4EA1F0`): Anteil der Bewegung aus MotionDesc `+0xA0`, 0 heißt 0,5; ein zweiter Treffer bei `+0xA4`, wenn gesetzt, nur für die Klasse der Helden. Die Probe der Reichweite: Ziel innerhalb 3 R (am Helden 1,5 R; Grundlage R ist in der Quelle Hypothese).
- Kette: ein gehaltener Angriff beginnt den nächsten Schlag 0,2 / (Tempo / 100) s vor dem Ende des laufenden (übernommen). Belegt (`combat_hero_kills`): die Seraphim mit Tempo 154 schlägt alle 0,91 s (im Original gesehen 0,78 bis 0,92 s).
- Belegt (`combat_hero_kills`): der Wolf (Stufe 1, 37 Leben) stirbt nach so vielen Schlägen, wie `rules::resolve_strike` mit dem gleichen Zufall und den gleichen Kampfwerten ergibt (hier 2).

Abweichung (vermutet): der Treffer fällt im Bild, in dem der Anteil erreicht ist; das Original markiert ihn am ersten Takt der Welt danach (bis 0,1 s später).

### Kreaturen kämpfen

- Wecken (übernommen, `ai.md` "Dormant and awake", `fight.md` "Who fights"): beim Umsehen des Helden alle 0,3 s jede feindliche Kreatur bis 800 Einheiten (400, solange der Held läuft), wach bis 1.500 entlang x und 1.000 entlang y, die den Kampftest besteht (`rules::creature_engages`, `0x542B20`; Bosse und Champions immer) und den Helden in gerader Linie sieht (`0x4FCC80`). Belegt (`combat_creature_attacks`): ein Wolf in 6 Zellen bemerkt die stehende Heldin nach 0,30 s.
- Während des Kampfs ruhen die Entscheidungen der Kreaturen-KI (`Creature::fighting`); der Kampf befiehlt die Wege über `CreatureBrain::order_walk`. Tiere und neutrale Kreaturen bleiben bei der KI aus `actor_ai` (belegt: ein Hase ohne Kampfzustand flieht wie bisher).
- Herankommen (übernommen, `fight.md` "Places", "Melee: the AI's state 4"): Ziel ist der Ort des Helden, neu, wenn er sich weiter als 20 bewegt hat; Lauf in 7 von 11 Fällen, sonst Gang; Schlag, sobald der Held im Band R + 15 steht. Belegt: der Wolf steht beim Beißen 117 vom Helden bei R = 115.
- Schlag: Angriffsplatz der Waffenklasse 0 (Kreaturen ohne gezeichnete Waffe), Tempo nach `rules::attack_clip_rate` mit dem Angriffstempo des Kampfblocks (140), ein Treffer je Schlag am ersten Zeitpunkt (übernommen: "The second hit is the heroes' class's alone"). Treffer auf den Helden mit `rules::resolve_strike` (Schwierigkeit, Schadensgrenze an Spielern), danach Niederschlag (`rules::knockdown`).
- Kette (übernommen): steht der Held näher als R + 30 und sieht ihn die Kreatur, schlägt sie in einem von vier Fällen sofort wieder; die Quelle nennt das für eine Liste "gezeichneter" Typen, alle anderen ketten immer (hier für alle in einem von vier Fällen, vermutet). Belegt: der erste Biss des Wolfs nach 0,92 s, fünf Bisse in drei Sekunden.
- Flucht (übernommen, `fight.md`, `ai.md`): bei höchstens einem Drittel des Lebens, Held näher als 199, kein Boss, einmal je Kampf, in einem von acht Takten, solange der Held nicht zuschlägt: 700 Einheiten weg im Lauf.
- Aufgeben: Held weiter als 2.000 oder Kreatur weiter als 5.000 von zu Hause (übernommen, Leine `0x4E4023`; die Bedingungen bei 2.500 und voller Gesundheit sind nicht nachgebaut), dann geht sie nach Hause und wird wieder Teil der KI.
- Stufe einer Kreatur: beim ersten Kampfkontakt nach den Spawnwerten ihres Sektors (`rules::spawn_level`), ohne Spawnwerte 1 (vermutet); Champion mit `rules::roll_champion` bei feindlichen. Kampfblock `rules::compute_creature_block`.

### Treffer, Tod und Leichen

- Treffer: der Getroffene spielt Platz 175 mit Tempo 3,0, solange er nicht selbst zuschlägt (übernommen, "The struck creature's hit clip"). Das Original legt die Bewegung mit Gewicht 0,25 (am Helden 0,1) über die laufende; hier ersetzt sie sie (vermutet, es gibt noch keinen Mischer).
- Tod (übernommen, "The bodies' end"): Platz 174 bei `rand() % 100 + 1 >= 20`, sonst 173; 228 in fünf von sechs Würfen, wenn das Modell sie hat. Die Todesbewegung wird kurz vor ihrem Ende gehalten (es gibt keinen Platz "liegt tot").
- Leiche: verschwindet 20 s nach dem Tod (DETAILLEVEL 2; bei 1 nach 5 s, bei 0 nach 2 s; übernommen). Belegt (`combat_hero_kills`): nach 4 s liegt die Leiche, nach 21 s ist sie fort. Seelenfunken (Objekt 780) und Blutlache (907) fehlen.

### Erfahrung, Stufen, Beute

- Erfahrung je Tötung `rules::kill_experience` (Stufe der Kreatur auf Bronze-Maßstab, Boss, Champion, Schwierigkeit), gutgeschrieben über `HeroCharacter::add_experience`; über einer Stufengrenze rechnet `HeroCharacter` Stufe, Punkte und Werte neu und füllt das Leben (übernommen `0x564D60`, `0x57E160`). Belegt (`combat_experience_loot`): Goblinkrieger Stufe 2 gibt 45 Erfahrung wie die Regel; knapp unter 300 bringt die nächste Tötung Stufe 2, Höchstleben 119 → 137, Leben voll, ein Attributpunkt, ein Fertigkeitspunkt.
- Beute `rules::roll_drops` beim Tod (Spielertötung). `Combat` legt jeden Gegenstand mit dem Ort der Leiche in `drops()`; `Interaction::update` holt sie mit `take_drops()` ab und legt sie mit `Interaction::drop_loot` als Bodengegenstände (Objekt der Population mit Modell des Typs und `interact::GroundItem`) ab, aufheben wie jeden Bodengegenstand. Belegt: nach fünf Tötungen drei Beutestücke, alle drei als Bodengegenstand bei ihrer Leiche.
- Ort (übernommen, `items.md` "On the ground"): im Original landet die Beute durch einen Fehler etwa eine Einheit neben der Leiche; hier je Achse ±R(5, 25) um die Leiche, damit mehrere Teile einzeln anklickbar bleiben (vermutet). Flugbahn, Drall und der Goldmaßstab 0,33 fehlen.

### Regeneration

`rules::RegenAccumulator` je Takt der Welt (übernommen, `fight.md` "Health", `0x562730`): Wert 2 a3 mal Faktor der Fertigkeit 10 (Kurve HP_VW wie beim Leben, vermutet); der Held mit RegInFight, solange ein Feind bis 350 steht oder er in den letzten 2 s geschlagen hat oder getroffen wurde, RegEnemyNear mit einem wachen Feind bis 1.000, sonst RegNoEnemy; Kreaturen immer RegInFight. Belegt (`combat_regeneration`): ohne Feind 60 → 73 Leben in 10 s (Wert 44, 1,38 je Sekunde), mit einem Feind in 16 Zellen 60 → 65.

Sacred hat kein Mana; die zweite Regeneration des Originals ist die der Kampfkünste (`rules::tick_arts`), sie gehört zum Paket der Kampfkünste. Den Heiltrank auf der Leertaste trinkt das Paket hud (`Hud::drink` über `HeroCharacter::set_health`). Hinweis für hud: das Original nimmt den Trank mit der kleinsten Schwelle über dem fehlenden Leben in Prozent (übernommen, `inventory.md` §7, `0x618090`).

### Tod und Rückkehr des Helden

Übernommen (`fight.md` "The hero's death", "Health"): Leben 0 spielt die Todesbewegung, der Held liegt 5 s (gesehen 4,8 s) und steht dann an seinem Heimatpunkt (`+0x2B9..+0x2C5`) mit vollem Leben auf; Stufe, Erfahrung und Gegenstände bleiben, Gold verliert er 1/20 (Bronze) bis 1/2 (Niob) (`0x53E4A8`, `rules::death_gold_toll`). Kreaturen lassen ab. Ohne Auferstehungssteine ist der Heimatpunkt die Startzelle (vermutet, bis die Steine gebaut sind). Belegt (`combat_hero_death`): ein Goblinkrieger auf Stufe 40 tötet die Heldin nach 5,1 s, Gold 5.000 → 4.750, nach 4 s liegt sie noch, nach 5 s steht sie an der Startzelle (3236, 2511, 1) mit vollem Leben. Musik `MUSIC_DEATH` und Stimme `ENEMYKILLME` fehlen.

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

Vermutet: die Stimme einer Kreatur ist Items.pak `+0x24` ihres Typs (das Original wählt sie über eine Tabelle der Exe `0x68BBD0`); die Heldenstimme ist das erste der beiden Profile der Klasse (1008 Seraphim ...), sie ruft beim Treffer in einem von drei Fällen; die Waffe der Kreaturen ist die Faust (502). Schritte der Kreaturen (104 Menschen, 106 Tiere) und die Wartezeiten je Stimme fehlen. Belegt (`combat_sound_events`): in 2 s Laufen 8 Schritte mit Profil 103; im Kampf mit dem Wolf die Profile 500, 502, 503 und 1008.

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

## Testskript

Neu (nur für Tests und Bilder): `attack [R]` greift die nächste angreifbare Kreatur bis R Einheiten an, bis sie tot ist; `spawn TYP CX CY [N]` setzt N feindliche Kreaturen um die Zelle.

## Tests (`tests/test_combat.cpp`)

| Fall | Prüft |
|---|---|
| `combat_reach_sizes` | Größen und Reichweite (ohne Spieldaten) |
| `combat_motions` | MOTIONS.PAK Satz = Bewegung, MotionDesc leer, Angriffsplatz und Zeitpunkte der Seraphim und des Wolfs |
| `combat_hero_kills` | Werte über HeroCharacter, Wolf stirbt nach den Schlägen der Regeln, Schlagabstand, Leiche liegt und verschwindet, Ereignisse, Hase |
| `combat_creature_attacks` | Wolf bemerkt, kommt heran, beißt, Band R + 15, Heldin tötet ihn, Hase bleibt bei der Tier-KI |
| `combat_experience_loot` | Erfahrung nach der Regel, Stufenaufstieg, Beute als Bodengegenstände der Interaktion |
| `combat_hero_death` | Tod, Goldverlust, Liegen, Gegner lässt ab, Rückkehr an die Startzelle |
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

- Wildtiere als Ziel; Stufe 1 ohne Spawnwerte; Kette aller Kreaturen in einem von vier Fällen.
- Trefferbewegung ersetzt statt überlagert; Treffer im Bild statt am nächsten Takt.
- Stimme aus Items.pak `+0x24`, Heldenstimme, Faust als Waffe der Kreaturen, Bodengruppe der Schritte, Hörweite.
- Ort der Beute ±R(5, 25); Heimatpunkt = Startzelle.

## Offene Punkte

- Lebensringe am Boden, Seelenfunken, Blutlache, Musik beim Tod.
- Abwehr (Platz 53 + c, Parade der NPCs in einem von vier Fällen), Fernkampf, Kampfkünste im Kampf, Zauber.
- Waffen der Kreaturen aus ihrer Ausrüstung (Schaden, Klasse der Bewegung, Tonprofil); Tabelle der Stimmen `0x68BBD0`; Wartezeiten der Stimmen.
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
