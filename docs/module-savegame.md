# Spielstand der Sitzung (Schritt S7, Grundlage)

Stand 06.12.2026, GOG 2.28. `engine/game/savegame.h/.cpp` schreibt den veränderlichen Zustand einer laufenden `game::GameSession` in einen Byte-Puffer und spielt ihn in eine frisch geladene Sitzung derselben Heldenwahl zurück. Das Format ist ein eigenes (`RSG1`), kein Format des Originals; geschrieben wird immer dieses. Die Spielstände des Originals (`Save/GAMEnn.PAK`) liest die Engine seit dem 07.12.2026 (Karte 3414), siehe "Spielstände des Originals" am Ende. Seit dem 09.12.2026 (Karte 3707) schreibt sie dazu auf Wunsch eine Kopie im Format des Originals, siehe "Spielstände des Originals schreiben".

Für das eigene Format heißt "belegt": im Test `savegame_roundtrip` (`tests/test_savegame.cpp`) mit den echten Spieldaten nachgeprüft. Alles andere ist Entwurf und steht dabei.

Weitere Abschnitte in eigenen Dateien:

- [savegame/original.md](savegame/original.md): "Spielstände des Originals", "Spielstände des Originals schreiben"

Gold in the saves of the original (29.12.2026, SAC-7767): a plain u32 at the hero (`0xC7` stream + 1051), the same number in the summary `0xC3` at +256, and a second copy together with experience and level at the end of the quest state `0xA1`. The original kills a hero whose second copy differs, and the toll of that death was the twentieth missing from older exports. Offsets, addresses and the three samples: [savegame/original.md](savegame/original.md) "Gold".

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
| `CLCK` | clock of the world (f64, seconds like `TIME`), only there once the item effects 850 or 851 slowed it; without it the clock shows `TIME` |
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
| `RISE` | undead that lie before their second life (1) or have used it (2): count, then id (u32) and state (u8). Only there when one exists, older saves have none |
| `AKEY` | the arts bound to F1 to F6 (six u16, 0 none). Only there when one is bound, older saves have none |
| `BOOK` | the types of the read books in the order of reading (count, u32 each); only there once a book was read |
| `POTN` | what the hero drank and his poison: seconds left against undead and of the mentors (f64 each), seconds (f64), damage a second (f32) and gathered hundredths of damage (i32) of the poison. Only there while one of them works, older saves have none |
| `SURV` | seconds the hero has been in combat stance since his last death (f64, survival bonus, `module-rules.md`). Only there above 0, older saves start at 0 |
| `HARD` | empty; only there for a hardcore hero ("Hardcore heroes") |
| `SWLD` | Pools und Regionen der Skripte (`game/script_world.h`, Karte 3705): Rechtecke von `SetRG`, befriedete Gebiete, Einträge von `ReplaceSpawn`, Kreaturen, die `RegionChange` auslässt, und alle Pools des Interpreters, am Ende die gesetzten Questbits des Helden (Zählung und je Bit Schwierigkeit mal 160 plus Bit; fehlt in Ständen davor). Kein Pflichtabschnitt: ältere Stände behalten, was das Startskript gebaut hat |
| `SECT` | `SectorRunner`: Mittelsektor, betretene, ausstehende und initialisierte Sektoren (y * 100 + x) |
| `KEPT` | creatures that wait for the hero in left sectors (`game/kept_creatures.h`, SAC-9333): area of the last fill, per sector (y * 100 + x) whether it is held, its area and its creatures with fight level, champion mark and health. Not required: older saves keep none, their sectors fill at the next entering |
| `RKIL` | kills left until the boss of each region (`game/region_kills.h`, SAC-9334): region number (u8), kills left (u32), whether its final battle was called (bool). Not required: older saves start with full counters. The original mode does not read it |
| `MUSI` | letztes `PlayMusic` (`GameScriptHost::music`): Name (str), Kennung (u32); leer: keine. Kein Pflichtabschnitt. Der Ton liest ihn nicht mehr: das Original speichert keinen Tonzustand und setzt den Tonmanager beim Laden zurück (`0x61B89C`, `module-audio.md` "Gebietsmusik") |
| `SCEN` | Szene der Skripte: Anim- und Kinomodus, Blickpunkt, Uhr der Wartezeiten, je Kreatur ihre Warteschlange (`script_scene.h`). Kein Pflichtabschnitt: ältere Stände haben keine |
| `MAPS` | aufgedeckte Karte (`game/explored_map.h`): je Sektor Index (`y * 100 + x`), betreten, 128 Byte; Nadel der Weltkarte. Kein Pflichtabschnitt: ein älterer Stand lädt mit dem, was neu aufgedeckt wird |

