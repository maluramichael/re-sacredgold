# Spielstand der Sitzung (Schritt S7, Grundlage)

Stand 06.12.2026, GOG 2.28. `engine/game/savegame.h/.cpp` schreibt den veränderlichen Zustand einer laufenden `game::GameSession` in einen Byte-Puffer und spielt ihn in eine frisch geladene Sitzung derselben Heldenwahl zurück. Das Format ist ein eigenes (`RSG1`), kein Format des Originals: der Auftrag von S7 "Spielstand des Originals lädt in der Engine" bleibt offen und hängt an der Prüfung der Exe (wann sie schreibt, wie ihre Abschnitte heißen); hier ist nur die Seite der Engine gebaut. Nichts davon stammt aus den Spieldateien oder der Exe.

"Belegt" heißt: im Test `savegame_roundtrip` (`tests/test_savegame.cpp`) mit den echten Spieldaten nachgeprüft. Alles andere ist Entwurf und steht dabei.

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
| `SECT` | `SectorRunner`: Mittelsektor, betretene, ausstehende und initialisierte Sektoren (y * 100 + x) |
| `MUSI` | letztes `PlayMusic` (`GameScriptHost::music`): Name (str), Kennung (u32); leer: keine. Kein Pflichtabschnitt. Der Ton liest ihn nicht mehr: das Original speichert keinen Tonzustand und setzt den Tonmanager beim Laden zurück (`0x61B89C`, `module-audio.md` "Gebietsmusik") |

Erweiterung der Interaktion (`interact/interact_save.h`), Abschnitt `INTR`: Bodengegenstände (Objektkennung, Typ, Kategorie, Gold, Stufe, Wertesatz), geleerte Behälter (Schlüssel), Dialogsymbole, Gebietsdialoge, Teleporter, Zähler des Gold-Abgleichs, Questbuch (Reihenfolge, Zustand, Titel, Zeilen, Kompassziel), alle Auslöser mit Zustand und Zellen, ihre Zellzuordnung, die Auslöseflächen je Sektor und die gebundenen Funktionen, am Ende die Lage jedes Bodengegenstands (drei Winkel; fehlt der Anhang, liegt alles ungedreht). Der Abschnitt wird vor dem Zurückspielen der Sitzung gelesen und geprüft, damit ein Fehler nichts verändert; Bodengegenstände, deren Objekt es in der gespeicherten Population nicht gibt, fallen beim Laden weg.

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
- Fenster der Oberfläche (Kamera, Zoom, Inventarfenster offen, Leiste der Kampfkünste), Einstellungen und Karte gehören nicht in diesen Puffer; die Oberfläche speichert, was sie braucht, in einem eigenen Abschnitt (`extra`).
- Kein Abgleich mit Mods: ändern sich die Spieldaten zwischen Speichern und Laden, so dass Quest- oder Funktionszahl des Skriptbaums abweichen, lehnt der Lader ab; andere Änderungen (Gegenstandswerte, neue Kreaturentypen) werden nicht bemerkt.
- Schreiben der Datei, Ordner, Dateinamen, Schnellspeichern und die Liste im Menü: Sache des Aufrufers (S7, `engine/ui` und `app`).

## Belegt im Test

`savegame_roundtrip` (mit Spieldaten, Seraphim, Bronze): Die Heldin springt in den Nachbarsektor und zurück (Enter-Kreaturen entstehen und gehen, die Kennungen laufen weiter), tötet einen Wolf (Leiche, Erfahrung, Stufenaufstieg), verwundet einen zweiten, bekommt Gold, ein Schwert mit Sockel, Namensschlüssel und eigenem Wertesatz, einen Gegenstand am Zeiger, Beute am Boden, einen gesperrten Auslöser, einen Questbucheintrag und zwei Skriptvariablen und läuft mitten im Weg. Danach wird gespeichert, die erste Sitzung freigegeben (nie zwei zugleich im Speicher), eine zweite frisch geladen und der Stand zurückgespielt. Verglichen werden Feld für Feld: Held, Gebäudezustände, Spielzeit, Charakter, Inventar mit Zellen und Wertesätzen, jede Kreatur und jedes Objekt, Kampfzustände, Variablen, Host, Läufer, KI, Bodengegenstände, Auslöser, Questbuch. Ein zweites Speichern der zweiten Sitzung ergibt denselben Puffer Byte für Byte (damit fällt jedes vergessene Feld auf). Nach zwei Sekunden Weiterspielen gibt es keine doppelte Kennung, keine neue Kreatur, und die Init-Funktionen laufen nicht noch einmal.

Dazu im selben Fall: abgeschnittene Puffer (viele Längen, im Kopf und am Ende jedes Byte), gekippte Bytes (die Prüfsumme meldet jedes), verfälschte Längen und Werte im Inneren mit neu gerechneter Prüfsumme (kein Absturz, bei `false` ist die Sitzung unverändert), ein Spielstand einer anderen Heldenklasse (abgelehnt). `savegame_music` (mit Spieldaten): `PlayMusic` ist die laufende Musik, `PlayJingle` nicht; sie übersteht Speichern und Laden; ein Puffer ohne `MUSI` lädt weiter und lässt die Musik der frischen Sitzung stehen. `savegame_header_rejects` (ohne Spieldaten): leerer Puffer, Müll, fremde Version, abgeschnittene und überlange Köpfe.
