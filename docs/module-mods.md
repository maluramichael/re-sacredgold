# Modul mods (Meilenstein 15)

Stand 05.12.2026. Mod-Support über die Überlagerung ganzer Dateien hinaus: lose Dateien ersetzen einzelne Einträge der Archive (Texturen, Modelle, Töne), Texte, Tabellenzeilen und NetScript-Funktionen; dazu `mod.ini`, Ladereihenfolge mit Konfliktmeldungen, ein Beispiel-Mod und eigene Leser für TGA und PNG. Anleitung für Modder: `docs/mods.md`.

Alles hier ist eigene Festlegung der Engine; das Original kennt keine Mods (openheilig `formats/pak-containers.md`, "There is no DLC/ override in retail"). Es gibt nichts aus der Exe zu belegen, belegt sind die Ergebnisse an den Spieldaten (`tests/test_mods.cpp`).

## Dateien

| Datei | Inhalt |
|---|---|
| `engine/mods/mod_set.h/.cpp` | `ModSet`: liest `load_order.txt`, `mod.ini`, durchsucht die Mod-Ordner, führt Texturen, Modelle, Töne, Texte, Tabellenzellen und Skriptdateien nach Priorität zusammen, sammelt Konflikte; `active_mods()`/`set_active_mods()`; Leser für INI, Textdateien, CSV, Zahlen; `kEngineVersion`, `compare_versions`. Für den Launcher (`docs/launcher.md`) zusätzlich `load_lines` (Reihenfolge aus Zeilen), `conflict_list` (Konflikte zerlegt), `script_dirs`, `read_mod_info`, `mod_folder_path` |
| `engine/core/image_file.h/.cpp` | TGA- und PNG-Leser (eigenes Inflate aus `core/inflate`), Größe aus dem Kopf, TGA- und PNG-Schreiber für Tests, CRC-32 |
| `engine/gamedata/table_fields.h/.cpp` | benannte Felder von Items/Weapon/Creature, Auswertung einer Zelle, Anwenden der Mod-Zeilen |
| `engine/script/assembler.h/.cpp` | NetScript-Assembler: Textform des Disassemblers zurück in Bytecode |
| `app/preview_mods.cpp` | `sacred.exe -preview mods`: aktive Mods ins Log, NetScript-Funktionen als Text für Modder |
| `tests/test_mods.cpp` | 8 Testfälle (siehe unten) |
| `mods-example/` | Beispiel-Mod (eigene Inhalte, keine Spieldaten) |
| `tools/mods/make_example_sky.py` | malt den Himmel des Beispiel-Mods aus Rechenvorschriften |

## Aufbau

```
Vfs (assets/vfs)  --lädt-->  ModSet (mods/mod_set)  --set_active_mods-->  active_mods()
                                                                            |
   TextureArchive, ModelPak, SoundPak, TextTable, WeaponTable, CreatureTable,
   GameData (Items), ScriptTree   <-- fragen beim Öffnen nach Ersatz --------'
```

- **Eine Schicht unter den Lesern, nicht über ihnen.** Die Archive werden an vielen Stellen direkt mit einem Pfad geöffnet (`TextureArchive tex(vfs.require(...))` in ui, scene, world, app; `ModelPak` in ui und app). Damit alle Pakete den Ersatz bekommen, ohne dass sie geändert werden, fragen die Leser selbst das aktive `ModSet`. Es ist nach dem Laden unveränderlich; der Zeiger liegt unter einer Sperre (`CRITICAL_SECTION`), damit der Nachladefaden (`scene/streamer`) ihn sicher liest.
- **Das zuletzt angelegte `Vfs` bestimmt die aktiven Mods.** `sacred.exe` legt genau eines an (`app/main.cpp`). In den Tests setzt jedes `Vfs(game, "")` ein leeres `ModSet`; so bleibt kein Mod eines Tests in den nächsten hängen.
- **Priorität**: `ModSet::mods()` in der Reihenfolge von `load_order.txt`, Index 0 ist der wichtigste. Beim Durchsuchen gewinnt der erste Eintrag; jeder spätere gleicher Art erzeugt eine Konfliktzeile. Konflikte werden je Einheit gezählt: Textur nach Name, Ton nach Nummer, Text nach Schlüssel, Tabelle nach Zelle (Nummer und Spalte), Skript nach Funktionsname, übrige Dateien nach Pfad.
- **Ganze Dateien** laufen wie bisher über `Vfs::find` (erste Wurzel gewinnt); `ModSet` merkt sie sich nur für die Konfliktmeldung.

### Leser im Einzelnen

