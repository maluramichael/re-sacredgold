# Spielstand der Sitzung (Schritt S7, Grundlage)

Stand 06.12.2026, GOG 2.28. `engine/game/savegame.h/.cpp` schreibt den veränderlichen Zustand einer laufenden `game::GameSession` in einen Byte-Puffer und spielt ihn in eine frisch geladene Sitzung derselben Heldenwahl zurück. Das Format ist ein eigenes (`RSG1`), kein Format des Originals; geschrieben wird immer dieses. Die Spielstände des Originals (`Save/GAMEnn.PAK`) liest die Engine seit dem 07.12.2026 (Karte 3414), siehe "Spielstände des Originals" am Ende. Seit dem 09.12.2026 (Karte 3707) schreibt sie dazu auf Wunsch eine Kopie im Format des Originals, siehe "Spielstände des Originals schreiben".

Für das eigene Format heißt "belegt": im Test `savegame_roundtrip` (`tests/test_savegame.cpp`) mit den echten Spieldaten nachgeprüft. Alles andere ist Entwurf und steht dabei.

## Ansatz

Die neue Sitzung wird wie immer aus der Heldenwahl geladen (Spieldaten, Skriptbaum, Startskript, Sektoren um den Start). `load_session_state` ersetzt danach alles, was sich im Spiel ändert, durch den gespeicherten Stand. Entgegen dem ersten Gedanken, nur Unterschiede zur frischen Sitzung zu speichern, wird die Population (Kreaturen und Objekte) ganz mit ihren Kennungen geschrieben und ersetzt: Die frische Sitzung enthält nur Startskript und die 3 x 3 Sektoren um den Start. Wer weitergelaufen ist, hat Kreaturen anderer Sektoren, und `compact()` verschiebt die Plätze; ein Abgleich nach Platz oder Kennung gegen die frische Sitzung würde Kreaturen verdoppeln oder verlieren. Mit den gespeicherten Kennungen und der nächsten Kennung bleibt jede Kennung gleich (Kampf, Bodengegenstände und Quests verweisen darauf).

Schnittstelle (`game/savegame.h`):

| Funktion | Aufgabe |
|---|---|
| `save_session(const GameSession&, extra)` | Puffer mit allen Kernabschnitten, `extra`: Abschnitte anderer Pakete |
| `load_session_state(GameSession&, ByteView, std::string* error, std::vector<SaveSection>* extra)` | spielt den Zustand zurück; `false` mit deutscher Meldung, dann bleibt die Sitzung unverändert |
| `read_save_header(ByteView)` | nur der Kopf für die Liste der Spielstände (Klasse, Feldzug, Schwierigkeit, Name, Stufe, Spielzeit) |
| `find_save_section(ByteView, tag)` | Nutzlast eines Abschnitts (um Erweiterungen vor dem Laden zu prüfen) |
| `interact::save_game` / `interact::load_game` (`interact/interact_save.h`) | Sitzung plus Zustand der Interaktion in einem Puffer |

`load_session_state` liest den ganzen Puffer in Zwischenstrukturen und prüft vorher alles (Prüfsumme, Längen gegen die Restbytes, Aufzählungen, aufsteigende Kennungen, Passung zur Sitzung: Klasse, Welt-Klasse, Feldzug, Schwierigkeit, Startwert, Zahl der Quests und Funktionen des Skriptbaums, Inventar baubar). Erst danach wird die Sitzung angefasst. Die Sitzung muss geladen sein (`loaded()`).

## Format

Alles little-endian, Gleitkommazahlen roh (4 oder 8 Byte), Zeichenketten mit `u32`-Länge, Listen mit `u32`-Anzahl. Jede Anzahl wird vor dem Anlegen gegen die Restbytes geprüft (kleinste Eintragsgröße), damit eine verfälschte Länge keinen Speicher frisst.

Kopf:

| Feld | Typ | Inhalt |
|---|---|---|
| Kennung | u32 | `RSG1` (Bytes `52 53 47 31`) |
| Version | u32 | 1 |
| Heldenklasse | u32 | `HeroChoice::hero_class` (1 Seraphim ... 9 Dämonin) |
| Welt-Klasse | u32 | `HeroChoice::world_class` (Mehrspieler, sonst 0) |
| Feldzug | u8 | 0 Ancaria, 1 Unterwelt |
| Schwierigkeit | u8 | 0 Bronze ... 4 Niob |
| Startwert | u32 | `SessionConfig::seed` |
| Stufe | u32 | Stufe des Helden (für die Liste) |
| Spielzeit | f64 | Sekunden |
| Name | str | Name der Heldin, höchstens 256 Byte |

Danach Abschnitte: Kennung `u32` (vier Buchstaben), Länge `u32`, Nutzlast. Unbekannte Kennungen werden übersprungen (oder mit `extra` zurückgegeben). Am Ende steht immer `CRC0`, Länge 4, CRC-32 (IEEE) über alles davor, Kopf und Abschnitte. Die Prüfsumme wird zuerst geprüft; ein abgeschnittener oder verfälschter Puffer scheitert dort.

| Abschnitt | Inhalt |
|---|---|
| `TIME` | Spielzeit der Sitzung (f64) |
| `HERO` | `game::Hero`: Lage, Ebene, Treppe, Richtung, Gangart, Weg (Punkte), Schritt im Weg, Zeit in der Bewegung, gelaufene Strecke, Gebäude; dazu alle Gebäudezustände (`building_state`, Türen und Eingänge) |
| `CHAR` | `HeroCharacter`: Klasse, Stufe, Erfahrung, verteilte Punkte, Attributboni, Fertigkeiten, Kampfkünste (22 Byte je Eintrag), freie Attribut- und Fertigkeitspunkte, Leben; Inventar: Gold, nächste Objektkennung, Rucksack (Zelle und Gegenstand), Ausrüstung (Platz und Gegenstand), gehaltener Gegenstand. Gegenstand: Kennung, Typ, Kategorie, Waffenart, Größe, Wertesatz (alle 130 Byte der `ItemValues` feldweise), gesockelte Wertesätze, Namensschlüssel |
| `POPU` | nächste Kennung; alle Kreaturen (jedes Feld von `Creature`: Name, Typ, Ausrüstung, Herkunft und Sektor, feindlich, Flagwort, Gruppe, Dialog, entfernt, Lage, Heimat, Richtung, Gangart, Weg und Ebenen, Takt, Wecker, wach, Nachholbefehl, Skriptweg, Kampf) und alle Objekte (`WorldObject`: Name, Typ, Herkunft, Zelle, Lage, Weltpunkt, Richtung, Auslöser, Inhalt, entfernt, Bewegung und ihre Startzeit). Entfernte, noch nicht aufgeräumte Einträge bleiben mit `gone` stehen |
| `COMB` | `Combat`: Ablauf des Helden (Waffe, Phase, Ziel, Schläge, Regeneration, Niederschlag, Zähler der Tode), Kampfzustand jeder Kreatur (Stufe, vollständiger Kämpferblock, Leben, Phase und Zeit, Schlagwerte, geflohen, Lebensring, Regeneration, Stimme, Größe), Zähler, Zufallszustand, Zeit und Takte, Heimat |
| `SCRP` | `Interpreter`: Variablen (Reihenfolge erhalten), Questflags, erledigte Funktionen, DefPos-Tabelle, Dialogtabelle |
| `HOST` | `GameScriptHost`: Zufallszustand, laufende Herkunft und Sektor, Startposition, Gold und Erfahrung der Skripte, Questlog, Questzustände, SpawnValues je Sektor, MakeGroup-Regeln |
| `BRAN` | `CreatureBrain`: Zufallszustand und die beiden Takte |
| `WALK` | Gang des Helden (Stelle auf dem Weg, Ziel, erneute Suche, gehaltene Taste) und je Kreatur mit `NPC_Goto` Ebene und erneute Suche. Kein Pflichtabschnitt (ältere Stände: der gespeicherte Weg läuft ohne erneute Suche weiter) |
| `CFUN` | je Kreatur mit Funktion: Kennung, Todesfunktion, Sichtfunktion (str), Sicht steht aus (Karte 3592). Kein Pflichtabschnitt: ältere Stände nehmen die Funktionen derselben Kreatur der frisch geladenen Sitzung (Kennung, Typ, Name, Herkunft). Was in so einem Stand schon tot ist, hat seine Funktion nie ausgeführt: waren Räuber getötet, bleibt Quest 9 dort offen. Ob eine Kreatur tot ist, folgt aus `COMB` |
| `TMRS` | Zeitgeber der Skripte (`SetTimer`, Karte 3612): Anzahl, je Kennung (i32), Zeit in Spielminuten (i32), gestellt in Spielminute (i64), Funktion (str). Kein Pflichtabschnitt: ältere Stände haben keine. Zeitgeber aus Spielständen des Originals werden nicht gelesen |
| `LERN` | noch zu lernende Fertigkeiten (i32, Karte 3717); verteilte und freie Punkte und die Grundstufen stehen in `CHAR`. Kein Pflichtabschnitt: ältere Stände rechnen die Wahlen aus Stufe und Zahl der Fertigkeiten (erreichte skilllearn-Stufen weniger der Fertigkeiten über zwei) |
| `SWLD` | Pools und Regionen der Skripte (`game/script_world.h`, Karte 3705): Rechtecke von `SetRG`, befriedete Gebiete, Einträge von `ReplaceSpawn`, Kreaturen, die `RegionChange` auslässt, und alle Pools des Interpreters, am Ende die gesetzten Questbits des Helden (Zählung und je Bit Schwierigkeit mal 160 plus Bit; fehlt in Ständen davor). Kein Pflichtabschnitt: ältere Stände behalten, was das Startskript gebaut hat |
| `SECT` | `SectorRunner`: Mittelsektor, betretene, ausstehende und initialisierte Sektoren (y * 100 + x) |
| `MUSI` | letztes `PlayMusic` (`GameScriptHost::music`): Name (str), Kennung (u32); leer: keine. Kein Pflichtabschnitt. Der Ton liest ihn nicht mehr: das Original speichert keinen Tonzustand und setzt den Tonmanager beim Laden zurück (`0x61B89C`, `module-audio.md` "Gebietsmusik") |
| `SCEN` | Szene der Skripte: Anim- und Kinomodus, Blickpunkt, Uhr der Wartezeiten, je Kreatur ihre Warteschlange (`script_scene.h`). Kein Pflichtabschnitt: ältere Stände haben keine |
| `MAPS` | aufgedeckte Karte (`game/explored_map.h`): je Sektor Index (`y * 100 + x`), betreten, 128 Byte; Nadel der Weltkarte. Kein Pflichtabschnitt: ein älterer Stand lädt mit dem, was neu aufgedeckt wird |