Erweiterung der Interaktion (`interact/interact_save.h`), Abschnitt `INTR`: Bodengegenstände (Objektkennung, Typ, Kategorie, Gold, Stufe, Wertesatz), geleerte Behälter (Schlüssel), Dialogsymbole, Gebietsdialoge, Teleporter, Zähler des Gold-Abgleichs, Questbuch (Reihenfolge, Zustand, Titel, Zeilen, Kompassziel), alle Auslöser mit Zustand und Zellen, ihre Zellzuordnung, die Auslöseflächen je Sektor und die gebundenen Funktionen, am Ende die Lage jedes Bodengegenstands (drei Winkel; fehlt der Anhang, liegt alles ungedreht). Weitere Anhänge folgen, dann Kapitel je Quest und die Liste der Hauptquest-Gegenstände (Karte 3681; `module-interact.md`), zuletzt die aktive Hauptquest (`ActivateQuest`, Karte 3705), jeder in älteren Ständen nicht vorhanden. Der Abschnitt wird vor dem Zurückspielen der Sitzung gelesen und geprüft, damit ein Fehler nichts verändert; Bodengegenstände, deren Objekt es in der gespeicherten Population nicht gibt, fallen beim Laden weg.

The optional `OBJS` section holds pending SetObjState requests (see [door triggers](module-interact.md)). Each entry stores the object name and two script tags for lock and motion. Zero leaves that setting unchanged. Older saves have no pending entries.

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

## Hardcore heroes

SAC-9353, read in the GOG exe, no run of the original. One byte of the running game (`0x182EE50`) says that the death of the hero is for good.

| Where | Address | What |
|---|---|---|
| Hero file, summary `0xC3` +0xF3 (u8) | read `0x60667D`, written `0x6043A9` | not 0: hardcore |
| Save, summary `0xC3` +0xF3 and header +0x80 (u32) | written by `0x619BF0`, the summary through the same `0x604300` | the loader of saves `0x61B6F0` reads neither and leaves the byte as it is |
| New single player game, default start of a hero | `0x70DA7F`, `0x70E29E`, `0x70E59F` | cleared |
| Start from the hero list | `0x70E08F` | taken from the chosen hero |
| Checks against cheats | `0x465BCE`, `0x5651CA`, `0x57E668`, `0x57FE3D`, `0x5801CD`, `0x61A0DE`, `0x61CE0C` | set while they kill the hero |

Death: when the time on the ground is over, `0x541073` leaves before the way home if the byte is set. The hero stays where he fell. The toll in gold and the counter of deaths are those of any death. Once he has died, the windows take no click on his equipment (`0x6B6B4D`), his backpack (`0x6C01E7`) and the column of portraits (`0x6E1E0C`).

Ours: `HeroSummary::hardcore` goes to `HeroCharacter::hardcore()`, into our save (`HARD`) and, on export, to both places of the original. Templates hold 0, so a new hero is never hardcore. A dead hardcore hero takes no item and drinks no potion (`HeroCharacter::fallen`).

- Own decision: a save of the original sets the flag from its summary. The original would keep the value of the running program, so a hardcore hero loaded after a restart would come back to life there.
- Own decision: a save in which the hero has no health left is loaded with him lying dead. Without the flag he rises at his home after the usual time and pays no second toll. How the original goes on with such a save is not measured.
- A hero file never brings a dead hero: the original gives him full health (`0x6058A0`), ours too. The original counts his deaths (`0xC3` +0xF9) and locks his items at once, we do not read that counter.
- All saves and hero files at hand hold 0 in both places. The tests set the byte themselves.

Tests: `hero_save_hardcore_death`, `original_save_dead_hero`, `original_save_write_patch`, `hud_fallen_hero`.

## Auto-Save der Engine

