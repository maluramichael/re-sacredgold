# game: Licht, Wetter, Partikel, Wirkungen

Teil von [module-game.md](../module-game.md).

## Tag und Nacht

Die Welt folgt der Spieluhr (`game/clock.h`, dieselbe Zeit wie die Scheibe der Leiste). `world_light` gibt je Uhrzeit eine Farbe, die Sitzung multipliziert damit einmal das fertige Weltbild (`app/game_shell.cpp`, nach `WorldScene::render`, `BlendMode::Multiply` in beiden Renderern). Boden, Sprites, Schatten und Modelle liegen darunter; Namen, Schadenszahlen, Gesprächszeichen, Torovale, Oberfläche und Menüs kommen später und bleiben hell. Am Tag ist die Farbe weiß, dann entfällt der Durchgang. Der Spielzustand und der Zufall bleiben unberührt.

Selbst gelesen (GOG 2.28):

- Der Aufbau des Zeichners schreibt vier Minuten des Tages: 200 (03:20), 320 (05:20), 1220 (20:20), 1340 (22:20) (`0x417F21` bis `0x417F3C`).
- Stufe der Nacht N zur Minute t (`0x41C2D0`): 255 vor 200 und nach 1340; (320 − t) · 2,125 von 200 bis 320; (t − 1220) · 2,125 von 1220 bis 1340; sonst 0, und nur dann ist das Nachtbit (`0x20`) aus. 2,125 steht bei `0x8909AC`, `0x84A1F4` schneidet ab.
- Nachtrampe über die Lichtstufe 0 bis 255 (`0x418884` bis `0x41894D`, Tabellen `+0xFE18`, `+0x10218`, `+0x10618`): Rot und Grün 64 + 64 d + Stufe · 0,25, Blau 64 + 64 d + Stufe · 0,33333334, abgeschnitten. d ist `NIGHT_DARKNESS` aus `Settings.cfg` mal 0,01 (`0x81D7A0`, Faktor `0x890CB0`); ein Wert außerhalb von 0 bis 1 gilt als 0.
- Farbe eines Punkts (`0x41B510`): ohne Nachtbit weiß. Sonst beginnt die Lichtstufe bei 32 (`0x41B7BE`), Lichtquellen in Reichweite heben sie; auf jeden Kanal der Rampe kommt 255 − N, höchstens 255 (`0x41B8FA` bis `0x41B981`).
- Die Verliesfarbe ist ein Grau 64 + 0,75 · Stufe ohne d (`0x41890C` rechnet mit der Stufe, die nach dem `_ftol` bei `0x418907` oben auf dem x87-Stapel liegt). Nicht gebaut.

Daraus mit `NIGHT_DARKNESS` 50 (Wert der `Settings.cfg` der GOG-Installation): fern jeder Lichtquelle ist die Nacht (104, 104, 106), die hellste Rampe (159, 159, 181). OpenSacred `docs/re/daynight.md` nennt 107 und 160; die Exe schneidet ab. Übernommen von dort: eine neue Uhr zeigt 08:00 und läuft mit 24 Spielsekunden je Sekunde.

Sichtbar wird die Dämmerung erst ab N 105, weil darunter alle Kanäle bei 255 sättigen: abends ab 21:10, morgens bis 04:31 (`game_daylight`).

Eigene Festlegungen:

- Ein Durchgang über das Bild statt einer Farbe je Ecke. Für deckend und per Alpha gemischt Gezeichnetes ist das bis auf Rundung dasselbe. Die Exe rechnet bei beleuchteten Modellen die Farbe vor dem Begrenzen ins Licht (übernommen, OpenSacred "The models' light"), helle Modellteile können bei uns deshalb etwas dunkler sein.
- `NIGHT_DARKNESS` fest 50, die `Settings.cfg` wird dafür nicht gelesen.
- `-daytime HH:MM` lässt die neue Uhr für die Darstellung bei dieser Zeit beginnen (Leiste und Weltfarbe), Spielzeit und Zeitgeber bleiben. Für Bilder.