Erweiterung der Interaktion (`interact/interact_save.h`), Abschnitt `INTR`: Bodengegenstände (Objektkennung, Typ, Kategorie, Gold, Stufe, Wertesatz), geleerte Behälter (Schlüssel), Dialogsymbole, Gebietsdialoge, Teleporter, Zähler des Gold-Abgleichs, Questbuch (Reihenfolge, Zustand, Titel, Zeilen, Kompassziel), alle Auslöser mit Zustand und Zellen, ihre Zellzuordnung, die Auslöseflächen je Sektor und die gebundenen Funktionen, am Ende die Lage jedes Bodengegenstands (drei Winkel; fehlt der Anhang, liegt alles ungedreht). Weitere Anhänge folgen, dann Kapitel je Quest und die Liste der Hauptquest-Gegenstände (Karte 3681; `module-interact.md`), zuletzt die aktive Hauptquest (`ActivateQuest`, Karte 3705), jeder in älteren Ständen nicht vorhanden. Der Abschnitt wird vor dem Zurückspielen der Sitzung gelesen und geprüft, damit ein Fehler nichts verändert; Bodengegenstände, deren Objekt es in der gespeicherten Population nicht gibt, fallen beim Laden weg.

Händler (`interact/trade.h`), Abschnitt `TRAD`: Kennung des letzten Händlers (u64) und seine Stufe, Zustand des Würfels, je Ware Seite, Zelle, Kennung, Typ, Kategorie, Name, Wertesatz und gesockelte Werte, dann je Kreatur mit Diensten (Schmied, Händler, Kampfmeister) Kennung und Bits. Kein Pflichtabschnitt: ein älterer Stand lädt mit leerem Sortiment, seine schon angelegten Kreaturen sind erst nach dem Neuanlegen ihres Sektors wieder Händler. Spielstände des Originals bringen die Dienste nicht mit.

