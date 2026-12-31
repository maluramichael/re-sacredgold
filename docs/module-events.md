# Ereignisbus und Erfolge (Karte #3344)

Eigene Ergänzung der Engine, im Original gibt es nichts Vergleichbares. Ein kleiner Ereignisbus meldet, was im Spiel geschieht; die Erfolge sind der erste Abonnent. Am selben Bus hängen Sitzungsstatistik, Beute-Protokoll und Schadensanzeige (Karte #3345, Abschnitt "Sitzungsstatistik").

Die Erfolge sind ein modernes Extra: sie gelten nie im Original-Modus, und dort bleibt alles wie im Original (Einstellung `original_mode`, `-original`, der Autopilot erzwingt ihn). Alles hier ist Entwurf der Engine, nichts davon ist an der Exe gelesen; wo Zahlen aus dem Spiel stehen, ist der Beleg genannt.

## Der Bus (`engine/events/events.h`)

Ein Header, nur Standardbibliothek, darum in der untersten Schicht (`tools/sauber.py` LAYERS, "events" neben core und platform; `docs/architecture.md`). Kein Fenster, keine Sitzung, kein anderes Paket.

| Ereignis | Felder | Gemeldet von |
|---|---|---|
| `Kill` | Typ der Kreatur, Stufe, `by_hero`, `boss`, `champion` | `Combat::kill` (`game/combat.cpp`) |
| `HeroDeath` | Stufe des Helden | `Combat::hero_dies` |
| `LevelUp` | von, neue Stufe | `Combat::add_experience` (Kills, Skriptbefehl, Cheat) |
| `QuestSolved` | Questnummer | `GameScriptHost::quest_event` bei `Finished` (nicht bei `Lost`) |
| `ItemFound` | Typ, Qualität 0 bis 15, Stufe | `Interaction::pick_up`, nur Gegenstände, die in den Rucksack gehen |
| `RegionEntered` | Region | `SectorRunner::region_enter`, wenn `Region<n>Enter` läuft, nicht bei jedem Sektorwechsel |
| `GoldChanged` | vorher, nachher | `GameSession::update`, ein Vergleich je Bild |

Schnittstelle: `Bus::subscribe(std::function<void(const Event&)>)` liefert eine Kennung, `Bus::on<Typ>(f)` hört nur auf einen Typ, `unsubscribe(id)`, `emit(e)`. `Event` ist ein `std::variant` der sieben Structs.

Regeln (Tests `tests/test_events.cpp`):

- Ohne Abonnenten oder angehalten (`set_paused`) tut `emit` nichts, auch keine Zählung. Ein Sender darf sich darauf verlassen, dass das Spiel ohne Zuhörer genau so läuft wie vorher (Beweislauf des Autopiloten: dort hört niemand zu, der Zähler ist aus).
- Die Reihenfolge ist die des Aufrufs. Löst ein Abonnent beim Verteilen ein weiteres Ereignis aus, wartet es, bis das laufende verteilt ist (FIFO), alle Abonnenten sehen dieselbe Reihenfolge.
- Abmelden mitten im Verteilen ist erlaubt (der Aufruf läuft zu Ende), ein beim Verteilen angemeldeter Abonnent sieht das laufende Ereignis nicht mehr.
- Nicht threadsicher (das Spiel läuft in einem Thread). `emit` legt im Normalfall nichts an (nur beim verschachtelten Ereignis wartet es in einer Schlange).

Der Bus gehört der Sitzung (`GameSession::events()`). Er nimmt nichts an, bis `GameSession::start_events()` lief (die Anwendung ruft es beim Zustand "Spiel läuft"): Laden, Startskript, die Sektoren des Starts und das Einspielen eines Spielstands melden nichts und zählen nie als Zuwachs. Gold meldet `GameSession` selbst über einen Vergleich je Bild, weil es an vielen Stellen geändert wird (Beute, Handel, Skripte, Todesgeld, Cheats); `start_events` setzt dafür die Grundlage. Mehrspieler: Kills mit `killer_player_` ungleich 0 gelten nicht als des Helden; die Erfolge sind dort ohnehin aus.

Qualität eines Gegenstands: Bits 16 bis 19 der Flags des Wertesatzes (`gamedata/weapons.h`, `hud/hud_text.h`: 0 bis 4 weiß, 5 bis 11 blau, 12 bis 14 gelb, 15 golden). Belegt an der Farbtabelle des Tooltips, die Zuordnung zu den Namen der Qualitäten im Original ist nicht gelesen.

## Zähler und Definitionen (`engine/game/achievement_defs.*`, `achievements.*`)

Je Erfolg ein Zähler und ein Ziel. Der Zähler gehört zum Helden. Beim Erreichen meldet `Achievements` den Erfolg genau einmal (`on_unlock`), danach zählt der Zähler weiter, meldet aber nicht neu. Der Zähler ist rein von Ereignissen abhängig: keine Zeit, kein Zufall.

Zähler (Schreibweise in der Datei, `name` oder `name:zahl`):

| Name | zählt |
|---|---|
| `kills` | Kreaturen, die der Held getötet hat |
| `kills_boss`, `kills_champion` | davon Bosse, Champions |
| `kills_type:<Typ>` | Kreaturen dieses Typs (Creature.pak-Kennung) |
| `kills_level:<Stufe>` | Kreaturen ab dieser Stufe |
| `hero_deaths` | Tode des Helden |
| `level` | höchste erreichte Stufe |
| `quests` | verschiedene erledigte Quests (dieselbe zählt nicht doppelt) |
| `items` | aufgehobene Gegenstände |
| `items_quality:<0..15>` | aufgehobene Gegenstände ab dieser Qualität |
| `regions` | verschiedene betretene Regionen |
| `gold_gained` | Summe aller Goldzuwächse |
| `gold_held` | höchster Goldstand |

Der eingebaute Satz hat 30 Erfolge (`builtin_achievements`: Kills von 1 bis 3.000, Champions, Bosse, Kreaturen ab Stufe 20, Tode, Stufen 5 bis 100, Quests, Funde nach Menge und Qualität, Regionen, Gold). Namen und Texte sind selbst geschrieben, Englisch und Deutsch; die Schwellen sind Annahmen und wollen am Spiel eingestellt werden.

Als Mod-Daten: eine Datei `achievements.ini` im Spielverzeichnis und in jedem Mod-Ordner (`Vfs::find_all`; die Mods oben in der Ladereihenfolge gewinnen). Eine Kennung ersetzt die gleiche darunter, neue kommen dazu. Format wie die `sacred.ini`, ein Abschnitt je Erfolg:

```
[goblin_bane]
title = Goblin bane
title_de = Goblinschreck
text = Defeat 20 goblins.
text_de = Besiege 20 Goblins.
counter = kills_type:35
target = 20
reward = gold:500
```

Kaputte Zeilen und Abschnitte (kein gültiger Zähler, Ziel nicht 1 bis 1.000.000.000, Kennung mit Leerzeichen) werden übergangen; fehlt ein Text in einer Sprache, gilt der der anderen. Der Zähler `kills_type:35` im Beispiel ist erfunden, die Typnummer eines Goblins ist hier nicht belegt. Im Original-Modus liegt kein Mod über den Daten (`Vfs`), und der Zähler ist ohnehin aus. Eine CSV gibt es nicht.

Die Belohnung (`reward`) wird gelesen und gespeichert, aber nie angewendet: im Einzelspiel ist sie aus, und es gibt keine Einstellung, die sie anschaltet. Das Feld ist für spätere Verwendung da (offen).

## Spielstand (`ACH1`)

Freiwilliger Abschnitt wie `CHT1` und `HORS` (`docs/module-savegame.md`): Version 1, Zähler je Kennung (auch von Erfolgen, die es gerade nicht gibt, damit ein entfernter Mod nichts vergisst), erreichte Kennungen, die Mengen der Quests und Regionen. Er steht nur, wenn der Zähler etwas zu sagen hat; Stände ohne ihn bleiben byte-gleich zu früher (belegt in `achievements_session_off_saves_nothing`), ältere Stände laden ohne ihn mit leerem Zähler, ein abgeschnittener oder fremder Abschnitt wirft statt Unsinn zu laden und lässt die Sitzung unberührt. `interact::save_game` und `load_game` hängen ihn an und lesen ihn, die Logik steht in `game/achievements.*`.

Stände eines Helden in Original-Modus: ein geladener Abschnitt bleibt erhalten und wird beim Speichern wieder geschrieben, auch wenn der Zähler nicht zählt.

## Konto (`achievements.json`)

Neben der `sacred.ini` (`-ini` gilt), atomar geschrieben (`re::write_file`: Hilfsdatei, dann `MoveFileEx` mit Write-Through), nachsichtig gelesen (kaputt oder fehlend ergibt ein leeres Konto). Es merkt sich je Erfolg das erste Mal (Held, Stufe, Unix-Zeit), unabhängig vom Helden:

```
{ "version": 1, "unlocked": [ { "id": "first_blood", "hero": "Name", "level": 3, "time": 1765300000 } ] }
```

Zeichen ab 0x80 stehen als `\u00XX` (Namen der Helden sind ANSI, vermutet Latin-1). Das Konto schreibt die Anwendung nicht im Hintergrundmodus, nicht unter einem Testskript und nicht aus einer Partie, in der ein Cheat gewirkt hat (`GameSession::cheated`, Karte #3747): deren Zähler stehen im Stand des Helden (der selbst die Cheat-Marke trägt), aber nicht im Gedächtnis des Rechners. Das Spiel zählt eine solche Partie also, schreibt sie aber nicht ins Konto; die Zeile `erfolge` in `tools/try.txt` nutzt das.

## Anzeige

- **Toast** (`engine/hud/achievement_toast.*`): oben in der Mitte, 380 x 64 virtuelle Pixel ab y 28, Überschrift "Erfolg freigeschaltet" (gold), Name (Schrift 1) und Text (Schrift 7), dunkler Grund mit dem Rand der Oberfläche (Bild 21 und 34) wie das interne Menü, schwarze Kontur wie die Meldungszeilen. Fünf Sekunden, 0,4 s ein- und ausblenden, mehrere nacheinander (höchstens acht warten). Die Zeit zählt das `dt` der Bilder.
- **Liste** (`engine/ui/achievement_page.*`): nur lesende Seite im internen Menü. Die Zeile "Erfolge anzeigen" im Reiter Spiel öffnet sie an der Stelle der Reiter: zwölf Zeilen je Seite mit Name, Text, Stand und Balken, grün erreicht, ocker nur auf dem Konto. Pfeile, Mausrad, Bild auf und ab (Tabulator) blättern, Esc, Enter oder "Schließen" gehen zurück ins Menü. Die Anwendung reicht die Zeilen je Bild herein (`app/achievement_play.cpp`).
- Beschriftungen Englisch und Deutsch (`internal_menu.cpp`, Test `internal_menu_table`), Sprache wie die des Menüs (Windows-Oberfläche, `-menulang`).

## Einstellung und Ort

`achievements = 1|0` in der `sacred.ini` (Vorgabe 1), Haken im Launcher (Reiter Game) und Zeile im internen Menü (Reiter Spiel), wirkt sofort. `app/achievement_play.*` stellt den Zähler in jedem Bild: aus im Original-Modus (damit im Autopiloten), aus in einer Mehrspielersitzung, sonst nach der Einstellung. Hintergrundmodus und Autopilot: die Ereignisse laufen mit, Toasts stehen nur im Bild, der Beweislauf des Autopiloten wird nicht verändert (er läuft im Original-Modus, kein Abonnent zählt, `emit` hat keine Wirkung; der Stand des Spiels ändert sich durch Sender nirgends).

## Geprüft

- `tests/test_events.cpp`: Reihenfolge und Typen, mehrere Abonnenten, Abmelden (auch im eigenen Aufruf), Anmelden und Auslösen beim Verteilen, angehalten und leer.
- `tests/test_achievements.cpp`: Ziel löst genau einmal aus, alle Zähler, aus zählt nichts und gilt nie im Original-Modus, Roundtrip des Stands, älterer Stand und kaputter Abschnitt, unbekannte Kennungen bleiben, eingebauter Satz (Kennungen, Zähler, Texte beider Sprachen), Syntax der Zähler, Definitionsdatei mit kaputten Zeilen, Zusammenführen, Konto (Roundtrip, Zeichen, Nachsicht, Datei atomar).
- `tests/test_achievements_session.cpp` (mit Spieldaten): die Sender in einer echten Sitzung (Stufe, Gold, Quest, Gegenstand, Tod von Kreatur und Held), Stand speichern und laden, ohne Zähler kein Abschnitt.
- `tests/test_achievement_view.cpp`: Toast (Zeit, Reihenfolge, Grenze), Seite der Liste im Menü (öffnen, Esc, Enter, Blättern, Schließen), Einstellung und Beschriftungen.

## Sitzungsstatistik (`engine/game/session_stats.*`, `app/stats_play.*`)

Zählt je Partie (neues Spiel oder Laden beginnt bei null, nichts wird gespeichert): Spielzeit, besiegte Gegner (davon Bosse und Champions), Tode, erledigte Aufgaben, erhaltenes und ausgegebenes Gold, aufgehobene Gegenstände. Das Beute-Protokoll hält die letzten 50 Funde, neueste zuerst, in der Farbe der Qualität. Ausgeteilter und erhaltener Schaden kommen nicht über den Bus, sondern je Bild aus den Summen des Kampfs (`CombatStats::damage_dealt`, `damage_taken`).

Anzeige: internes Menü, Reiter Spiel, "Sitzungsstatistik anzeigen" (dieselbe Seite wie die Erfolgsliste). Die Schadensanzeige (Schaden je Sekunde über 5 s, Summen) steht oben links, Einstellung `damage_meter` (Vorgabe 0, Menü oder Launcher), nie im Original-Modus. Geprüft: `session_stats_counts_and_dps`, `session_stats_menu_page`.

## Offen

- Belohnungen (Feld ohne Anwendung).
- Regionen zählen nur als Zahl; ihre Namen kennt die Engine nicht.
- Kills im Mehrspielerspiel und Erfolge dort.
- Ein Gegenstand aus einer Truhe oder vom Händler zählt nicht als Fund, nur das Aufheben vom Boden.
- Die Schwellen der eingebauten Erfolge und die Typnummern für `kills_type` sind nicht am Spiel eingestellt.
