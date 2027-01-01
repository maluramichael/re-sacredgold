# Modul mods (Meilenstein 15)

Stand 05.12.2026. Mod-Support über die Überlagerung ganzer Dateien hinaus: lose Dateien ersetzen einzelne Einträge der Archive (Texturen, Modelle, Töne), Texte, Tabellenzeilen und NetScript-Funktionen; dazu `mod.ini`, Ladereihenfolge mit Konfliktmeldungen, ein Beispiel-Mod und eigene Leser für TGA und PNG. Anleitung für Modder: `docs/mods.md`.

Alles hier ist eigene Festlegung der Engine; das Original kennt keine Mods (openheilig `formats/pak-containers.md`, "There is no DLC/ override in retail"). Es gibt nichts aus der Exe zu belegen, belegt sind die Ergebnisse an den Spieldaten (`tests/test_mods.cpp`).

## Dateien

| Datei | Inhalt |
|---|---|
| `engine/mods/mod_set.h/.cpp` | `ModSet`: liest `load_order.txt`, `mod.ini`, durchsucht die Mod-Ordner, führt Texturen, Modelle, Töne, Texte, Tabellenzellen und Skriptdateien nach Priorität zusammen, sammelt Konflikte; `active_mods()`/`set_active_mods()`; Leser für INI, Textdateien, CSV, Zahlen; `kEngineVersion`, `compare_versions`. Für den Launcher (`docs/launcher.md`) zusätzlich `load_lines` (Reihenfolge aus Zeilen), `conflict_list` (Konflikte zerlegt), `script_dirs`, `read_mod_info`, `mod_folder_path` |
| `engine/core/image_file.h/.cpp` | TGA- und PNG-Leser (Inflate aus anvil, `re/inflate.h`), Größe aus dem Kopf, TGA- und PNG-Schreiber für Tests |
| `engine/gamedata/table_fields.h/.cpp` | benannte Felder von Items/Weapon/Creature, Auswertung einer Zelle, Anwenden der Mod-Zeilen |
| `engine/script/assembler.h/.cpp` | NetScript-Assembler: Textform des Disassemblers zurück in Bytecode |
| `app/preview_mods.cpp` | `sacred.exe -preview mods`: aktive Mods ins Log, NetScript-Funktionen als Text für Modder |
| `engine/game/mod_scripts.h/.cpp` | `ModScripts`: lädt die Lua-Skripte der aktiven Mods (je Mod ein `re::LuaHost`), liefert die Ereignisse `on_game_start` und `on_frame`; siehe "Lua-Skripte" |
| anvil (`FetchContent`, fester Tag) | der gemeinsame Lua-Host `re::LuaHost` (`include/re/lua_host.h`, `include/re/mod_manifest.h`, `src/lua_host.cpp`, `src/mod_manifest.cpp`, Tests `tests/test_lua_host.cpp`); kennt weder Sacred noch ein anderes Spiel; Ziel `anvil::lua`, in `engine/CMakeLists.txt` gelinkt |
| `third_party/lua/` in anvil | Lua 5.4.9 als Quelltext, `THIRD_PARTY.md` im Wurzelordner |
| `tests/test_mods.cpp` | 8 Testfälle (siehe unten) |
| `tests/test_lua_host.cpp`, `tests/test_mod_scripts.cpp` | 12 Testfälle für den Lua-Host und die Anbindung (siehe "Lua-Skripte") |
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
- **Original-Modus: keine Mods (Stand 09.12.2026, #3790).** `Vfs(game, mods, original_mode)` legt im Original-Modus ein leeres `ModSet` an, ohne `load_order.txt` zu lesen: keine Wurzeln der Mods, `active_mods()` leer, dazu die Logzeile "Mods: aus im Original-Modus". Die Entscheidung trifft eine Stelle, `original_mode_requested()` (`app/options.cpp`), und `app/main.cpp` ruft sie vor dem Anlegen des `Vfs` auf. Sie ist wahr bei `-original`, bei `-autopilot` und `-showcase` (beide lesen keine `sacred.ini`) und bei `original_mode=1` in der `sacred.ini` (`-ini <datei>` oder die neben der Exe). Das gilt auch, wenn `-mods <ordner>` angegeben ist. Prüfansichten (`-preview`) werten die `sacred.ini` nicht aus, folgen dort nur `-original`. `GameShell` leitet seinen `original_`-Wert wie bisher aus denselben Quellen ab und meldet im Log, falls er je vom `Vfs` abwiche. Die Lua-Skripte (`ModScripts`) laufen im Original-Modus weiterhin nicht. Der Launcher ruft `ModSet::load_lines` nur für die Konfliktanzeige und legt kein `Vfs` an; seine Mod-Liste bleibt im Original-Modus bearbeitbar, ein Hinweis über der Liste sagt, dass nichts geladen wird.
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
- PNG nach der W3C-Empfehlung (2. Ausgabe 2003): CRC jedes Blocks geprüft, unbekannte kritische Blöcke abgelehnt, alle Farbtypen und Tiefen, fünf Filter, Adam7, `tRNS` für Farbtabelle, Grau und RGB. 16 Bit wird auf die oberen 8 Bit gekürzt. Inflate, Adler-32 und CRC-32 aus anvil (`re/inflate.h`, dieselbe Umsetzung wie für `texture.pak`).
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
| `mods_original_mode_loads_nothing` | ein Mod mit Datei, Textur und Text: normal geladen und überlagernd; mit `original_mode` kein Mod, nur das Spielverzeichnis als Wurzel, aktives `ModSet` leer (auch nach einem vorher aktiven) |
| `mods_archive_entries` | `UI_MAIN_SKY` (PNG) und `GUI_OPTION1` (kleineres TGA) in `texture.pak`, ein Modell in `models.pak` (als Granny lesbar), Ton 7015 und leerer Platz 1 in `sound.pak` |
| `mods_text_and_tables` | Texte nach Zahl, Name, roher Kennung und neu, Verzeichnis sortiert; Weapon 7901, eine Kreatur, Items 7901; ohne Mods wieder Original |
| `mods_netscript` | Rundreise aller Funktionen, Fehlermeldungen, Ersatz mit Quest, neue Funktion, Konflikt zweier Mods, fehlerhafte Funktion bleibt weg, `load_dir` mit vollem Pfad |
| `mods_example` | `mods-example` lädt ohne Konflikt, `mod.ini` vollständig, Himmel, Menütext und Waffenwerte ersetzt |

## Lua-Skripte (Stand 09.12.2026)

Entscheidung (Playbook `HANDBUCH.md` Abschnitt 36, 08.12.2026, Grundanforderung für alle unsere Engines): Logik-Mods schreibt man in **Lua**. Damit ist die offene Frage "Lua oder eine andere Skriptsprache" aus `docs/module-script.md` entschieden. Mods bauen von außen, es gibt keine Hooks in Speicheradressen und nichts in der Schnittstelle nimmt eine Adresse an.

### Wo der Baustein liegt

Der Lua-Host ist ein Baustein für alle re-Projekte (Abschnitt 27 und 36). Er entstand in diesem Projekt, wurde über die `.inbox` des Playbooks eingereicht (Datei `20261209-0951-sacredgold-lua-host.md`) und liegt jetzt in anvil (`FetchContent` auf einem festen Tag in `CMakeLists.txt`, vorher als Kopie in `common/`, die `tools/sync-common.ps1` aus dem Playbook holte). Lua selbst liegt in `third_party/lua/` von anvil (eigene `.clang-format` mit `DisableFormat`; `.clang-tidy` schließt `third_party` aus, `ExcludeHeaderFilterRegex`). Lua wird ohne Warnungen übersetzt (`/w` nur für `re_lua`), der Host und alles andere mit `/W4 /WX`.

### Lua 5.4.9

Eingebettet als Quelltext (reines C), Herkunft, Prüfsumme und Lizenz in `THIRD_PARTY.md`. Nicht LuaJIT (Assembler je Plattform, x86 und x64 getrennt). Mitgebaut wird nur der Rumpf; `liolib`, `loslib`, `loadlib`, `ldblib` und `linit` fehlen, die Bibliotheken `io`, `os`, `package` und `debug` sind also nicht gelinkt. Zwei Zufallsquellen in Lua werden über `common/third_party/lua/re_lua_user.h` (Makros `luai_makeseed`, `l_randomizePivot`, per `LUA_USER_H`) festgelegt, der Lua-Quelltext bleibt unverändert.

**XP:** Gebaut mit dem Toolset `v141_xp` im selben Lauf wie die Engine (Release und die Prüf-Builds mit v143, ASan und Debug-Heap). Die Importtabelle von `sacred.exe` ist mit und ohne Lua gleich (`dumpbin /imports`: dieselben 189 Einträge), Lua braucht also nur die C-Laufzeit, die statisch gelinkt ist. Auf einem echten XP nicht gelaufen: **nicht verifiziert**, die Annahme stützt sich auf die gleiche Importtabelle und darauf, dass Lua nur ISO-C-Funktionen nutzt (kein `io`, `os`, `loadlib`).

### Aufbau

```
mod.ini (script, api) --> ModSet/ModInfo --> ModScripts::load --> je Mod ein re::LuaHost --> on_game_start, on_frame
                                                                   (eigener lua_State, Allokator mit Grenze, Zähler)
```

- **Eine Maschine je Mod.** Mods sehen einander nicht, ein Fehler stoppt nur den einen. Jede Maschine hat ihren eigenen Speicher (48 MB), ihren eigenen Befehlszähler und ihre eigene Zufallsfolge.
- **Host (`re::LuaHost`, anvil `src/lua_host.cpp`):** kennt das Spiel nicht. Das Spiel bringt `add_function(tabelle, name, fn)` (Funktionen, die nur einfache Werte nehmen und liefern: nil, Wahrheitswert, Ganzzahl, Kommazahl, Zeichenkette), die Ereignisnamen (`known_events`), den Zufall (`random`), die Ausgabe (`log`) und den Empfänger für Fehler (`report`) herein. Mod-Seite: `engine.register_handler`, `engine.random`, `engine.log`, `engine.api`.
- **Manifest (`re::ModManifest`, `re/mod_manifest.h`):** liest `name`, `version`, `author`, `description`, `min_engine`, `script`, `api` aus der `mod.ini`; `script_status(script, api, host_api)` sagt `None` (Datenmod), `Ok`, `BadPath` (kein Pfad im Mod-Ordner: absolut, `..`, Laufwerk, Gerätename), `ApiMissing`, `ApiInvalid`, `ApiTooNew`. Ältere `api` lädt, neuere nicht. `sacred` liest die übrigen Felder weiter mit `parse_mod_ini` (deutsche Schlüsselnamen) und nur `script`/`api` über den Baustein.
- **Nicht ladbar:** `ModSet::load_lines` überspringt einen Mod mit `ApiTooNew` ganz, wie bei zu hoher `min_engine` (Grund in `skipped()` und im Log, "needs Lua API 2 (this is 1)"). Der Launcher rechnet es mit demselben Code (`LauncherMod::api_too_new`, `too_new` umfasst beides), zeigt den Mod rot und nennt den Grund in Status und Konfliktfeld. Die übrigen Skriptprobleme (api fehlt oder ist keine Zahl, Pfad ungültig) lassen die Daten des Mods laden und nur das Skript ausfallen; sie stehen im Log (`Mod-Skript: ...`) und im Launcher ("OK, script will not run: ...").
- **Anbindung (`ModScripts`, `app/game_shell.cpp`):** Beim Start einer Sitzung (`StartLoading`) wird `ModScripts::load(vfs.mods(), cfg.seed)` aufgerufen, sofern nicht Original-Modus (`-original`, Einstellung, Autopilot) ist; `EnterGame` ruft `game_start()`, jedes Spielbild bei laufendem Spiel `frame(dt)`, `leave_game` gibt die Maschinen frei. Mods laufen in umgekehrter Ladereihenfolge. Die Zufallsfolge eines Mods ist `rules::Random` mit einem aus dem Startwert der Sitzung und der Stelle des Mods abgeleiteten Startwert, getrennt vom Zufall des Kampfes: ein Mod verändert so nie die Würfe des Spiels, und Wiederholungen bleiben gleich.
- **Launcher-Bedienelement:** Es gibt keinen neuen Startschalter. Ob ein Lua-Mod läuft, bestimmt der Haken in der Mod-Liste des Launchers (aus: Eintrag `# <ordner>` in `load_order.txt`) und der Haken Original-Modus.

### Sandbox

| Gesperrt | Wie | Test |
|---|---|---|
| `io`, `os`, `debug`, `package`, `require` | Bibliotheken nicht gelinkt und nicht geöffnet. `os.clock` ist auch weg: keine Uhr, damit Wiederholungen stimmen (Playbook 36: "höchstens `os.clock`", Abschnitt 29: deterministisch) | `lua_sandbox` |
| `dofile`, `loadfile`, `warn`, `loadstring` | aus `_G` entfernt | `lua_sandbox` |
| `string.dump` | aus `string` entfernt | `lua_sandbox` |
| `math.random`, `math.randomseed` | entfernt, Ersatz `engine.random` mit dem Zufall der Engine | `lua_sandbox`, `lua_deterministic` |
| Bytecode | `load` ist durch eine Hülle ersetzt, die den Modus immer auf `"t"` stellt (auch bei `mode = "b"`) | `lua_sandbox` |
| `__gc` (Finalizer) | `setmetatable` ist durch eine Hülle ersetzt, die eine Metatabelle mit `__gc` ablehnt. Lua ruft Finalizer mit abgeschaltetem Haken auf (`lgc.c`, `GCTM`: `allowhook = 0`), der Befehlszähler griffe dort nicht, und `lua_close` führt am Sitzungsende alle offenen Finalizer aus: eine Endlosschleife darin hielte das Spiel an. Ein erst später ergänztes `__gc` bleibt wirkungslos, weil Lua einen Wert nur im Augenblick von `setmetatable` für die Finalisierung vormerkt (Mods können keine Userdata anlegen). `__close` ist harmlos (läuft als gewöhnlicher Aufruf, mit Zähler) | `lua_sandbox` |

Je Aufruf (`load_script`, `emit`) gelten zwei Grenzen:

- **Befehle:** `lua_sethook` mit Zähler (alle 256 Befehle), Vorgabe 2 Mio. Ab der Überschreitung zählt der Haken jeden Befehl und wirft jedes Mal einen Fehler, damit ein `pcall` in einer Schleife (`while true do pcall(function() while true do end end) end`) ihn nicht verschluckt; Coroutinen erben den Haken. Der Zähler beginnt bei jedem Aufruf neu.
- **Speicher:** eigener Allokator (`lua_newstate`), Vorgabe 48 MB für die ganze Maschine. Er lehnt Anforderungen über der Grenze ab (Lua räumt dann auf und wiederholt sie einmal; scheitert auch das, ist es eine Überschreitung), Freigeben und Verkleinern gelingt immer. Eine Überschreitung zählt auch, wenn der Mod den Fehler mit `pcall` fängt.
- **Wirkung:** eine Meldung (`LuaReport` mit Art, Ort und Text samt Aufrufliste) und der Mod ist gestoppt (`faulted`): er bekommt keine Ereignisse mehr, die anderen laufen weiter. Das gilt auch für gewöhnliche Fehler im Hauptteil oder in einem Handler.
- **Absturzfrei:** Alle Lua-Aufrufe laufen unter `lua_pcall` (auch der Aufbau der Maschine), Fehler außerhalb davon wären ein `abort()` (Panikfunktion), kommen aber nicht vor. In Funktionen, die Lua ruft, steht über einem Aufruf, der einen Fehler auslösen kann, nie eine Variable mit Destruktor (Lua nutzt `longjmp`). Ausnahmen aus Rückrufen des Spiels fängt der Host ab (`callback_errors()`).
- **Nicht begrenzt:** Mustersuche (`string.find`, `gsub`, `match`) und `table.sort` laufen in C ohne Befehlszähler; ein böswilliger Mod kann damit länger rechnen, als die Befehlsgrenze erlaubt (Speicher ist trotzdem begrenzt). Das ist offen; Mods sind Dinge, die der Spieler selbst installiert.

### Wiederholbarkeit

Zugesagt ist: gleiche Folge von Aufrufen mit gleichen Argumenten ergibt dasselbe Verhalten der Lua-Maschine. Nicht zugesagt ist, dass das Spiel dieselbe Folge liefert.

- **`dt` ist gemessen.** `on_frame(dt)` bekommt die Bildzeit aus `flow::frame_dt` (`engine/flow/flow.h`): gemessen, höchstens 0,1 s, nur im Testskript und im Zeitraffer fest 1/60 s. Die Spiellogik läuft mit demselben `dt`; ein Mod, der `dt` aufsummiert oder die Aufrufe zählt (das Beispiel tut beides), hängt wie sie von der Bildrate ab. Ein fester Logikschritt für Mods gibt es noch nicht (offen); bis dahin sind Läufe nur mit festem Schritt wiederholbar.
- Der Zustand eines Mods lebt eine Sitzung (`leave_game` gibt die Maschine frei, es wird nichts gespeichert); nach dem Laden eines Spielstands beginnt der Mod von vorn, mit der Zufallsfolge aus dem Startwert dieses Spielstands.
- `engine.random` holt je Aufruf eine 32-Bit-Zahl vom Spiel (hier aus drei 15-Bit-Würfen von `rules::Random`); gleicher Startwert und gleiche Mods ergeben dieselben Zahlen.
- Saat der Zeichenketten-Hashes und Pivot von `table.sort` sind fest. Ohne das änderte sich die Reihenfolge von `pairs()` über Zeichenketten und das Ergebnis von `table.sort` bei Gleichstand von Lauf zu Lauf (Lua mischt `time()` und Adressen ein). `lua_deterministic` vergleicht zwei Maschinen (pairs, sort, random, Speicherstand) und zeigt, dass eine andere Saat nur den Zufall ändert.
- **Offen:** `pairs()` über Tabellen oder Funktionen als Schlüssel und `tostring(tabelle)` hängen von Adressen ab (ASLR). Dazu kommen Gleitkommaunterschiede zwischen x86 und x64 (`math.sin` u. a.), falls Aufzeichnungen zwischen den Builds getauscht werden. Die Doku für Modder nennt beides.

### Tests

| Fall | Prüft |
|---|---|
| `lua_sandbox` | jede gesperrte Funktion fehlt, die erlaubten sind da, `load` lehnt Bytecode ab und lädt Text auch bei Modus `b`, `load` mit Umgebung, `__gc` ist gesperrt (ein später ergänztes bleibt ohne Wirkung), `setmetatable` sonst wie gewohnt |
| `lua_events` | Anmeldung, Argumente (Ganzzahl, Kommazahl, Zeichenkette mit NUL, Wahrheitswert, nil) und Ergebnis, Reihenfolge, Ereignis ohne Handler, bekannte Ereignisse, Obergrenze der Handler, ungültige Anmeldungen |
| `lua_instruction_limit` | sieben feindliche Schleifen (auch mit `pcall`, Coroutinen, Endaufruf, Rekursion) enden mit Meldung und gestopptem Mod, andere Maschinen und die Prüfung laufen weiter; 100 Aufrufe unter der Grenze; Grenze je Aufruf; Handler über der Grenze; Grenze 0 |
| `lua_memory_limit` | sechs Fälle (`string.rep`, Tabelle, Verdopplung, endlose Tabellen, mit `pcall` gefangen), Spitze bleibt unter der Grenze, 1 KB Speicher stürzt nicht ab |
| `lua_deterministic` | zwei Maschinen gleich, andere Saat ändert nur den Zufall, Zufall des Spiels als Funktion, Wertebereiche, Fehler bei leerem Intervall |
| `lua_errors_do_not_kill_the_host` | Syntaxfehler, Laufzeitfehler, Fehlerobjekte, Fehler im Handler, Skript zu groß, werfende Rückrufe; der gesunde Mod daneben läuft; eine Meldung, danach still |
| `lua_natives` | Funktionen des Spiels in Tabellen, Rückgaben, Ausnahmen werden Lua-Fehler, nicht unterstützte Argumente |
| `lua_log_is_limited` | höchstens 100 Zeilen je Aufruf, Zeilenlänge |
| `lua_manifest` | Felder, Schlüssel, BOM, alle Zustände von `script_status`, Pfade, Versionsvergleich |
| `lua_mod_example` | der Beispiel-Mod aus `mods-example/` lädt, antwortet auf beide Ereignisse, gleiche Saat gleiche Ausgabe |
| `lua_mod_scripts_rules` | zu neue api überspringt den Mod, api fehlt meldet, Fehler und Endlosschleife stoppen nur ihren Mod, Reihenfolge der Ereignisse, keine zweite Meldung |
| `lua_mod_launcher_list` | Liste kennt `script`/`api`, markiert zu neue api, nennt Probleme; `load_lines` überspringt den Mod |

### Lua-API (Version 1)

| Ereignis | Argumente | Wann |
|---|---|---|
| `on_game_start` | keine | die Sitzung beginnt (`EnterGame`: Welt da, neues Spiel oder geladener Spielstand) |
| `on_frame` | `dt` (Sekunden, Kommazahl) | jedes Spielbild, solange `flow_.game_running()` |

| Funktion | Bedeutung |
|---|---|
| `engine.register_handler(name, fn)` | Handler anmelden, höchstens 64 je Ereignis, Name 1 bis 64 Zeichen, nur bekannte Namen |
| `engine.random([m [, n]])` | Zufall der Engine wie `math.random` (ohne Argument Kommazahl in [0,1), `n`: Ganzzahl in [1,n], `m,n`: in [m,n], `0`: 32-Bit-Zahl) |
| `engine.log(...)`, `print(...)` | Zeile ins Log |
| `engine.api` | `"1"` |

Ergänzt wird nach der Regel: ein neues Ereignis oder eine neue Funktion braucht eine Zeile hier, eine in `docs/mods.md`, einen Test und, wenn sie Spielzustand ändert, eine Prüfung gegen Original-Modus (dort läuft kein Skript).

## Vorbilder

Ideen, kein Code: Ladereihenfolge mit "oberster gewinnt" und Meldung jedes Konflikts wie bei Mod-Managern für Bethesda-Spiele und bei OpenMW (dort `content=`/`data=` in `openmw.cfg`, späterer Eintrag gewinnt; hier umgekehrt, weil die Datei von oben nach unten gelesen wird und `Vfs` das schon so tat); lose Dateien neben den Archiven wie die "loose files" bei Bethesda und die PWAD-Überlagerung der Doom-Sourceports (Eintrag nach Namen ersetzt, Archiv bleibt). INI-Regeln (Schlüssel ohne Groß/klein, erster Treffer, Anführungszeichen) wie der INI-Leser in re-stta-engine (`engine/data/ini.h`).

## Offen

- Aktive Mods im Optionsmenü anzeigen: braucht eine Änderung in `engine/ui` (frontend, Optionsbildschirm), die das Paket nicht machen durfte. Vorschlag: `FrontendData` bekommt `const ModSet*`, der Optionsbildschirm listet Name, Version und Autor; `app/preview_ui.cpp` reicht `vfs.mods()` durch.
- Neue Einträge in `texture.pak`/`models.pak` (nur Ersatz, keine neuen Namen).
- Tabellenzeilen für `MOTIONS.PAK`, `sndProfiles.pak`, `Triggers.PAK`, `bin/*.bin`.
- Startausrüstung in den Heldenvorlagen ändert sich nicht durch `Weapon.csv` (die Vorlage trägt eigene Werte); ein Format für Heldenvorlagen fehlt.
- Lua-API über die Ereignisse hinaus: Spielzustand lesen und ändern (Held, Kreaturen, Gegenstände), Oberfläche (Hotbar, Lebensbalken über Gegnern), Eingabe und Steuerung. Jede Funktion kommt als `add_function` des Hosts, mit Werten statt Adressen; sie braucht je eine Zeile in der Tabelle unten und einen Test.
- `kEngineVersion` ist von Hand gepflegt ("0.16"); bei jeder Erweiterung der Mod-Schnittstelle erhöhen. `kLuaApiVersion` ("1") steigt nur, wenn die Lua-Schnittstelle etwas verliert oder ändert.

## Integration

Geänderte bestehende Dateien (Schnittstellen nicht gebrochen, nur ergänzt):

- `engine/assets/vfs.h/.cpp`: Konstruktor lädt `ModSet`, Wurzeln daraus, `set_active_mods`; neu `Vfs::mods()`. `load_order.txt` erlaubt jetzt auch volle Pfade. Dritter Parameter `original_mode` (Vorgabe `false`): leeres `ModSet`, `Vfs::original_mode()`.
- `engine/assets/texture.h/.cpp`: Ersatz im Konstruktor und in `decode`; neu `replaced()`, `replaced_count()`.
- `engine/model/mdl.h/.cpp`: Ersatz in `read_grn`; neu `replaced()`, `replaced_count()`.
- `engine/gamedata/sound_pak.h/.cpp`: Ersatz in `kind`, `ids`, `read`; neu `replaced()`.
- `engine/gamedata/text.h/.cpp`: `load` legt Mod-Texte darüber; neu `set_texts`, `key_id`, `utf8_to_utf16le`.
- `engine/gamedata/weapons.h/.cpp`, `creatures.h/.cpp`: `load` wendet Mod-Zeilen vor dem Parsen an (`parse` unverändert).
- `engine/gamedata/gamedata.cpp`: Items-Zeilen nach der Vererbung.
- `engine/script/script_tree.h/.cpp`: Mod-Funktionen nach dem Laden; neu `set_function`.
- `README.md`, `docs/xp-build.md`: Abschnitt Modding, Bild, Stand Meilenstein 15.

Neue Ordner: `engine/mods/` (Glob in `engine/CMakeLists.txt` erfasst ihn), `mods-example/`, `tools/mods/`. Abhängigkeiten: `mods` braucht nur `core`; `assets`, `model`, `audio`, `gamedata` und `script` hängen an `mods`. Keine Fremdbibliothek, nur XP-SP3-APIs (`FindFirstFileA`, `CRITICAL_SECTION`).

Für `symbols.txt` gibt es nichts (keine Adressen der Exe).