Stand 09.12.2026, Karte 3343. Ein modernes Extra, das es im Original nicht gibt; es gilt **nie im Original-Modus** (auch nicht unter dem Autopiloten, im Hintergrundmodus und als Gast im Mehrspieler). Code: `engine/flow/autosave.h/.cpp` (Zeitgeber, Kampfaufschub, Rotation, ohne Fenster und Sitzung, headless getestet in `tests/test_autosave.cpp`), `app/autosave_play.h/.cpp` (Bedingungen eines Bildes, Aufruf des Speicherns), in `app/game_shell.cpp` nur `autosave_frame` und die Taste F6.

- **Slots, per hero** (SAC-9355): everything from slot 90 up belongs to the auto-save (`kAutoSaveFirstSlot`, `flow/save_store.h`; the list reads up to slot 999), manual saves and `SaveStore::free_slot` stay in 1 to 89, slot 0 is F9. Each hero rotates over its own `autosave_slots` files (1 to 10, default 3). A hero is campaign, class and name as the head of the state holds them (`flow::hero_key`, difficulty not included), so auto-saves written before this rule belong to their hero and stay readable. Two heroes of the same class and name in one campaign share their files. New files are taken in this order: 100 minus N to 99 (97 to 99 by default), then 90 up, then 100 up. The names stay `Autosave HH:MM`, the saves window shows them as ordinary rows.
- **Startschalter `-autosave-minutes M`**: Abstand in Minuten (ab 0,05) nur für diesen Lauf, schaltet den Auto-Save dafür an, ohne die `sacred.ini` zu ändern (`GameShell::autosave_frame`); ausprobierbar mit `tools/try.py autosave`.
- **Rotation (`Autosave::pick_slot`):** while the hero has fewer than N auto-saves the next free slot, else its oldest by the time in the head, the lower slot on a tie. Another hero's file is only overwritten when all slots from 90 to 999 are taken. With a smaller `autosave_slots` the hero's oldest is reused, the surplus files stay. `SavePlay::auto_slot` does the choice for the auto-save and for the shared chest.
- **Zeitgeber:** zählt aktive Spielzeit (`flow::State::Playing`, kein Fenster mit Gegenständen, keine Weltkarte, kein Questbuch, kein internes Menü, kein Ladevorgang), ein Bild höchstens 1 s. Nach `autosave_minutes` (1 bis 60, Vorgabe 5) wird gespeichert, sobald das geht: Sitzung geladen, Held lebt, nichts offen. Jede andere Speicherung (F9, Fenster der Spielstände, `AutoSave` der Quests, Skriptschritt `save`) setzt ihn zurück (`SavePlay::writes`), ebenso eine neue Sitzung.
- **Kampfaufschub (`autosave_wait_combat`, Vorgabe an):** `flow::hero_in_combat`: der Held schlägt oder läuft zum Ziel, steht in Kampfhaltung (`HeroFight::fight_until`, 2 s nach Schlag oder Treffer) oder ein beteiligter Gegner (`FoeSurvey::engaged`, `top_fighting`) ist da. Nicht `FoeSurvey::threat`: das gilt für jeden Feind im Umkreis von 800 Pixeln und hielte den Auto-Save im Lager auf. Gespeichert wird 3 s nach dem Kampfende (`kAutosaveCombatQuiet`), spätestens 180 s nach dem Ablauf des Abstands (`kAutosaveMaxWait`), auch mitten im Kampf. Die Zahlen 3 s und 180 s sind eigene Festlegungen (vermutet, kein Wert des Originals).
- **Jetzt speichern:** F6 und die Zeile im Reiter Spiel des internen Menüs, sofort und auch im Kampf, in den nächsten Platz der Rotation. F6 gilt nicht, wenn F6 die Taste des internen Menüs ist (`menu_key`, die Zeile im Menü geht dann weiter).
- **Schreiben:** `SaveStore::write` schreibt in `GAMEnn.RSG.tmp` und benennt dann um (`MoveFileEx` mit `MOVEFILE_REPLACE_EXISTING` und `MOVEFILE_WRITE_THROUGH`); scheitert das, wird die Hilfsdatei gelöscht. Ein Abbruch lässt den alten Stand ganz (`autosave_atomic_write`: halbe Hilfsdatei, gescheitertes Schreiben). Das gilt für alle Stände der Engine, nicht nur für den Auto-Save. Scheitert der Auto-Save, versucht er es nach 10 s noch einmal.
- **Nicht dasselbe wie die Option "Autosave" des Originals:** sie heißt in der `sacred.ini` `autosave` (Optionsfenster, `AUTOSAVE` der `Settings.cfg`) und schaltet nur den Befehl 121 `AutoSave` der Quests (`docs/module-script.md`), der in den ersten freien Platz speichert. Das bleibt unverändert; im Launcher und im Menü heißt sie jetzt "Quest save points (original Autosave)". Der Auto-Save der Engine hat eigene Schlüssel: `modern_autosave`, `autosave_minutes`, `autosave_slots`, `autosave_wait_combat`.
- **A failed save shows a message** (SAC-9355): every save goes through `SavePlay::save` (F9, saves window, quest `AutoSave`, auto-save, shared chest, test script). If nothing was written it keeps the reason (no running game, no free slot, or the `errno` of the write), and the game shows it in the toast of the achievements (`save_failure_toast`, also in original mode). The toast is drawn while playing; saving from the Esc menu returns to the game, so it shows there. A failed export in the original's format stays a log line: the engine's own save is written.
- **Nicht gebaut:** a screen message for a successful auto-save (log and menu status line only), Schreiben im Hintergrund (der Zustand wird im Hauptfaden geschrieben), die Zeit bis zum nächsten Auto-Save zeigt das Menü nur nach "Jetzt speichern". Beim Speichern mit offenem Schmied legt `SavePlay::save` die Gegenstände von der Werkbank zurück in den Rucksack (`end_smith`); deshalb speichert der Auto-Save bei offenem Fenster nie.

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
| Prüfsumme | u32 CRC-32 über alles davor (`re::crc32`) |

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