Abschnitt `CHT1` (`game/cheat_mark.h`, #3747, freiwillig): zwei u32, Version 1 und Flags (Bit 0: in dieser Partie wurde ein Cheat benutzt). Nur Stände nach einem Cheat tragen ihn, sonst bleiben sie byte-gleich; `kSaveVersion` bleibt 1. Laden setzt `GameSession::cheated()`, `cheat_mark_in` liest die Marke ohne Sitzung. Siehe `docs/module-hud.md` "Cheats im internen Menü".

Abschnitt `ACH1` (`game/achievements.h`, Karte #3344, freiwillig): Zähler und erreichte Erfolge des Helden, die Mengen der gelösten Quests und betretenen Regionen (`docs/module-events.md`). Nur Stände mit Zählern tragen ihn, sonst bleiben sie byte-gleich; `kSaveVersion` bleibt 1. Ältere Stände laden ohne ihn, ein kaputter Abschnitt lässt die Sitzung unberührt.

Abschnitt `ITEM` (`interact/interact_save.cpp`, Karte 3705): Zähler von `SetOnKill` und `SetOnCollect` (Typ, offen, verlangt, Funktion), Beute von `SetDrop`, Kartenzeichen, mit `SetCV` gesetzte Grundwerte und die Klickflächen (Zelle, Zahl der Nutzungen, Rechteck, Art, Text, Funktion). Kein Pflichtabschnitt: ältere Stände behalten, was das Startskript angelegt hat.

## Beim Laden zusätzlich

- Die Sektoren um den Helden werden geladen (`SectorStore::get`), ihre Skripte laufen nicht noch einmal: der Läufer bekommt seine betretenen und initialisierten Sektoren zurück, Enter-Kreaturen stehen schon in der Population.
- Die Interpreter-Tabellen werden ersetzt, ohne Skripte auszuführen (`Interpreter::restore`, `trigger_quest` und `end_quest` laufen nicht).
- Der Held wird an Ort und Stelle überschrieben, der Zeiger des Hosts darauf bleibt gültig.
- Der Kampfzustand wird eingesetzt, ohne `Combat::ensure` (das würfelt Stufe und Champion und verbrauchte Zufall).

## Was bewusst fehlt

- Kein Mana: `HeroCharacter` führt keins (nur Leben); sobald es Zauber gibt, kommt ein Feld in `CHAR` dazu (Version 2).
- Nicht gespeichert, flüchtig: Ereignisse und Schadenszahlen des Kampfs, noch nicht abgeholte Beute (`Combat::drops`), noch nicht abgeholte Aufträge des Hosts für Musik, Jingles, Filme und Töne (die laufende Musik steht in `MUSI`), ein anstehender Teleport des Helden, betretene Zellen seit dem letzten Abholen, der gedrückte Zustand der Maus (`HeroFight::held`).
- Nicht gespeichert, Interaktion: offenes Dialogfenster, anstehende Gespräche und Popups, laufende Handlung (Hingehen zu einem Behälter), Meldungszeilen, Gegenstandsablage `ItemBag` (nur ohne Inventar des Helden in Gebrauch), Zähler und Liste der ausgeführten Auslöseflächen.
- Die Namenslisten der Population werden aus den nicht entfernten Einträgen neu gebaut; ein Name, der auf eine entfernte Kreatur zeigte, zeigt danach auf die letzte lebende gleichen Namens (im Original nicht geprüft).
- Fenster der Oberfläche (Kamera, Zoom, Inventarfenster offen, Leiste der Kampfkünste), Einstellungen gehören nicht in diesen Puffer; die Oberfläche speichert, was sie braucht, in einem eigenen Abschnitt (`extra`).
- Kein Abgleich mit Mods: ändern sich die Spieldaten zwischen Speichern und Laden, so dass Quest- oder Funktionszahl des Skriptbaums abweichen, lehnt der Lader ab; andere Änderungen (Gegenstandswerte, neue Kreaturentypen) werden nicht bemerkt.
- Schreiben der Datei, Ordner, Dateinamen, Schnellspeichern und die Liste im Menü: Sache des Aufrufers (S7, `engine/ui` und `app`).

## Belegt im Test

`savegame_roundtrip` (mit Spieldaten, Seraphim, Bronze): Die Heldin springt in den Nachbarsektor und zurück (Enter-Kreaturen entstehen und gehen, die Kennungen laufen weiter), tötet einen Wolf (Leiche, Erfahrung, Stufenaufstieg), verwundet einen zweiten, bekommt Gold, ein Schwert mit Sockel, Namensschlüssel und eigenem Wertesatz, einen Gegenstand am Zeiger, Beute am Boden, einen gesperrten Auslöser, einen Questbucheintrag und zwei Skriptvariablen und läuft mitten im Weg. Danach wird gespeichert, die erste Sitzung freigegeben (nie zwei zugleich im Speicher), eine zweite frisch geladen und der Stand zurückgespielt. Verglichen werden Feld für Feld: Held, Gebäudezustände, Spielzeit, Charakter, Inventar mit Zellen und Wertesätzen, jede Kreatur und jedes Objekt, Kampfzustände, Variablen, Host, Läufer, KI, Bodengegenstände, Auslöser, Questbuch. Ein zweites Speichern der zweiten Sitzung ergibt denselben Puffer Byte für Byte (damit fällt jedes vergessene Feld auf). Nach zwei Sekunden Weiterspielen gibt es keine doppelte Kennung, keine neue Kreatur, und die Init-Funktionen laufen nicht noch einmal.

Dazu im selben Fall: abgeschnittene Puffer (viele Längen, im Kopf und am Ende jedes Byte), gekippte Bytes (die Prüfsumme meldet jedes), verfälschte Längen und Werte im Inneren mit neu gerechneter Prüfsumme (kein Absturz, bei `false` ist die Sitzung unverändert), ein Spielstand einer anderen Heldenklasse (abgelehnt). `savegame_music` (mit Spieldaten): `PlayMusic` ist die laufende Musik, `PlayJingle` nicht; sie übersteht Speichern und Laden; ein Puffer ohne `MUSI` lädt weiter und lässt die Musik der frischen Sitzung stehen. `savegame_header_rejects` (ohne Spieldaten): leerer Puffer, Müll, fremde Version, abgeschnittene und überlange Köpfe.

## Auto-Save der Engine

Stand 09.12.2026, Karte 3343. Ein modernes Extra, das es im Original nicht gibt; es gilt **nie im Original-Modus** (auch nicht unter dem Autopiloten, im Hintergrundmodus und als Gast im Mehrspieler). Code: `engine/flow/autosave.h/.cpp` (Zeitgeber, Kampfaufschub, Rotation, ohne Fenster und Sitzung, headless getestet in `tests/test_autosave.cpp`), `app/autosave_play.h/.cpp` (Bedingungen eines Bildes, Aufruf des Speicherns), in `app/game_shell.cpp` nur `autosave_frame` und die Taste F6.

- **Plätze:** `flow/save_store.h` reserviert die eigenen Plätze 90 bis 99 (`kAutoSaveFirstSlot`) für den Auto-Save. Benutzt werden die obersten N (Einstellung `autosave_slots`, 1 bis 10, Vorgabe 3: GAME97.RSG bis GAME99.RSG). Platz 0 (F9, `QUICKSAVE`) und die manuellen Stände fasst er nie an. Dafür sucht `SaveStore::free_slot` (leere Zeile im Fenster der Spielstände und der Befehl `AutoSave` der Quests, der "den ersten freien Platz" nimmt) nur noch in 1 bis 89; sein Verhalten sonst bleibt. Die Grenze "Platz 0 bis 99" (`flow/script.cpp`, `SaveStore::list`) bleibt; das Fenster der Spielstände zeigt die Auto-Saves als gewöhnliche Zeilen (Name `Autosave HH:MM`) und lässt sie laden, überschreiben und löschen. Wird `autosave_slots` kleiner, bleiben die Dateien darüber als gewöhnliche Stände liegen und werden nicht mehr beschrieben.
- **Startschalter `-autosave-minutes M`** (Launcher: Reiter Try): Abstand in Minuten (ab 0,05) nur für diesen Lauf, schaltet den Auto-Save dafür an, ohne die `sacred.ini` zu ändern (`GameShell::autosave_frame`); Try-Zeile `autosave` in `tools/try.txt`.
- **Rotation (`Autosave::pick_slot`):** der erste freie der N Plätze, sonst der mit dem ältesten Zeitpunkt im Kopf, bei Gleichstand der niedrigere.
- **Zeitgeber:** zählt aktive Spielzeit (`flow::State::Playing`, kein Fenster mit Gegenständen, keine Weltkarte, kein Questbuch, kein internes Menü, kein Ladevorgang), ein Bild höchstens 1 s. Nach `autosave_minutes` (1 bis 60, Vorgabe 5) wird gespeichert, sobald das geht: Sitzung geladen, Held lebt, nichts offen. Jede andere Speicherung (F9, Fenster der Spielstände, `AutoSave` der Quests, Skriptschritt `save`) setzt ihn zurück (`SavePlay::writes`), ebenso eine neue Sitzung.
- **Kampfaufschub (`autosave_wait_combat`, Vorgabe an):** `flow::hero_in_combat`: der Held schlägt oder läuft zum Ziel, steht in Kampfhaltung (`HeroFight::fight_until`, 2 s nach Schlag oder Treffer) oder ein beteiligter Gegner (`FoeSurvey::engaged`, `top_fighting`) ist da. Nicht `FoeSurvey::threat`: das gilt für jeden Feind im Umkreis von 800 Pixeln und hielte den Auto-Save im Lager auf. Gespeichert wird 3 s nach dem Kampfende (`kAutosaveCombatQuiet`), spätestens 180 s nach dem Ablauf des Abstands (`kAutosaveMaxWait`), auch mitten im Kampf. Die Zahlen 3 s und 180 s sind eigene Festlegungen (vermutet, kein Wert des Originals).
- **Jetzt speichern:** F6 und die Zeile im Reiter Spiel des internen Menüs, sofort und auch im Kampf, in den nächsten Platz der Rotation. F6 gilt nicht, wenn F6 die Taste des internen Menüs ist (`menu_key`, die Zeile im Menü geht dann weiter).
- **Schreiben:** `SaveStore::write` schreibt in `GAMEnn.RSG.tmp` und benennt dann um (`MoveFileEx` mit `MOVEFILE_REPLACE_EXISTING` und `MOVEFILE_WRITE_THROUGH`); scheitert das, wird die Hilfsdatei gelöscht. Ein Abbruch lässt den alten Stand ganz (`autosave_atomic_write`: halbe Hilfsdatei, gescheitertes Schreiben). Das gilt für alle Stände der Engine, nicht nur für den Auto-Save. Scheitert der Auto-Save, versucht er es nach 10 s noch einmal.
- **Nicht dasselbe wie die Option "Autosave" des Originals:** sie heißt in der `sacred.ini` `autosave` (Optionsfenster, `AUTOSAVE` der `Settings.cfg`) und schaltet nur den Befehl 121 `AutoSave` der Quests (`docs/module-script.md`), der in den ersten freien Platz speichert. Das bleibt unverändert; im Launcher und im Menü heißt sie jetzt "Quest save points (original Autosave)". Der Auto-Save der Engine hat eigene Schlüssel: `modern_autosave`, `autosave_minutes`, `autosave_slots`, `autosave_wait_combat`.
- **Nicht gebaut:** Meldung am Bildschirm (nur Log und die Statuszeile des Menüs), Schreiben im Hintergrund (der Zustand wird im Hauptfaden geschrieben), die Zeit bis zum nächsten Auto-Save zeigt das Menü nur nach "Jetzt speichern". Beim Speichern mit offenem Schmied legt `SavePlay::save` die Gegenstände von der Werkbank zurück in den Rucksack (`end_smith`); deshalb speichert der Auto-Save bei offenem Fenster nie.

## Gemeinsame Truhe aller Helden (Karte 3349)

Stand 09.12.2026. Ein modernes Extra, das es im Original nicht gibt (dort hat nur jeder Held seine Truhe im Spielstand); es gilt **nie im Original-Modus**, nie unter dem Autopiloten (der keine `sacred.ini` liest) und nie als Gast im Mehrspieler (`game::shared_chest_active`, getestet). Code: `engine/game/shared_chest.h/.cpp` (Datei und Inhalt, ohne Fenster und Sitzung), `engine/game/shared_chest_move.h/.cpp` (Verschieben), `engine/hud/shared_chest_window.h/.cpp` (Fenster, `docs/module-hud.md`), `app/shared_chest_play.h/.cpp` (Anschluss an Sitzung und Spielstände). Tests (alle ohne Spieldaten außer dem Fenster): `shared_chest_format_roundtrip`, `shared_chest_file_roundtrip`, `shared_chest_damaged` (jede abgeschnittene Fassung, gekipptes Bit, überzähliges Byte, Datei zur Seite gelegt), `shared_chest_full_and_gate` (Raster voll, Original-Modus, Autopilot und Gast nie) in `tests/test_shared_chest.cpp`; `shared_chest_deposit_abort_each_step`, `shared_chest_withdraw_abort_each_step`, `shared_chest_failed_writes`, `shared_chest_move_rules` in `tests/test_shared_chest_move.cpp`; `shared_chest_setting_and_menu` in `tests/test_shared_chest_setting.cpp`; `shared_chest_window_flow` (mit Spieldaten) in `tests/test_shared_chest_window.cpp`.

### Datei `shared_chest.rsc`

Liegt im Ordner der `sacred.ini` (`-ini` gilt also mit). Eigenes Format, kein Format des Originals (eigene Festlegung): little-endian, Schreiber und Leser von `game/save_io.h`.

| Feld | Inhalt |
|---|---|
| Kennung, Version | `RSCH`, u32 1 |
| Raster | u32 Breite 20, u32 Höhe 8 (wie der Rucksack, `rules::InventoryGrid::kBackpack*`: so passt das Fenster über den Rucksack, dessen Reiter bei 352 beginnen; ein Gegenstand belegt Breite x Höhe Zellen wie dort. Der zweite Behälter der Heldenvorlagen, 20 x 10, hätte nicht darüber gepasst) |
| nächste Seriennummer, Zahl | u32, u32 |
| je Gegenstand | u32 Seriennummer, i32 x, i32 y (obere linke Zelle), der Gegenstand wie im Spielstand (`write_item`, Kennung 0, gesockelte Wertesätze, Namensschlüssel) |
| Prüfsumme | u32 CRC-32 über alles davor (`save_crc32`) |

`write_item`, `read_item` und `kItemMin` stehen dafür jetzt in `game/save_io.h` (vorher privat in `game/savegame.cpp`); der Spielstand schreibt unverändert dieselben Bytes. Der Leser prüft Kennung, Version, Raster, Prüfsumme, jede Länge gegen die Restbytes, doppelte oder fehlende Seriennummern, Überlappung und Lage im Raster, und Bytes über das Ende; jede abgeschnittene Fassung wird abgelehnt (Test `shared_chest_damaged`).

**Seriennummer.** Jeder eingelegte Gegenstand bekommt beim Einlegen die nächste Nummer der Datei (ab 1) und behält sie, bis er entnommen wird; sie wird nie wiederverwendet. Die Kennung im Rucksack (`InventoryItem::id`) gehört dem Helden und zählt in der Truhe nicht (Wert 0); bei der Entnahme vergibt der Rucksack eine neue (`restore` lehnt doppelte Kennungen ab).

**Schreiben** wie `SaveStore::write`: Hilfsdatei `.tmp`, dann `MoveFileEx` mit `MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH`; scheitert es, bleibt die alte Datei. **Beschädigte Datei** (abgeschnitten, Prüfsumme, fremde Version): sie wird nie überschrieben, sondern nach `shared_chest.rsc.defekt` umbenannt, die Truhe ist leer, das Menü meldet es.

### Verschieben ohne Verlust (Reihenfolge)

Quelle: Issue 9 von kirides/sacred-bild (nur gelesen, kein Code übernommen): die Entnahme muss atomar sein, damit ein Absturz zwischen Entnehmen und Speichern keinen Gegenstand verdoppelt oder verliert. Die Platte kennt hier zwei Dateien (die Truhe und den Spielstand des Helden), die sich nicht in einem Schritt schreiben lassen. Die Reihenfolge in `chest_deposit` und `chest_withdraw` ist deshalb so gewählt, dass nach einem Abbruch an jeder Stelle der Gegenstand **mindestens einmal** auf der Platte steht; zweimal ist möglich, null Mal nicht. Verlust ist für ein Einzelspiel schlimmer als Verdoppelung, deshalb schreibt zuerst, wer den Gegenstand aufnimmt:

| Vorgang | Schritt 1 | Schritt 2 | Schritt 3 |
|---|---|---|---|
| Einlegen (Held in Truhe) | Truhendatei mit dem Gegenstand schreiben | aus dem Rucksack nehmen (nur im Speicher) | Spielstand des Helden schreiben |
| Entnehmen (Truhe in Held) | in den Rucksack legen (nur im Speicher) | Spielstand des Helden schreiben | Truhendatei ohne den Gegenstand schreiben |

Abbruch vor dem ersten Schreiben: alles beim Alten. Abbruch zwischen den beiden Schreibvorgängen: der Gegenstand steht in der Truhe und im Stand des Helden, also doppelt, nie verloren. Nach dem zweiten Schreiben ist er einmal da. Scheitert ein Schreiben ohne Absturz: Einlegen Schritt 1 gescheitert gibt `ChestNotWritten` und ändert nichts; Einlegen Schritt 3 gescheitert gibt `HeroNotSaved` (der Gegenstand ist schon in der Truhe, der Held soll von Hand speichern; bis dahin steht er im alten Stand noch im Rucksack, also doppelt); Entnehmen Schritt 2 gescheitert legt den Gegenstand wieder aus dem Rucksack, die Truhe wurde noch nicht angefasst (`HeroNotSaved`); Entnehmen Schritt 3 gescheitert gibt `ChestNotWritten`, der Gegenstand ist beim Helden und im gespeicherten Stand, die Truhe merkt sich die Änderung (`dirty()`) und schreibt beim nächsten Vorgang und beim nächsten Öffnen erneut. Die Tests brechen nach jedem Schreibvorgang und davor ab und zählen die Platte (`shared_chest_deposit_abort_each_step`, `shared_chest_withdraw_abort_each_step`, `shared_chest_failed_writes`); jedes Mal steht der Gegenstand 1- oder 2-mal da.

**Der Spielstand des Helden** ist hier ein Stand der Sitzung im Format `GAMEnn.RSG` (die Engine kennt keine eigene Heldendatei, jeder Stand ist ein Schnappschuss der ganzen Sitzung). Er geht in den nächsten Platz der Rotation des Auto-Saves (`flow::Autosave::pick_slot`, Plätze 90 bis 99, Name `Autosave HH:MM`), nie in einen manuellen Platz oder den Schnellspeicher: die Stände des Spielers bleiben, wie sie sind. Preis: jeder Klick in die Truhe schreibt einen vollständigen Stand (wie F6).

### Offen und Grenzen

- **Seriennummer im Spielstand und Bereinigung nach einem Absturz: nicht gebaut.** Die Karte wünscht eine Zeile "in Bewegung" im Spielstand, mit der ein Doppel beim nächsten Laden erkannt und bereinigt wird. Sie ist nicht klein: der Stand, der die Zeile tragen müsste, ist beim Einlegen gerade der, der beim Absturz nicht geschrieben wurde; es bräuchte einen dritten Schreibvorgang vor dem Verschieben, dazu ein Feld an `InventoryItem` samt neuer Version des Spielstandformats. Heute bleibt es beim Doppel, das der Spieler selbst entfernt.
- **Ältere Stände.** Die Truhe gehört dem Konto, die Stände den Plätzen. Wer nach dem Einlegen einen älteren Stand lädt, in dem der Gegenstand noch im Rucksack liegt, hat ihn doppelt; wer nach dem Entnehmen einen älteren Stand lädt, in dem er noch in der Truhe lag, hat ihn **verloren** (die Truhe hat ihn nicht mehr, der alte Stand auch nicht). Das ist keine Frage der Reihenfolge, sondern der Trennung von Truhe und Stand; gelöst nur mit dem Eintrag der Seriennummer im Stand (siehe oben).
- Zwei laufende Spiele gleichzeitig: jedes liest die Datei beim Öffnen und schreibt den ganzen Inhalt; wer zuletzt schreibt, gewinnt (kein Sperren der Datei).
- Nur Gegenstände aus dem Rucksack oder vom Zeiger; getragene bleiben am Helden. Das Gold bleibt beim Helden.
- Gegenstände mit eigenem Zustand außerhalb von `InventoryItem` gibt es in der Engine nicht (Wertesatz, gesockelte Wertesätze und Namensschlüssel sind der ganze Gegenstand).

## Spielstände des Originals

Stand 07.12.2026, Karte 3414. `gamedata/original_save.h` liest `Save/GAMEnn.PAK` (Version 27, GOG 2.28), `game/original_load.h` wendet den Stand auf eine frisch geladene Sitzung derselben Heldenklasse an. Die Dateien werden nur gelesen: nie überschrieben, nie gelöscht. Abschnittsnamen und Hinweise zum Aufbau stammen zuerst aus OpenSacred `docs/re/saves.md`; was hier als belegt steht, ist an der Exe (capstone) oder an den Testständen nachgeprüft.

### Liste und Laden

- Die Engine sucht `GAME00.PAK` bis `GAME511.PAK` im Ordner `Save` des Spielverzeichnisses (`-original-saves <ordner>` für Läufe mit Kopien). Sie stehen hinter den eigenen Ständen; `GAME00.PAK` steht im Kasten des Schnellspeichers, solange es keinen eigenen gibt, und F8 lädt ihn dann.
- Name, Datum und Bild kommen aus der Datei; die Datumszeile gleicht der des Originals (Bild `saves-run/s06-save-voll`: "Date 12/6/2026 - Time 22:03").
- Löschen ist für diese Zeilen gesperrt, Speichern auf eine solche Zeile legt einen neuen eigenen Stand im ersten freien Platz an.
- Plätze 1000 + n in der Liste sind `GAMEnn.PAK` (`flow/save_store.h`; auch `-load 1001` und der Skriptbefehl `load 1001`).

### Behälter

Derselbe wie bei den Heldendateien (`gamedata/am_container.h`): Kennung `AMS`, Version 27, u32 64 bei +4, ab `0x100` je Platz {Kennung, Offset, Größe}. Gepackte Abschnitte beginnen mit `0xBAADC0DE` und der gepackten Länge, dann 24 Nullen und zlib; sie tragen eine andere Kennung als ihre ungepackte Form (Tabelle `0x891EDC`, Packer `0x607520`: `8E`→`A0`, `91`→`A1`, `96`→`A2`, in den Heldendateien `C0`→`C7`, `C2`→`C8`, `C1`→`CA`, `C6`→`CB`, `CC`→`CD`). Bei ungepackten Abschnitten stimmt die Größe im Verzeichnis nicht immer (`92` und `9B` stehen mit 0 darin), es gilt die Strecke bis zum nächsten Offset.

Kopf nach dem Schreiber `cEngine::save` (`0x619BF0`, Felder `0x61A495` bis `0x61A7CF`), alle Felder u32:

| Offset | Inhalt |
|---|---|
| `0x14` | Heldenklasse |
| `0x24` | Feldzug: 2 Ancaria, 3 Unterwelt |
| `0x2C` | Mehrspieler |
| `0x48` bis `0x58` | Spielkalender: Jahr, Monat, Tag, Stunde, Minute |
| `0x5C` bis `0x78` | Uhr des Rechners: Jahr, Monat, Tag, Wochentag, Stunde, Minute, Sekunde, Millisekunde |
| `0x7C` | Marke `0xBAADF00D` |
| `0x84` | Schwierigkeit (0 Bronze) |
| `0xE8` bis `0xFC` | Summen über die Bytes ab `0x100`, siehe "Spielstände des Originals schreiben" |

### Gelesene Abschnitte

| Kennung | Inhalt | Beleg |
|---|---|---|
| `83` | Name, 64 Byte, Windows-1252 (Codepage vermutet) | Stände |
| `93` | Bild 128 x 96, A4R4G4B4, Zeilen von oben (`0x613670`) | Stände |
| `C3` | Übersicht wie in den Heldendateien | Stände |
| `80` | Engine; u32 bei +10 ist das gesteuerte Objekt (`+0x13C`) | `0x61AA58` bis `0x61AAB4` |
| `A0` | alle Objekte (`0x602300`): u32 `0x80`, u32 Zahl der Plätze, je Platz u32 Kategorie (0 leer) und bei Objekten `0xBAADBEEF`, der Satz, `0xDEADC0DE`. Die Satzlänge steht nicht dabei: der Leser sucht die Marken `0xBAADBEEF 0xFEEDF00D` | Exe, Stände |
| `8D` | u32 32, je Behälter `0xDEADC0DE` und 4.444 Byte wie `0xCA` (`0x5DEFA0`); Behälter 1 ist der Rucksack, 17 der zweite | Exe, Stände |
| `98` | nur mit Gegenstand am Mauszeiger: u32 Art (1 Gegenstand), Kategorie, Objektkennung, Typ | ein Stand |
| `A1` | Queststand (`0x465690`) | Exe, Stände |

Satz eines Objekts, Stellen ab der Marke `0xFEEDF00D` (`cObject` `0x449AA0`, `cObject3D` `0x44FC50`): +10 Kennung (u32), +14 Typ, +24 x und +28 y (i32, Welteinheiten), +32 Ebene, +51 Namensschlüssel, +79 Richtung (drei floats, Länge beliebig). Die Kreatur ab 16 Byte vor der Marke hat den Aufbau von `0xC7` (`module-gamedata.md`): Ausrüstung bei 435, Werte ab 961 (`0x585260`, `cCreature +0x3A8`; zuerst `0x18` Byte ab Werte `+0x128`: bei 969 das höchste Leben `+0x4D4`, bei 973 das Leben `+0x4D8`), Klasse, Erfahrung, Attribute, Fertigkeiten, Gold, Stufe, Künste. Ein Item hat den Aufbau der Items in `0xC8` ohne den Typ vor der Marke.

Queststand: `0xFEEDF00D` (bei als Betrüger erkannten Helden `0xFEA4FEA4`), `0x12341234`, drei u32, dann je nach einer Marke `0x12341234` die Tabellen von `Vectoren.bin` mit ihrem Laufzeitstand: Funktionen zu 84 Byte ("erledigt" bei `+0x50`) und Quests zu 292 Byte (Flags bei `+0x120`). Nach den Regionen (variabel, übersprungen) folgen Marke, `0x2000` Byte, Tabelle zu 4, `0xA00` Byte, Dialoge zu 80, DefPos zu 100, Tabellen zu 8, 60 und 88, Marke, Tabelle zu 128, dann die Variablen zu 36 Byte (Name[32], i32) (`0x4660AD` bis `0x466312`).

### Die Welt (Karte 3540)

Satz eines Objekts, weiter ab der Marke `0xFEEDF00D` (`0x449AA0`): davor `0xBAADBEEF` und die Kategorie (u32), +18 Flags (`+0x14`), +22 Sektorkennung (u16), +45 Nummer des Auslösers (`+0x34`). Ein Objekt mit x = y = 0 ist nicht in der Welt (getragen), Bit `0x10` der Flags heißt zerstört.

| Was | Im Stand | Beleg |
|---|---|---|
| Behälter geleert | Kategorie 4, Flags Bit `0x4000` (`cChest3D`; Abfrage `0x5CA430`) | Stände: Truhe und Fass nach dem Öffnen, davor keiner. Die Stadttruhe 5200 ist ausgenommen |
| Gegenstand am Boden | Item mit Lage und ohne die Bits `0x603` der Flags (getragen: `0x2`, `0x200`, `0x400`; Zierde aus Skripten: `0x1`, `0x200`) | acht Stände: genau Flügel, Rune, abgelegter Trank und Goldhaufen, nach dem Aufheben nicht mehr |
| Goldmenge | `price` im Wertesatz des Haufens | Stand 52, das Original zeigt nach dem Aufheben "Gold 52" |
| Kreatur | Kreaturstrom wie beim Helden: Seite bei 511 (`+0x1F0`), Flagwort bei 515, Leben bei 973; Plätze bei 435 | 427 von 464 Flagworten gleich der frischen Sitzung, der Rest nur in den Bits `0x480000` |
| Getötete Kreatur | fehlt in der Objekttabelle (oder Leben 0) | der getötete Räuber (Objekt 705) fehlt im Stand danach |
| Auslöser | Abschnitt `81` (`0x63B580`): `0xFACEDEAD`, 256 Byte, u32 Zahl, je 20 Byte (`0x4165A0`: `0xDEAFFEED`, u32, u16 `+0x04`, u16 Zustand `+0x0A`, u32 Objekt, u32 Schlüssel). Zustand Bit 0 offen, Bit 15 gesperrt | Truhe, Fass und Haustür 0 vor, 1 nach dem Öffnen |
| Sektoren | dahinter `0xDEADC0DE`, u32 Länge der Tabelle (6.051), je Sektorkennung (`sectors.keyx +0x24`) ab 1, Platz 0 fehlt (`0x623240`): Flags `+0x30`, 128 Byte, u32, u32 n, n Auslöseflächen zu 76 Byte, nur bei behaltenen Kreaturen `0x01234321`, Alter, k, k × 48 Byte. Bit `0x400`: `Init` gelaufen (`0x626130`), Bit `0x800`: um den Helden, Bit `0x20000`: betreten. Die 128 Byte sind die aufgedeckte Karte des Sektors (`module-hud.md` "Karten") | 6.050 Sätze, dahinter die Zahl 8 des nächsten Teils; `0x800` an genau den 9 Sektoren um den Helden, auch nach seinem Weg in den Nachbarsektor |
| Auslöseflächen | die n Sätze je Sektor: u16 x, y, Ebene der unteren Ecke, u16 x, y der oberen, 2 Byte unbekannt (ändern sich zwischen Ständen), Name[64] | an den Ständen abgelesen (nicht an der Exe): `GAME01.PAK` 615 Sätze, jede Ecke innerhalb eines Sektors; alle in Name und Ecken wie in der frischen Sitzung. Nur der Sitzung gehören 14 Flächen `TT_*` der Spieltipps: das Skript `TT_KEINEMEHR` ("keine Tipps mehr") löscht sie mit `DelBaseTrigger`, der Stand führt also die Wahl des Spielers |
| Dialoge | Dialogtabelle im Queststand (Sätze zu 80): Name bei +4, Bild bei +`0x48`, Kreatur (Objektkennung) bei +`0x4C` | 144 Kreaturen wie in der frischen Sitzung, keine mit anderem Dialog; nach dem Gespräch führt die Novizin `auftrag09` statt `auftrag10` |
| Funktionen der Kreaturen | hinter dem Questbuch (`0x46655D` bis `0x466B29`): Tabelle zu 24 Byte mit je zwei Listen zu 44 und 4, vier Zuordnungen (Schlüssel und Liste zu 8; Paare zu 8; Schlüssel und Liste zu 4; Schlüssel und Liste zu 32), dann die Liste `+0x358`: höchstens 10.000 Sätze {Objektkennung, Name[64]} | neun Stände: 224 bis 227 Sätze, die sechs Räuber mit `tot1` bei den Objekten 695 bis 705, 707 mit `tot1_1` und `See:onseeall_1`; nach dem Tod von 705 fehlt sein Satz. Die erste Tabelle und die erste Zuordnung sind in allen Ständen leer, ihr Satzbau steht nur im Code |
| Questbuch | hinter den Variablen Tabellen zu 24, 72 und 8, Marke, `0x80` Byte, Tabelle zu 4, dann Einträge zu 368 Byte (im Speicher `0x174`, `0xAAD3A4`): +0 Art (3 Hauptquest), +4 Zustand (1, 2 läuft, 100 gewonnen, 101 verloren: `0x6B0908`), +8 Quest, +12 `-1` bei Kompass auf ein Objekt, +20/+24 Zielzelle, +28 Halbmesser, +32 Titel, +36 zehn Zeilen (Textkennungen mit Bit 31), +0x168 Kapitel (u16; im Speicher +0x16C, denn vor dem Titel fehlen vier Byte) | "Elesium" gewonnen und "River Pirates" laufend wie im Buch des Originals, Ziel beim Anführer der Räuber |

Anwenden (`game/original_load`, `game/original_creatures`, `interact/original_world`):

1. Für jeden Sektor mit `Init` im Stand läuft dessen `Init` auch in der Sitzung, danach die 3 x 3 um den Helden wie bisher; dann kommen Variablen und Flags noch einmal (was die `Init`s daran ändern, steckt im Stand schon).
2. Kreaturen haben auf beiden Seiten eigene Kennungen. Die des Startskripts werden über die Reihenfolge ihres Entstehens gepaart (Typ und Name; an `GAME01.PAK` 464 von 464), alle übrigen über Typ, Name und Nähe (höchstens eine Sektorbreite). Gepaarte stehen, wo sie im Stand standen, führen dessen Dialog und dessen Todes- und Sichtfunktion (ob die Sicht aussteht, sagt Bit `0x400000`); ungepaarte gehen, wo der Stand sie haben müsste; was der Stand um den Helden sonst hat (Füllungen würfelt jede Seite für sich), kommt dazu, feindlich bei den Seiten 2, 8, 9, 10, 12 und 14 (an den 464 Paaren abgelesen, 2 Ausnahmen). Passen weniger als die Hälfte der Startkreaturen (Mods), bleibt alles stehen.
3. Geleerte Behälter werden nach Typ und Zelle gemerkt (auch für Behälter, die erst später entstehen), Türen und Behälter bekommen den Zustand ihres Auslösers (gefunden über Typ und Zelle des Objekts, weil das Original Nummern führt und die Engine Namen), Gegenstände liegen an ihrem Punkt mit Werten, Namen und Sockeln, das Questbuch wird ersetzt. Was die Skripte der frischen Sitzung gelegt haben, wird dem Stand zugeordnet (gleicher Typ, ungetragen, höchstens eine Sektorbreite, die nächsten Paare zuerst); ohne Gegenstück ist es im Original aufgehoben und geht, der Name bleibt für die Bedingung 3A (`original_world_picked`, Karte 3687). Die Auslöseflächen der Sitzung werden durch die des Stands ersetzt. Ein Gegenstand mit Funktion 41 geht nur, wenn sie samt Aufrufen nichts tut als Variablen, Questbuch, Kompass, Zeichen, Meldungen, Töne und Auslöseflächen (`take_restored`, etwa die Teleporterrune `TeleporterRune43`). Sonst (Kreaturen, Behälter, Türen, Auslöser, Quests) bleibt er liegen, und erneutes Aufheben holt das nach.

### Was in die Sitzung kommt

Held mit Stufe, Erfahrung, Gold, Attributpunkten (verteilt und frei), Fertigkeiten, Fertigkeitspunkten, noch zu lernenden Fertigkeiten (`0xC7` @1049), Kampfkünsten, Leben, Rucksack in seinen Zellen, Ausrüstung, Gegenstand am Zeiger, gesockelten Werten und Namen; Lage auf dem Punkt genau, Ebene, Blickrichtung; Uhrzeit des Spielkalenders; Questflags, erledigte Funktionen und Skriptvariablen (nur wenn Zahl und Kennungen zum Skriptbaum passen). Erledigte Funktionen werden nur dazugenommen: dass `+0x50` auch im Stand "erledigt" heißt, folgt daraus, dass die Tabelle roh geschrieben wird (`0x465E0C`), in keinem Stand und in keiner frischen Sitzung ist aber eine gesetzt. Die Sektoren um den Helden laufen danach wie nach einem Teleport. Die Waffen der Waffensätze 2 bis 5 liegen im Rucksack, wie bei den Heldendateien (`abweichungen.md`). Das Fenster zum Spielbeginn, das die frische Sitzung öffnet, wird verworfen.

Dazu die Welt nach der Tabelle oben: getötete und bewegte Kreaturen, Dialoge, geleerte Truhen und Fässer, Gegenstände und Gold am Boden, Türen, Questbuch mit Kompass.

### Was fehlt

- Leichen (ein Toter verschwindet), Wunden der Kreaturen (sie stehen mit vollem Leben da), ihr laufendes Verhalten und ihr Weg, Gefolge als Gefolge. Verwandlungen und Seitenwechsel durch Skripte nach dem Start bei den gepaarten Kreaturen.
- Füllungen verlassener Sektoren, die das Original noch 300 s behält: sie werden neu gewürfelt.
- Teleporter und Heimatpunkt des Helden: der Import liest beides nicht. Die Exe führt die Freischaltungen als Wort am Helden (`portals[%x]` in den Meldungen zu `saveHero` und `loadHero`, `0x95D81C` und `0x95DA34`); die Stelle im Stand ist nicht gesucht.
- Auslöser ohne Objekt (Tore, die nur Skripte schalten; der Stand führt sie nur mit Nummern, die Namensschlüssel sind 0), Gebäudezustände, Verstecke und Klickflächen.
- Liegende Gegenstände, die erst eine andere Funktion in die Welt gelegt hat (etwa eine fallen gelassene Rune), bekommen Name und Funktion 41 aus dem ersten `CreateObj` mit demselben Namensschlüssel und Typ (`original_world_dropped_rune`). Ohne Namen bleibt ein solcher Gegenstand ohne Funktion.
- Die Drehung liegender Gegenstände (sie liegen flach). Behälter, die erst später entstehen und deren Zelle in der Engine anders liegt als im Original.
- DefPos, Zeitgeber der Skripte.
- Statistik (getötete Gegner, Spielzeit, Siege), Wetter, Tag des Kalenders, Partikel.
- Leiste: Plätze der Kampfkünste, gewählter Waffensatz, Combos, Kunst der rechten Taste; der zweite Behälter (17).
- Das Pferd: ein berittener Held steht zu Fuß. Dass der Platz 18 des Pferds den Reiter nennt, ist aus OpenSacred `horses.md` übernommen und an keinem Stand geprüft (sonst zählt die Kreatur vom Typ der Heldenklasse). Ungeprüft ist auch die Nachtgestalt der Vampirin: Typ 7 im Kopf oder Objekt zählt als Klasse 6.
- Andere Versionen als 27 und Stände mit Mods, deren Skripttabellen abweichen (dann ohne Queststand).

### Die Teststände

Unter `.local/oracle/saves/` (nie einchecken), vom Original unter Wine geschrieben, Seraphim, Ancaria, Bronze. `GAME01.PAK` und `GAME01-szenario.PAK`: in der Kapelle am Start (`tools/oracle/scenarios/saves.txt`). `GAME00-hand.PAK` und `GAME00-gelaufen.PAK` (`scenarios/save-state.txt`): Truhe geöffnet, "Sparkling Wings of the Menial" aufgehoben (Platz 17, Typ 2149), im ersten ein Trank am Mauszeiger vor der Truhe, im zweiten der Trank in Zelle (6, 3) und die Heldin nach rechts gelaufen (Bilder unter `~/.claude/screenshots/re-sacredgold/3414/orakel-*`). Lage, Richtung, Rucksack, Ausrüstung und Zeiger stimmen mit den Bildern überein (`original_save_files`, `original_save_into_session`).

Zur Welt (`scenarios/save-world.txt`, ein Lauf, in dieser Folge): `GAME00-boden.PAK` (Truhe offen, Flügel und Rune liegen), `GAME00-quest.PAK` (dazu mit der Novizin geredet), `GAME00-kampf.PAK` (Flügel aufgehoben, ein Räuber getötet), `GAME00-gold.PAK` (Trank abgelegt, Fass geöffnet, 52 Gold liegen), `GAME00-tuer.PAK` (Gold aufgehoben, Haustür im Süden offen). Bilder `~/.claude/screenshots/re-sacredgold/3414/orakel-welt-*`, geprüft in `tests/test_original_world.cpp`.

Gegenprobe: Von 686 Variablen und 602 Questflags des Stands stimmen 684 und 596 mit dem überein, was die Engine beim Spielbeginn selbst berechnet. Die Unterschiede sind die Variable `Tutorial` (im Lauf übersprungen), ein Pool und die Quests, die er einrichtet.

An den Ständen belegt (seit Karte 3707, `original_save_write_files`): Erfahrung 993 (50 in `GAME00-kampf`, `-gold` und `-tuer`, nach dem getöteten Räuber, sonst 0) und Gold 1051 (52 in `GAME00-tuer` nach dem Aufheben des Haufens, sonst 0). Nicht an einem Spielstand geprüft: Stufen über 1 und verteilte Attribute (derselbe Kreaturstrom ist an `hero06.pax` und `hero07.pax` belegt), Leben unter dem Höchstwert (nur die Stellen aus der Exe), Unterwelt, Silber und höher, erledigte Funktionen (in allen Ständen keine).

Das neue Spiel des Originals hat 0 Gold (Statistikfenster im Orakel und alle vier Stände, `original_save_files`), obwohl die Heldenvorlagen 5.000 tragen (Feld `cCreature +0x3EE`, `0xC7` @1051; Setzer `0x57FD80` addieren, `0x580110` setzen). Die Engine gibt einem neuen Helden darum kein Gold; Heldendateien und Spielstände behalten ihres. Nicht gefunden: die Stelle der Exe, die das Gold der Vorlage verwirft. Belegt nur für die Seraphim in der Kampagne, für andere Klassen und den Mehrspieler übernommen.

## Spielstände des Originals schreiben

Stand 09.12.2026, Karte 3707. `gamedata/original_save_write.h` baut aus den Bytes eines Spielstands des Originals (dem Grundstand) einen neuen: die bekannten Felder werden an ihrer Stelle ersetzt, alles andere bleibt Byte für Byte. `game/original_export.h` füllt die Änderung aus einer laufenden Sitzung, `app/save_play` ruft beides nach jedem eigenen Speichern (F9, Fenster der Spielstände, `AutoSave`).

Warum nur über einen Grundstand: der Objektabschnitt `0x8E` (gepackt `0xA0`) führt jede Kreatur und jedes Ding der Welt mit Zustand von KI, Modell, Weg, Skriptwarteschlange und Folgern (OpenSacred `saves.md`, "A creature's record": Satz von `cCreature` `0x54B3D0` mit rund 1.200 Byte und mehr), dazu kommen Partikel (`0x96`), Blut (`0x94`), Ansichten (`0x82`), Wetter (`0x92`) und Statistik (`0x9B`). Die Engine führt davon nur einen Teil; ein Stand von Grund auf wäre in den Teilen, die sie nicht kennt, erfunden. Die Engine schreibt deshalb nur, solange die Sitzung aus einem Stand des Originals geladen wurde (`SavePlay` merkt sich dessen Bytes); bei einem neuen Spiel oder aus einem eigenen Stand (`RSG`) geladen entsteht keine Datei. Offen: ein Grundstand aus den Heldenvorlagen und dem Startskript, wenn jemand die fehlenden Teile belegt.

Ziel ist `save/original/GAMEnn.PAK` neben der Exe, `nn` der Platz des eigenen Stands. In den Ordner `Save` des Spiels schreibt die Engine nie (Einstellung `export_original_saves` in `sacred.ini`, Vorgabe 1, im Launcher auf der Seite Game; 0 schreibt keine Kopie). Wer eine Kopie im Original laden will, kopiert sie von Hand.

### Belegt

| Was | Beleg |
|---|---|
| Abschnitte liegen lückenlos ab `0x400` in Platzreihenfolge, das Verzeichnis führt Offset und Größe | alle 9 Teststände; der Schreiber erzeugt aus dem Leseergebnis ohne Änderung dieselbe Datei Byte für Byte (`original_save_write_files`) |
| Kopfsummen `0xE8` bis `0xFC` über die Bytes ab `0x100` | Schreiber `0x61B2D8` bis `0x61B37D`; an allen 9 Ständen nachgerechnet: `0xE8` Xor der vierfach wiederholten Bytes ab `0xABCD1234`, `0xEC` Xor der Bytes, `0xF0` Summe ab `0x1234ABCD`, `0xF4` = `0xEC` xor `0xF0`, `0xFC` = `0xF8` xor `0xEC`. `0xF8` ist eine Zahl aus einem Aufruf von `0x849B40` mit Gleitkommarechnung (`0x61B34B`, vermutlich `rand()`) und bleibt, wie der Grundstand sie hat |
| Der Lader prüft die Summen nicht | `0x61B7E9` bis `0x61B81B` rechnet sie über die Bytes ab `0x100`, danach überschreibt `0x61B81B` das Xor (`edi`) und `0x61BBDF` die Summe (`ebp`), nie ein Vergleich (Disassemblat von `0x61B6F0` bis `0x61CA78` durchsucht). Gilt nur, solange die Rechnung Teil der Datei ist; die Summen werden trotzdem neu gerechnet |
| Gepackte Abschnitte: `0xBAADC0DE`, gepackte Länge, 24 Nullbytes, zlib-Strom, im Verzeichnis die entpackte Länge | Packer `0x607520` (`compress2` mit Stufe 9 bei `0x6075C3`, Kopf aus 7 Worten bei `0x607581`), Entpacker `0x607640` (Aufruf von `0x66E160` mit Ziel, Länge, Quelle und gepackter Länge, vermutlich zlib `uncompress`, nicht weiter gelesen); Köpfe von `0xA0`, `0xA1` und `0xA2` in drei Ständen mit 24 Nullbytes |
| Klartext `0x95` (256 Byte UTF-16): `Date[%2d/%2d/%4d] Time[%2d.%2d]` und Zeilenvorschub | Formatzeichenkette `0x95F550` bei `0x61A89A`, Inhalt in `GAME01.PAK` ("Date[14/ 2/1370] Time[ 8.30]") |
| Kalender `0x8B` (34 Byte): u32 `0x38`, f32 24,0, u32 Jahr, u16 Monat, Tag, Stunde, Minute, Sekunde, f32, u32 0, `0xDEADC0DE` | `0x417850`; Jahr, Monat, Tag, Stunde, Minute stehen in `GAME01.PAK` wie im Kopf (14.2.1370, 08:30). Die Gleitkommazahl bei +22 folgt der Uhr nicht (in den 9 Ständen 0,08 bis 0,87 bei Uhrzeiten von 08:18 bis 18:23, auch die Sekunde schwankt) und bleibt, wie sie ist; die Uhr des Spiels steht damit in den Wörtern Stunde und Minute (Annahme: der Lader liest `0x8B` für die Uhr, der Kopf dient nur der Liste) |

### Was geschrieben wird

Nur an festen Stellen, die der Leser schon belegt hat (Satzlängen und Kennungen ändern sich nie):

- Kopf: Spielkalender (`0x48` bis `0x58`), Uhr des Rechners (`0x5C` bis `0x78`, Wochentag bei `0x68`), Name `0x83`, Beschreibung `0x95`, Kalender `0x8B`, Bild `0x93` (128 x 96, A4R4G4B4), Übersicht `0xC3` (Stufe).
- Held im Objektabschnitt (Strom ab 16 Byte vor der Marke, Stellen wie `parse_hero_stats`): höchstes Leben 969, Leben 973, Erfahrung 993, verteilte Punkte 1009, freie Attributpunkte 1016, Fertigkeitspunkte 1047, noch zu lernende Fertigkeiten 1049, Gold 1051, Stufe 1067; Lage am Helden und am gesteuerten Objekt (beritten das Pferd): Sektorkennung `+22`, x `+24`, y `+28`, Ebene `+32`, Richtung `+79` (Länge des gespeicherten Vektors bleibt).
- Queststand `0xA1`: Variablen nach Namen (nur bereits geführte), Questflags `+0x120`, erledigte Funktionen `+0x50` (nur setzen).
- Sektoren `0x81`: aufgedeckte Karte (128 Byte) und Bit `0x20000` "betreten".

### Was fehlt

- Gegenstände (Inventar `0x8D`, Sätze in `0xA0`), Fertigkeiten und Künste, gesockelte Werte: eine neue Reihenfolge oder Anzahl ändert die Satzlängen. Ein Held, der im Spiel Gegenstände gewechselt hat, hat in der Datei weiter die des Grundstands.
- Kreaturen (Lage, Leben, tot), Truhen, Türen, Auslöser, Gegenstände am Boden, Questbuch, Dialoge, Zeitgeber, Pferd, Wetter, Statistik, Partikel: die Engine ordnet ihre Kreaturen den Kennungen des Originals nur beim Laden zu (`game/original_creatures`), die Gegenrichtung gibt es nicht. Im geschriebenen Stand steht die Welt des Grundstands, der Held aber an seiner neuen Stelle.
- Ein Held, der im Grundstand mitten im Weg oder im Schlag stand, behält Ziel und Aktion (Block `+0x150` bis `+0x1A3`, Weg `+0x2ED`); er läuft dort nach dem Laden im Original weiter (Annahme).
- Tag, Monat und Jahr des Kalenders zählen nicht weiter (die Sitzung kennt nur die Uhrzeit).
- Die Flags `0x800` der Sektoren um den Helden und die Ansicht (`0x82`) bleiben die des Grundstands. Steht der Held danach in einem Sektor ohne dieses Flag, meldet der Schreiber es im Log (Annahme: die Kamera folgt dem Helden, das Original setzt sie beim Laden neu, `saves.md` "The view's point"; die Welt der Datei passt dann nur halb zur Lage).
- Questflags und erledigte Funktionen schreibt die Engine nur, wenn die Tabellen des Grundstands zum Skriptbaum passen (Zahl, Kennungen, Namen der erledigten Funktionen); mit Mods fehlen sie.

### Im Original geladen (10.12.2026)

Das Original 2.28 lädt die geschriebenen Dateien (Orakel, `tools/oracle/scenarios/save-load-engine.txt`: Datei als `Save/GAME01.PAK`, Load Game, Charakterfenster): Der Stand steht mit Name und Bild in der Liste, der Held mit Name, Stufe, Leben und Ort im Spiel. Geladen wurden Exporte aus zwei Grundständen (`GAME01.PAK`, `GAME00-tuer.PAK`).

**Offen, Gold:** Hat die Engine das Gold geändert, zeigt das Original nach dem Laden `g - g/20` (ganzzahlig). Unverändertes Gold bleibt.

| in der Datei | im Original | Grundstand |
|---|---|---|
| 60 | 57 | `GAME00-tuer` |
| 1.000 | 950 | `GAME01` |
| 4.321 | 4.105 | `GAME01` |
| 20.000 | 19.000 | `GAME01` |
| 20.052 | 19.050 | `GAME00-tuer` |
| 52 (unverändert) | 52 | `GAME00-tuer` |

Speichert das Original den geladenen Stand selbst und lädt ihn wieder (`save-resave.txt`), bleibt das Gold bei 19.000: der Abzug geschieht einmal, nicht bei jedem Laden. Die Ursache ist nicht bestimmt. Vermutet: das Original führt einen aus dem Gold abgeleiteten Wert, den der Schreiber nicht mitändert; im vom Original gespeicherten Stand steht die Zahl nur an der Stelle 1051 im Klartext. Nächster Schritt: in der Exe die Stelle suchen, die beim Laden ein Zwanzigstel abzieht.

Nicht im Original geprüft: Quests, Uhr, aufgedeckte Karte und ein Held an anderer Stelle als im Grundstand.

### Tests

`deflate_roundtrip` (Packer gegen den Entpacker), `original_save_write_identity` (künstlicher Stand ohne Spieldaten: ohne Änderung dieselbe Datei bis auf die Kopfsummen), `original_save_write_patch` (jedes Feld geändert, Leser gibt es zurück, im Objektabschnitt weicht nur der Strom des Helden ab, höchstens 12 Byte im Queststand), `original_save_write_rejects` (kaputter Grundstand, falsches Bild, unbekannte Namen), `original_save_write_files` (alle 9 Teststände des Originals: Kopfsummen wie im Original, ohne Änderung dieselbe Datei, zwei davon mit jedem Feld geändert, alle übrigen Abschnitte unverändert) und `original_save_export_session` (Stand des Originals in eine Sitzung laden, spielen, mit `make_original_edit` schreiben, wieder lesen und auf eine zweite Sitzung anwenden: Gold, Erfahrung, Stufe, Lage, Uhr und Variable stimmen). Die Fälle mit Spieldaten brauchen die Teststände unter `.local/oracle/saves` und überspringen sonst mit einer Meldung.