| Leser | Wann | Was |
|---|---|---|
| `TextureArchive` | im Konstruktor | für jeden Eintrag mit Ersatzbild: Größe aus dem Dateikopf (`image_file_size`), Format 6 (ARGB8888), `decode` liest die Datei. Alle Einträge gleichen Namens werden ersetzt (Namen sind nicht eindeutig; `TextureArchive::find` nimmt den ersten, `TextureLookup` den letzten, beide bekommen so den Ersatz) |
| `ModelPak` | im Konstruktor | `read_grn` liefert die Datei des Mods für jeden Eintrag gleichen Namens (Modelle und Bewegungen); Beschreibung, Bewegungsplätze und Maßstab bleiben |
| `SoundPak` | im Konstruktor | Nummern unter `count()` bekommen den Ersatz, `ids()` nimmt neue Nummern auf, `kind`/`read`/`decode` sehen ihn; ID3v2 vor MP3 wird abgeschnitten |
| `TextTable::load` | nach dem Einlesen | Sprache = Name des Ordners der `global.res`; `set_texts` hängt die UTF-16-Texte hinten an die Daten und setzt die Einträge um bzw. fügt neue sortiert ein |
| `WeaponTable::load`, `CreatureTable::load` | vor dem Parsen | Zellen werden in die Rohbytes der Datei geschrieben, damit Felder und `raw` übereinstimmen |
| `GameData::load` (Items) | nach Überlagerung und Vererbung | Zellen in `ItemType::raw`; ein bisher leerer Platz wird dabei belegt |
| `ScriptTree::load`, `load_dir` | nach dem Einlesen | `.nsa`-Dateien des Verzeichnisses (unwichtigster Mod zuerst) übersetzen, `set_function` hängt den Code an `FunkCode` und setzt Stelle und Länge; Index, Quest und Region bleiben. Volle Pfade (`load_dir`) werden über Spielverzeichnis und Mod-Wurzeln auf den relativen Teil gekürzt |

### Bildleser

- TGA nach der Truevision-Spezifikation 2.0: Typen 1/2/3 und RLE 9/10/11, 15/16/24/32 Bit, Farbtabellen mit 15 bis 32 Bit, Ursprung oben oder unten, rechts nach links. Eigene Festlegung: 32 Bit ohne Alpha-Bits und mit Alpha überall 0 gilt als deckend (so schreiben manche Programme deckende Bilder).
- PNG nach der W3C-Empfehlung (2. Ausgabe 2003): CRC jedes Blocks geprüft, unbekannte kritische Blöcke abgelehnt, alle Farbtypen und Tiefen, fünf Filter, Adam7, `tRNS` für Farbtabelle, Grau und RGB. 16 Bit wird auf die oberen 8 Bit gekürzt. Inflate und Adler-32 aus `core/inflate` (dieselbe Umsetzung wie für `texture.pak`).
- Ergebnis immer `Image` mit 0xAARRGGBB.

### Assembler

- Liest genau die Ausgabe von `disassemble_function` (Kopfzeile `#n @stelle +länge quest= region= "Name"`, Datensatzzeilen mit Stelle) und eine eigene kurze Kopfzeile `funktion "Name" [quest=] [region=]` bis `ende`.
- Jeder Operand wird nach der Breite seines Tags kodiert (`netscript.h` `TagKind`), mit den Wächtern 0xFFFFFFFE (Positionsname), 0xFFED2979 (Variablenname) und dem Verweis `9F EF BE ED FE`. Bereichsprüfung je Breite.
- Fallen, die der Assembler abfängt, weil der Leser sie anders verstünde: Positionszahl -2 und Zahl 0xFFED2979 (wären Wächter); negativer Ausdruck ohne zweite Zeichenkette vor einem weiteren Operanden (der Leser nähme den nächsten Operanden als Ausdruck); Datensätze mit `!abgeschnitten` oder `!Fehler-Tag` (nicht zurückübersetzbar).
- Sprünge gibt es in NetScript nicht (IF/ELSE laufen nach Längen, `docs/module-script.md`), deshalb kann eine Funktion beliebig wachsen, ohne dass sich Stellen verschieben.
- **Belegt**: alle 18.768 Funktionsblöcke von `bin/NetScript` werden nach Disassemblieren und Assemblieren bytegleich (Test `mods_netscript`), auch die Dialogeinträge (Satz `{-1, Name[64], fn, bild, 0}`).

## Tests (`tests/test_mods.cpp`)