**Der Spielstand des Helden** ist hier ein Stand der Sitzung im Format `GAMEnn.RSG` (die Engine kennt keine eigene Heldendatei, jeder Stand ist ein Schnappschuss der ganzen Sitzung). Er geht in den nächsten Platz der Auto-Save-Rotation dieses Helden (`SavePlay::auto_slot`, Name `Autosave HH:MM`), nie in einen manuellen Platz oder den Schnellspeicher: die Stände des Spielers bleiben, wie sie sind. Preis: jeder Klick in die Truhe schreibt einen vollständigen Stand (wie F6).

### Offen und Grenzen

- **Seriennummer im Spielstand und Bereinigung nach einem Absturz: nicht gebaut.** Die Karte wünscht eine Zeile "in Bewegung" im Spielstand, mit der ein Doppel beim nächsten Laden erkannt und bereinigt wird. Sie ist nicht klein: der Stand, der die Zeile tragen müsste, ist beim Einlegen gerade der, der beim Absturz nicht geschrieben wurde; es bräuchte einen dritten Schreibvorgang vor dem Verschieben, dazu ein Feld an `InventoryItem` samt neuer Version des Spielstandformats. Heute bleibt es beim Doppel, das der Spieler selbst entfernt.
- **Ältere Stände.** Die Truhe gehört dem Konto, die Stände den Plätzen. Wer nach dem Einlegen einen älteren Stand lädt, in dem der Gegenstand noch im Rucksack liegt, hat ihn doppelt; wer nach dem Entnehmen einen älteren Stand lädt, in dem er noch in der Truhe lag, hat ihn **verloren** (die Truhe hat ihn nicht mehr, der alte Stand auch nicht). Das ist keine Frage der Reihenfolge, sondern der Trennung von Truhe und Stand; gelöst nur mit dem Eintrag der Seriennummer im Stand (siehe oben).
- Zwei laufende Spiele gleichzeitig: jedes liest die Datei beim Öffnen und schreibt den ganzen Inhalt; wer zuletzt schreibt, gewinnt (kein Sperren der Datei).
- Nur Gegenstände aus dem Rucksack oder vom Zeiger; getragene bleiben am Helden. Das Gold bleibt beim Helden.
- Gegenstände mit eigenem Zustand außerhalb von `InventoryItem` gibt es in der Engine nicht (Wertesatz, gesockelte Wertesätze und Namensschlüssel sind der ganze Gegenstand).