Offen: Lichtquellen (Laternen, Feuer, Zauber und das Licht des Helden, das im Original bei Nacht den Umkreis aufhellt, `0x54A7B0` laut OpenSacred), ihre Leuchtscheiben, Verliese (gebaut, "Lichtquellen und Verliesdunkel"), Wetter (gebaut, "Wetter"), die Gegenstandseffekte 850 und 851 auf den Gang der Uhr, das Verblassen der Schatten der Statics mit 255 − N (`module-world.md`, nicht selbst gelesen; bei uns werden sie nur mit der Welt dunkler).

## Lichtquellen und Verliesdunkel

Code: `engine/scene/lighting.h`, Tests `game_lights` und `game_dungeon_light` (#3713). Der Durchgang aus "Tag und Nacht" ist seitdem ein Gitter (24 Weltpixel) aus Dreiecken, deren Eckfarben das Licht an der Stelle tragen, weiter multiplizierend über dem fertigen Weltbild, in beiden Renderern.

Selbst gelesen (GOG 2.28):

- Farbe eines Punkts (`0x41B510`): im Verlies (`+0x9E0C`) zu jeder Uhrzeit, sonst mit Nachtbit. Die Lichtstufe beginnt bei 32 (`0x41B5E7`, `0x41B7BE`), jede Quelle, deren y höchstens ihren Radius entfernt ist, gibt Radius minus Abstand dazu, höchstens 223, die Summe endet bei 255 (`0x41D860`, `0x41B627` bis `0x41B69E`).
- Verliesrampe (`0x41890C` bis `0x418939`, Tabellen `+0x10A18` bis `+0x11218`): grau, Stufe · 0,75 + 64, also 88 fern jeder Quelle und weiß im vollen Licht. OpenSacred `docs/re/daynight.md` nennt (Blaurampe) · 0,75 + 64; das passt nicht zum x87-Stapel an dieser Stelle (multipliziert wird die Stufe, nicht der gerundete Blauwert).

Aus OpenSacred `docs/re/daynight.md` übernommen (dort am Code gelesen):

- Quellen der Welt: Statics der Zeichenlisten, deren Typ das Flag `0x20000` hat, an ihrer Lage mit dem Radius aus `Items.pak +0x32` (`0x41B170`), nur Radien über 10. Die Radien 220, 300, 450 und 600 der vier `SimpleLight`-Typen sind an den Daten geprüft.
- Licht des Helden (`0x54A7B0`): im Verlies 200, mit Fackel (Typen `0x1600`, `0x1601`) 300; draußen nachts 1000 − N · 700 / 255, doppelt für Waldelfe und Vampirin bei Nacht, mit Fackel halb mehr.
- Verlies ist der Sektor des Helden mit einem Anhangeintrag der Art 4 (`0x622E20`, `Sector::dungeon`).

Eigene Festlegungen (Annahmen):

- Der Abstand wird in Weltpixeln gemessen (Bildschirmpixel bei Zoom 1), mit `sqrt` statt der schnellen Kehrwurzel des Originals.
- Das Original gibt die Farbe den Ecken seiner Weltflächen mit; hier liegt sie als Gitter über dem Bild.
- Das Licht des Helden sitzt an seinem Fußpunkt auf Standhöhe. Als Fackel zählt jeder getragene Gegenstand der beiden Typen, auch im nicht gewählten Waffensatz.

Offen: Scheine über den Lampen (`PARTICLE_GLOW01`), Licht der Feuer aus den Skripten (Partikelobjekte 884 bis 886) und der Zauber, Licht der Begleiter und anderer Spieler, Gegenstandseffekt 865.

## Wetter

Code: `engine/game/weather.h` (Regeln, ohne Fenster), `engine/scene/weather_view.h` (Zeichnen), `engine/world/sectors.h` (`WeatherEntry`). Tests `game_weather_wind`, `game_weather_rules`, `game_weather_script`, `game_weather_sectors`, `game_weather_draw` (#3713). Bilder: `SACRED_TEST_SHOTS=<ordner> sacred_test <spiel> game_weather_draw`.

An den Daten belegt und in der Exe gelesen (GOG 2.28; die Adressen der Wetterfunktionen, `0x625290` und `0x41A4F0`, stammen aus OpenSacred und sind nicht nachgeprüft):

- Anhang des Sektors (`+0x17C` des Sektors nach OpenSacred, die letzten 256 Byte des entpackten Blocks, an den Daten belegt): `+4` Maske der belegten Einträge, ab `+5` vier Einträge zu 28 Byte: `u16` Art (0 Regen, 1 Nebel, 2 Schnee, 4 Verlies, 5 Schmetterlinge), vier `u32` in Sekunden bei `+2` (kürzeste und längste Zeit aus, kürzeste und längste Zeit an), `u8` kleinste und größte Stärke bei `+18` und `+19`. An allen 6.050 Sektoren gezählt (`game_weather_sectors`): 307 Regen, 1.031 Nebel, 46 Schnee, 2.428 Verlies, 37 Schmetterlinge, 10 der Art 3 (nicht gelesen); fast alle Regen, Nebel und Schnee mit 480 bis 600 s aus, 480 bis 600 s an, Stärke 20 bis 40. Der Startsektor 50,39 hat Nebel, 51,43 und 52,43 Regen, 51,19 Nebel und den einen raschen Schnee (5 bis 15 s, 10 bis 30 s, Stärke 15 bis 25).
- Die Zahlen 1,0 und 1000,0 (`0x89066C`, `0x890B54`, in der Exe gelesen; OpenSacred nennt sie für die Zeiten) und die Zahlen 0,2734375 (`0x890940`) und 0,5078125 (`0x890944`). Dass die zweite Rot und Grün des Nebels bei Nacht ist (`255 - 0,5078125 N`) und die erste Blau (`255 - 0,2734375 N`), N die Stufe der Nacht, steht bei OpenSacred (dort 0,508 und 0,273), die Verwendung ist nicht nachgeprüft.
- Die Texturen (aus `texture.pak`, selbst entpackt): `WEATHER_FOG01` 64 x 64 weiß mit Alpha 85 bis 255 (Mittel 178), `PARTICLE_SPARK03` 32 x 32 mit Alpha gleich Rot (Mittel 4,7 von 255, Spitze 238), `PARTICLE_SPARK02` 32 x 32 und `PARTICLE_SPARK06` 64 x 64 deckend, `PARTICLE_SMOKE04` 128 x 128 weiß mit Alpha bis 153.

Aus OpenSacred `docs/re/weather.md` übernommen (dort am Code gelesen, hier nicht nachgeprüft):

- Ein Zeitgeber je Art, geteilt von allen Sektoren, in echter Zeit; er beginnt, wenn der erste Sektor der Art zum ersten Mal gezeigt wird, mit einer Zeit aus. Läuft er bei ausgeschalteter Art ab, beginnt sie mit der Stärke `kleinste + b % (größte - kleinste + 1)` und er nimmt eine Zeit an; läuft er bei eingeschalteter ab, endet sie. Zeit = kürzeste + (längste - kürzeste) / b.
- Beim Wechsel des Sektors, den die Kamera zeigt, setzt Ereignis 1 alle Wunschwerte auf 0: das Wetter blendet aus und kommt erst wieder, wenn ein Zeitgeber des neuen Sektors abläuft.
- Wunschwerte: Regen 30 Tropfen, Schnee 30 Flocken (höchstens 3.000), Nebel Alpha 2 je Stärke. Die Stufen laufen etwa 3 Schritte je Sekunde (Regen 10 Tropfen, Schnee 20 Flocken, Nebel 1 Alpha je Schritt).
- Wind der Uhrzeit (`0x41A4F0`): `(cos θ, sin θ) · k`, `θ = 0,0043641417 m`, `k = 2 |m / 1439 - 0,5| + 0,2`; Regen und Schnee nehmen `k cos θ`.
- Regen: Striche ohne Textur, jedes Bild jeder Tropfen neu an einer zufälligen Stelle, 5 bis 20 Pixel lang, Alpha 0 oben und 255 unten, nach Alpha gemischt, unter der Oberfläche; Ton: Schleife der Probe 205 mit der Lautstärke Tropfen / 3.000 (auch im Verlies, wo nichts gezeichnet wird). Schnee: `PARTICLE_SPARK03`, Vierecke der Größe 2 bis 10, fallen mit 10 · Größe Pixel je Sekunde, schwanken mit `cos(0,1 y) · dt · Größe · 5`, treiben je Bild um `k cos θ`; additiv (`ONE`, `ONE`). Nebel: `WEATHER_FOG01` in zwei Schichten, mit der Kamera und mit (0,045, 0,028) und (0,079, 0,061) je Sekunde bewegt, nach Alpha gemischt; nichts davon im Verlies.

Eigene Festlegungen (Annahmen, wo nichts gelesen ist):

- Zufall des Wetters: eigener Erzeuger (`rules::Random`), der den Zufall des Spiels nicht berührt, statt der Tabelle bei `0x95FA84`; Wurf 1 bis 255, ein Wurf 0 (im Original eine unendliche Zeit) gibt es nicht. Der Schnee hat einen eigenen Schalter "an" statt des Flags des Regens (`docs/abweichungen.md`).
- Reihenfolge im Bild (`app/game_shell.cpp`): Welt, Regen, Schnee, Rauch der Skripte, Licht von Nacht und Verlies, Funken der Skripte, Nebel, Oberfläche. Regen und Schnee werden damit vom Licht an ihrer Stelle gefärbt (nachts dunkel, hell an Lampen), der Nebel hat seine eigene Nachtfarbe und liegt über dem Schnee.
- Sektor des Wetters: folgt die Kamera dem Helden, sein Sektor, sonst der Punkt der freien oder geführten Kamera (`SetFocus`, `cam`) auf Höhe 0, der um die Höhe der Kamera über dem Boden verschoben ist (eigene Festlegung).
- Größen für ein Bild von 768 Zeilen, sie wachsen mit der Bildhöhe. Die Tropfen sind Vierecke von einem Pixel Breite; die Neigung (Kopf links vom Fuß bei negativem `k cos θ`, also mittags nach links, um Mitternacht stark nach rechts) ist geraten. Flocken fallen zweimal durch das Bild (zweimal die Höhe, `0x3FF`-Wickeln des Originals), dann entstehen sie neu an einer zufälligen Stelle.
- Nebel: Kachelgröße 1.024 und 768 Pixel (bei 768 Zeilen), Mitführung der Kamera zu 0,5 und 0,75 und das Kacheln mit Vierecken statt einer Textur mit Wiederholung sind geschätzt. Die Textur steht nicht in einer Seite mit Wiederholung, darum Kacheln.
- `SPARK03` hat Alpha gleich Rot, das Original addiert ohne Alpha. Die Flocken laden eine eigene Kopie der Textur mit Alpha 255 (`TexturePages::upload` unter dem Schlüssel `0xFFFF0003`), damit `BlendMode::Additive` dasselbe rechnet.
- Der Ton des Regens läuft über `Soundtrack::loop_sound` (Probe 205, Lautstärke Tropfen / 3.000 mal 0,8), ein Neuanlauf nach dem Ende der Probe.
- Fest eingestellt: `-weather rain|fog|snow|none` mit `:Stärke` (Vorgabe 60), als Entwickler-Schalter über `-set -weather=<value>` oder per `tools/try.py`, und der Skriptbefehl `weather ART [N]` (`engine/flow/script.h`). Festes Wetter steht sofort und hält über Sektorwechsel.

Offen: Gewitter (Regen über 75, Blitz und Donner 200 bis 204, kein Eintrag der Daten erreicht es), Schmetterlinge (Art 5, Typ 873), Krähen und Fledermäuse über der Kamera, Wetter im Mehrspieler (Ereignis über das Netz), Stufe `DETAILLEVEL` 0 (kein Wetter), Geräusche des Gewitters, Vergleich mit dem laufenden Original (Neigung, Kachelgrößen des Nebels), Ereignis 5 des Satzes 39 (Schnee beim Anlegen).

## Quake and jolt of the screen

Code: `engine/game/screen_shake.h` (one for the session, `GameSession::shake()`), `engine/game/heavy_steps.h`; the shell moves the camera by it. Tests `screen_shake_*`. All values below were read in the original's code (SAC-6337).

The original sends both as events of the weather (`0x419A70`, the kind at `+8`, the value at `+0xC`, at most 100). A third of the value is the amplitude in pixels.

| | Quake (kind 7) | Jolt (kind 12) |
|---|---|---|
| Falls by | 10 pixels a second (`0x41ABA6`) | 40 pixels a second (`0x41AC1A`) |
| Moves the camera's point (`0x419115` to `0x4191A8`) | x and y each by a new random number within the amplitude, every frame, cut to whole pixels | y by the amplitude itself, in place of the quake's y |
| Sound | the rumble 209, at most once every 0.1 to 0.35 s (`0x697220`) | none |

A new event replaces the running amplitude, also a stronger one. When the camera shows another sector the quake ends (`0x6252FA`). With `SCREEN_QUAKE` off (`0x81DDE0`, asked at `0x419CD1` and `0x419D42`) the event is dropped with its sound; here `screen_quake` in `sacred.ini`, on by default.

| Sender | Value | Address |
|---|---|---|
| Gladiator's jump 1003, landing | quake 45 | `0x500770` |
| Vampiress's claw jump 1032, landing | quake 45 | `0x512E3F` |
| Daemon's 1091, landing, then its blast, which replaces it at once | quake 45, then 30 | `0x519EF0`, `0x7C17E7` |
| Daemon's poison ring 1101, start | quake 30 | `0x7AF5A7` |
| Meteor 26, each at its impact (heroes and creatures) | quake 30 | `0x786866` |
| Mortar 1086, impact | quake 24 | `0x7B70CA` |
| Bomb trap 1049, landing of the ball (heroes and creatures) | quake 21 | `0x79E870` |
| Dwarf's mine 56, when it goes off, also after its 30 s, with the sound 2111 | quake 21 | `0x7BAE7E` |
| The forge's air element, from 2 s after it has gone until the beam | quake floor(6(t - 2)) at every run | `0x7A763D` |
| Step of the big demon, type 53 | jolt 18 | `0x6395D0` |
| Fire spell 50 of the big demons, at its act | jolt 18 | `0x527716` |

Not sent here: the hit sparks 1003 of the Seraphim (30, `0x7904F8`), which no art of a hero reaches, and the console's `setquake` (`0x614DAA`).

Steps: the original asks for a step at the moments the motion names for its feet (`0x5941A0`, `MotionDesc +0x80`), here `MotionTiming::feet` of the walking and running motion.

Assumptions: only what happens on the hero's floor shakes, and steps only from his sector and the eight about it (no test of the distance was found in the original); the arts of other players in a network game do not shake.

## Partikel

Code: `engine/scene/particles.h`, Auftrag `ParticleRequest` in `engine/game/script_scene.h`, Befehl in `engine/game/script_ops_actors.cpp`. Tests `game_particles_systems`, `game_particles_draw`, `script_partikel`, `script_partikel_world` (#3713).

Selbst gelesen (`0x4A8BB0`, `0x4A9440` bis `0x4A9645`): der Befehl liest den ersten Namen, den zweiten und fünf Zahlen mit den Vorgaben -1, -1, -1, 0, 0 (Zelle x, Zelle y, Farbe, Variante, Stockwerk). Der Zweig der Statuen (`0x4A9502`) gilt bei genau zwei Zahlen und ohne ersten Namen (die Kennung des ersten Namens bei `[esp+0x78]` muss -1 sein, `0x4A950B`; der zweite Name hat den Platz `[esp+0x7C]`): die Wirkung 33 am Helden (`0x582D50` mit `n0` und `n1` als Sekunden), der Held bleibt stehen (`0x54E6D0`, Bewegungsplatz 172), ein System des Typs 856 (`0x358`) am Helden mit der Farbe `0xFFD0A527` und der Variante 2, der Ton 7002 (`0x1B5A`).

Aus OpenSacred `docs/re/effects.md` und `docs/re/netscript.md` übernommen (am Code von `0x796E10` gelesen, hier nicht nachgeprüft): Variante 1: 150 Teilchen von `PARTICLE_SPARK02` auf einem Ring vom Halbmesser 25, steigen mit 2 und dem Auftrieb -(10 + 80 U), Größe 20, die um 8 je Sekunde fällt, drehen mit 3 je Sekunde, tot nach 2,45 s. Variante 4: 500 auf einem Ring von 10, steigen mit 1, Größe 7, tot nach 0,875 s, mit Ton 2050 (`SOUND_FX_SPAWN`). Variante 2: 500 Funken von `PARTICLE_SPARK06` am Körper, Größe 7 ± 3, die um 5 je Sekunde fällt, still. Variante 10: 25 Wolken von `PARTICLE_SMOKE04` in der Farbe, Auftrieb -60 ± 10, Größe 8 ± 1, wächst mit 10 je Sekunde, 1,275 s, Alpha von 0,996 über 0,39 (nach 60 Einträgen) auf 0; vom Licht gefärbt.

Gebaut: die Varianten 1, 2, 4, 10 und die Statuen-Form. Der Befehl zählt nur dann als umgesetzt (`progress_script`), wenn der Datensatz eine dieser Formen hat; Variante 0, 3 (goldene Pfeile der Quest 30), 5 und die übrigen, `n0` -2 (Zauberblicke, FX 791) und ein zweiter Name (Warteschlange, Löschen nach Name) bleiben offen. Die Statuen-Form heilt den Helden ganz (`FightOrder::Health` 100), hält ihn an und spielt die Funken mit dem Ton 7002. Der Lauf der 34 Funktionen des Baums der Seraphim mit solchen Befehlen (`script_partikel_world`: 31 Ringe, 2 Rauch, `statue_ok`) macht aus 45 Aufträgen 36 Systeme.

Eigene Festlegungen (Annahmen):

- Die Teilchen leben im Rahmen der Modelle (x rechts, y zum Betrachter, z oben, 1,92 Pixel je Einheit bei Zoom 1, halbe Seite = Größe mal 1,92 mal Zoom, zur Kamera gedreht) und bleiben am Ort des Auftrags stehen, auch wenn der Held weitergeht.
- Die Funken der Statue liegen in einem Zylinder (Halbmesser 16, Höhe 60) um den Helden, das Original nimmt die Ecken des Modells. Bei Kreaturen als Ort 50 Einheiten Höhe, das Original rechnet die Größe des Typs.
- Das Alpha der Funken von Variante 1 und 4 folgt linear dem Leben (die Rampe ist nicht gelesen); die der Statue bleiben hell, nur ihre Größe fällt.
- Zeichnen: Funken und Ringe nach dem Licht der Welt, ohne Tiefenprüfung (Nacht tönt sie nicht, wie im Original, aber sie liegen über Statics und Figuren statt zwischen ihnen); der Rauch vor dem Licht (Nacht dunkelt ihn), sonst gleich. Additiv ist `SRCALPHA, ONE`, was für die deckenden Funkentexturen das `ONE, ONE` des Originals ist.
- Die Wirkung 33 der Statue (Werte `n0`, `n1` Sekunden, der Summierer wandelt sie in 0,5) und das Bereitmachen der Kampfkünste sind nicht gebaut (Kampfkünste gehören dem Paket combat), ebenso der Bewegungsplatz 172 (Niederknien).
- Der Testskriptbefehl `fx V [RRGGBB]` (`engine/flow/script.h`) macht ein System am Helden für Bilder und `tools/try.txt`.

Offen: Wirkung 33 der Statue samt Niederknien, Licht der Systeme (Variante 1: 150, 4: 100), Wind für den Rauch (`k` mal Vektor im Auftrieb), Teilchen mit Tiefe zwischen den Figuren, Vergleich der Ringe mit dem laufenden Original, Varianten 3, 5 und 6 bis 12.

## Wirkungen der Künste

Code: `engine/scene/art_fx.h` und `art_fx.cpp` (Sätze und Tabelle, `ArtEffects`), `Particles::emit_preset` in `engine/scene/particles.cpp`, Ereignisse `ArtFx` und `HeroArts::take_fx` in `engine/game/arts.h`, Anschluss in `app/world_effects.cpp` (ein Aufruf je Bild) und `app/combat_view.cpp`. Tests `art_fx_table`, `art_fx_systems`, `art_fx_draw`, `art_fx_session` (#3713). Ausprobieren: Stelle `kuenste-wirkungen` in `tools/try.txt`.

Aufbau: Die Spiellogik (`HeroArts`) kennt nur die Kunst und den Ort. Sie meldet Ereignisse (`ArtFx`: `Self` am Helden, `There` an einem Ort, `Hit` bei einem Schlag oder Treffer einer Kunst) aus `burst`, `strike` und `sure_strike` und führt Daueranzeigen (`ArtVisual` mit der Kunst: Flächen als `Ring`, Geschosse als `Bolt`). `scene::ArtEffects` macht daraus Teilchensysteme: Ereignisse einmal, Flächen und Geschosse alle 0,08 s eine Welle (`zone`, `trail`). Welcher Satz (`FxPreset`: Bild, Form, Anzahl, Geschwindigkeit, Schwerkraft, Größe, Lebensrate, Farbe) zu welcher Kunst und Rolle läuft, steht allein in der Tabelle `kSpecs` (je Kunst oder Bereich von Kennungen fünf Rollen mit je bis zu zwei Sätzen, besondere Einträge vor den allgemeinen). Eine neue Wirkung ist eine Zeile dort und gegebenenfalls ein Satz, kein Code je Kunst. Wo die Tabelle für eine Kunst und Rolle etwas hat, lässt die Oberfläche die alten Punkte (`CombatView`) weg; wo nicht, bleiben sie.

Bilder und Mischung: Funken und Glühen (`PARTICLE_SPARK02`, `SPARK06`, `SPARK07`, `GLOW01`, `GLOW03`) additiv, Wolke (`CLOUD01`) und Rauch nach Alpha, alle ohne Tiefenprüfung nach dem Licht der Welt, wie die Funken der Skripte (Abschnitt Partikel). Das Alpha folgt dem Leben, die Farbe ist die des Satzes oder die des Ereignisses. Das gilt für Direct3D 9 wie für den Softwarerenderer (derselbe Weg über `draw_triangles`).

Aus der Exe gelesen und mit dem Code von OpenSacred `docs/re/effects.md` ("The hit sparks") verglichen: der Standardzweig des Starts der fünf Trefferklassen (`0x78F180`, Zweig ab `0x78F26C`, selbst nachgelesen): Auftrieb 180 ± 40 (die Teilchen fallen), Größe 6 ± 1, die um 4 je Sekunde fällt, Geschwindigkeit (0, 0, 60) ± 40, Ort ± 10, Lebensrate -200 (1,275 s), nicht gedreht. Anzahl und Farbe je Klasse sind aus OpenSacred übernommen und hier nicht nachgeprüft: 843 (Seraphim) 151 blaue (127, 127, 255), 842 (Gladiator, Zwerg, Dämonin, Tritt der Vampirin) 600 grüne, 860 (Waldelfe, Angriff des Magiers) 152 grüne, 862 (Vampirin) 250 rote aus `PARTICLE_GLOW07`, 864 (Dunkelelfe) 153 gelbe. Auch übernommen: die Funken der Seraphim bei 1018 (844: `PARTICLE_SPARK07`, Größe 3 ± 0,3, Geschwindigkeit ± 45, Lebensrate -300) und 1019 (200 Funken der Größe 2,5, ± 60, Lebensrate -400) und welche FX-Typen und Bilder die Zauber im Original nehmen (Tabelle in OpenSacred `arts.md` "The spells' executor", `effects.md` Katalog).

Umgesetzt (Spalte der Rollen in `kSpecs`):

| Klasse | Kunst | Wirkung |
|---|---|---|
| Seraphim, Treffer | 1069 bis 1072, 1020, 1054, 1017, 1003 | `HitSera`, die blauen Funken des Originals |
| Seraphim, Waffe | 1017 und 1003 Landung | `DustRing`, ein Staubring (eigene Festlegung) |
| Seraphim, Stab | 1018 Ladung, Geschoss mit Spur und Einschlag; 1019 Funken an der Heldin, Spur der Schienengeschosse, Einschlag | `ChargeSera`, `TrailBfg`, `BoltsSera`, `TrailRail`, `ImpactBlue` |
| Seraphim, Zauber | 13 und 33 Blitz | `LightningColumn` und `LightningFlash` am Ziel |
| | 15 Himmelsleuchten | `HolyGround` am Punkt, `HolyZone` solange die Fläche steht |
| | 17 Lichtklingen, 20 Licht | `BladesZone` und `LightZone` auf der Fläche um die Heldin |
| | 18 Irritation, 19 Bekehrung | `StirUp`, `ConvertColumn` am Ziel |
| | 21 Glaubensstärke, 22 Lichtschild, 2 Steinhaut | `FaithColumn`, `ShieldRing`, `StoneSkin` an der Heldin |
| | 7, 42, 32 Heilkraft und Reiki, 31 Aue | `HealRise`, `ManaRise` |
| Magier | 5 Feuerball (Spur und Einschlag), 29 und 34 (Spuren der Geschosse), 11 und 23 (Flammen), 35 (Frostring), 1 und 4, 16, 25 | `FireTrail`, `FireImpact`, `WindTrail`, `IceTrail`, `FireZone`, `FrostZone`, `PhaseColumn`, `WaterAura`, `RuneColumn`, `StoneHold` |
| alle anderen | Treffer der Angriffe, Hardhit und Rundum aller Klassen (842, 860, 862, 864 wie oben) | `HitGreenBig`, `HitGreen`, `HitVamp`, `HitDark` |
| | alle übrigen Zauber (1 bis 72) und Künste (1004 bis 1008, 1010 bis 1016, 1022 bis 1033, 1042 bis 1053, 1082 bis 1089, 1094 bis 1103) | allgemeine Sätze `AuraRise`, `ImpactBurst`, `ZoneGlow`, `BoltGlow` in der Farbe, die die Kunst für ihre Punkte hatte |

The flames of the Dwarf's flamethrower 1085, the muzzle fires, the mortar's impact 1086 and the hits of the cannon 1087 are not presets of this table: `scene/gun_fx.h`, [kampfkuenste.md](../combat/kampfkuenste.md) "The fires of the gun arts".

Eigene Festlegungen (Annahmen, nicht aus der Exe):

- Die Sätze der Zauber und der allgemeinen Wirkungen nehmen vom Original nur den FX-Typ und die Bilder (Katalog in OpenSacred `effects.md`); Form, Anzahl, Größe, Geschwindigkeit und Farbe sind geschätzt, in den Farben der alten Punkte der Kunst oder der Zauberfarbe der Klasse. Das Original zeichnet vieles davon mit eigener Geometrie (Wendeln, Lichtschläge, Bodenzeichen, Eisberge, Modelle), die hier fehlt.
- Die Treffer sitzen 35 ± 10 Einheiten über dem Boden der Kreatur (das Original nimmt den Knochen `Bip01 Neck`), die Tritte funken am Ziel, nicht am Fuß des Treters, und `PARTICLE_GLOW07` der Vampirin ist durch `GLOW03` ersetzt (das Bild ist nicht gewandelt).
- Die Treffer des Originals kommen bei jedem Schlag, auch beim Fehlschlag (OpenSacred, `0x4EA3F0`); hier funkt jeder Schlag, den `strike` oder `sure_strike` ausführt, also auch jeder Treffer einer Fläche oder eines Geschosses der Zauber (Rolle `hit` der Kunst, meist leer).
- Die Töne der Künste bleiben die der Kampfereignisse (`CombatEvent::sound`); die Töne der Systeme des Originals (zum Beispiel 2065 bei der Ladung) sind nicht ergänzt.
- Höchstens 192 Systeme laufen zugleich (`kMaxSystems`, das älteste fällt weg), von den Ereignissen liegen höchstens 128 bereit.
- Der Halbmesser einer Fläche in Welteinheiten wird mit 0,659 (waagerecht) und 0,736 (zum Betrachter) in den Modellrahmen umgerechnet (`game/coords.h`, `kWorldToModelX` und `kWorldToModelY`).

Offen: Wirkungen von Dunkelelfe, Waldelfe, Vampirin, Zwerg, Dämonin und Gladiator über die Treffer und die allgemeinen Sätze hinaus (Fallen, Pfeile, Gestalten, Scheibe der Hölle, Ringe des Gladiators 842 mit 1015 und 1016), Lichter der Systeme in der Nacht (`Lights` in `effects.md`), Töne, Systeme mit Modellen, Rampen der Farben (hier Alpha nach dem Leben), Vergleich mit Bildern des laufenden Originals.