| Fall | Prüft |
|---|---|
| `mods_image_tga` | Rundreise ungepackt und RLE, 24 Bit von unten nach oben, Graustufen-RLE, Alpha-Regel, abgeschnittene Datei wirft |
| `mods_image_png` | Rundreise RGBA mit allen fünf Filtern, Farbtabelle 2 Bit mit `tRNS`, Grau 16 Bit mit Farbschlüssel, RGB mit Adam7, Grau mit Alpha, falsche CRC wirft, Größe aus dem Kopf |
| `mods_formats` | Versionsvergleich, `mod.ini`, Textdatei mit BOM und Escapes, CSV mit `;` und Anführungszeichen, Zahlen, Tabellenfelder und Bereichsprüfung |
| `mods_load_order_and_conflicts` | drei Mods, fehlender Ordner, doppelte Zeile, zu hohe Mindestversion, absoluter Pfad; Zusammenführung je Art und genau vier Konfliktmeldungen |
| `mods_archive_entries` | `UI_MAIN_SKY` (PNG) und `GUI_OPTION1` (kleineres TGA) in `texture.pak`, ein Modell in `models.pak` (als Granny lesbar), Ton 7015 und leerer Platz 1 in `sound.pak` |
| `mods_text_and_tables` | Texte nach Zahl, Name, roher Kennung und neu, Verzeichnis sortiert; Weapon 7901, eine Kreatur, Items 7901; ohne Mods wieder Original |
| `mods_netscript` | Rundreise aller Funktionen, Fehlermeldungen, Ersatz mit Quest, neue Funktion, Konflikt zweier Mods, fehlerhafte Funktion bleibt weg, `load_dir` mit vollem Pfad |
| `mods_example` | `mods-example` lädt ohne Konflikt, `mod.ini` vollständig, Himmel, Menütext und Waffenwerte ersetzt |

## Vorbilder

Ideen, kein Code: Ladereihenfolge mit "oberster gewinnt" und Meldung jedes Konflikts wie bei Mod-Managern für Bethesda-Spiele und bei OpenMW (dort `content=`/`data=` in `openmw.cfg`, späterer Eintrag gewinnt; hier umgekehrt, weil die Datei von oben nach unten gelesen wird und `Vfs` das schon so tat); lose Dateien neben den Archiven wie die "loose files" bei Bethesda und die PWAD-Überlagerung der Doom-Sourceports (Eintrag nach Namen ersetzt, Archiv bleibt). INI-Regeln (Schlüssel ohne Groß/klein, erster Treffer, Anführungszeichen) wie der INI-Leser in re-stta-engine (`engine/data/ini.h`).

## Offen

- Aktive Mods im Optionsmenü anzeigen: braucht eine Änderung in `engine/ui` (frontend, Optionsbildschirm), die das Paket nicht machen durfte. Vorschlag: `FrontendData` bekommt `const ModSet*`, der Optionsbildschirm listet Name, Version und Autor; `app/preview_ui.cpp` reicht `vfs.mods()` durch.
- Neue Einträge in `texture.pak`/`models.pak` (nur Ersatz, keine neuen Namen).
- Tabellenzeilen für `MOTIONS.PAK`, `sndProfiles.pak`, `Triggers.PAK`, `bin/*.bin`.
- Startausrüstung in den Heldenvorlagen ändert sich nicht durch `Weapon.csv` (die Vorlage trägt eigene Werte); ein Format für Heldenvorlagen fehlt.
- Lua oder eine andere Skriptsprache: Entscheidung, sobald der Host der Welt gefüllt ist (`docs/module-script.md`).
- `kEngineVersion` ist von Hand gepflegt ("0.15"); bei jeder Erweiterung der Mod-Schnittstelle erhöhen.

## Integration

Geänderte bestehende Dateien (Schnittstellen nicht gebrochen, nur ergänzt):

- `engine/assets/vfs.h/.cpp`: Konstruktor lädt `ModSet`, Wurzeln daraus, `set_active_mods`; neu `Vfs::mods()`. `load_order.txt` erlaubt jetzt auch volle Pfade.
- `engine/assets/texture.h/.cpp`: Ersatz im Konstruktor und in `decode`; neu `replaced()`, `replaced_count()`.
- `engine/model/mdl.h/.cpp`: Ersatz in `read_grn`; neu `replaced()`, `replaced_count()`.
- `engine/audio/sound_pak.h/.cpp`: Ersatz in `kind`, `ids`, `read`; neu `replaced()`.
- `engine/gamedata/text.h/.cpp`: `load` legt Mod-Texte darüber; neu `set_texts`, `key_id`, `utf8_to_utf16le`.
- `engine/gamedata/weapons.h/.cpp`, `creatures.h/.cpp`: `load` wendet Mod-Zeilen vor dem Parsen an (`parse` unverändert).
- `engine/gamedata/gamedata.cpp`: Items-Zeilen nach der Vererbung.
- `engine/script/script_tree.h/.cpp`: Mod-Funktionen nach dem Laden; neu `set_function`.
- `README.md`, `docs/xp-build.md`: Abschnitt Modding, Bild, Stand Meilenstein 15.

Neue Ordner: `engine/mods/` (Glob in `engine/CMakeLists.txt` erfasst ihn), `mods-example/`, `tools/mods/`. Abhängigkeiten: `mods` braucht nur `core`; `assets`, `model`, `audio`, `gamedata` und `script` hängen an `mods`. Keine Fremdbibliothek, nur XP-SP3-APIs (`FindFirstFileA`, `CRITICAL_SECTION`).

Für `symbols.txt` gibt es nichts (keine Adressen der Exe).
