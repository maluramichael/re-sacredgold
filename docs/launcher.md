# Launcher mit Mod-Manager (Stand 05.12.2026)

`re-sacredgold-launcher.exe` (Quellen in `launcher/`) ist das Fenster, das Spieler vor dem Spiel sehen: Mods ein- und ausschalten, ordnen und installieren, Anzeige einstellen, Spielordner wählen, "Play". Gehört zu Meilenstein 15 (Mods) und 16 (Installer). Gebaut wie Engine und Setup: Win32-Dialog, C++17, v141_xp, statische Runtime, Subsystem 5.01, Manifest `asInvoker` mit Common Controls 6, keine Fremdbibliothek. Aufbau und Kopfzeile nach dem Launcher des STTA Community Patch und dem Setup von re-silver (beide vom selben Autor, Code durfte übernommen werden).

![Launcher mit dem Beispiel-Mod und zwei Test-Mods](images/launcher.png)

Das Bild ist der Fensterinhalt, aufgenommen vom Launcher selbst per `PrintWindow` (`-shot`), im Hintergrundmodus ohne Fokus. Mods-Ordner: der Beispiel-Mod aus `mods-example/` als .zip über `-install` installiert, dazu zwei Test-Mods im Temp-Ordner: "Blade Tweak" ändert dieselbe Waffe und denselben Text (drei Konflikte, Blade Tweak steht oben und gewinnt), "HD Sounds" verlangt Engine 0.17 und ist rot markiert. Der Spielordner wurde für das Bild über ein kurzzeitiges Laufwerk `S:` angegeben.

## Bedienung

| Teil | Was |
|---|---|
| Kopf | Emblem aus `PAK/loading0.bmp` des Spielers (zur Laufzeit mit `ui/bmp` gelesen und auf die hellen Pixel zugeschnitten, nichts davon im Repository), Titel, Engine-Stand (`kEngineVersion`) und Version des Launchers. Fensterbild aus `Sacred.exe` des Spielers wie beim Setup |
| Sacred Gold folder | Vorgabe in dieser Reihenfolge: `-data`, `game_dir` aus `launcher.ini`, `SacredDir` aus dem Apps-Eintrag des Setups, GOG-Registry (`setup/game_check` `find_gog_dir`), Ordner der Exe, `..\game` (Entwicklung). Prüfung mit `setup::check_game_dir` (Dateien und SHA256), Ergebnis in der Zeile darunter. Ohne Spieldaten bleibt "Play" aus |
| Mods | ListView mit Kontrollkästchen (aktiv), Name, Version, Autor aus `mod.ini`, Status. Grau: ausgeschaltet; rot: Ordner fehlt oder `min_engine` größer als die Engine ("Needs engine 0.17 (this is 0.15)"). "Move up"/"Move down" ordnen, oben gewinnt. Darunter Name, Version, Autor, Ordner, Mindestversion und Beschreibung des gewählten Mods |
| Conflicts | Was mehrere aktive Mods zugleich ersetzen, mit Gewinner: Texturen, Modelle, Töne, Texte, Tabellenzellen, übrige Dateien und NetScript-Funktionen. Zusätzlich je aktivem Mod mit zu hoher Mindestversion ein Hinweis, dass die Engine ihn überspringt. Wird bei jedem Umschalten und Verschieben neu berechnet |
| Install .zip... | Mod aus einer .zip in den Mods-Ordner (Regeln unten), danach aktiv hinter dem letzten aktiven Mod |
| Open folder | öffnet den Mods-Ordner im Explorer (`ShellExecute` "open", legt ihn bei Bedarf an) |
| Refresh | liest den Mods-Ordner neu (nach Änderungen von Hand) |
| Display | Auflösung (Liste aus `EnumDisplaySettings`, frei eintippbar als `2560 x 1080`), Fenster/randlos/exklusives Vollbild, Renderer Automatik/Direct3D 9/GDI, UI-Maßstab (Auto oder fester Höchstfaktor; ein anderer Wert aus `sacred.ini` erscheint als eigener Eintrag), ganzzahliger Maßstab, VSync |
| Multiplayer | Master-Server (`host:port`, Vorgabe `malura.de:26181`, leer = keiner), Spielername, UDP-Port des Hosts; geprüft mit denselben Regeln wie beim Lesen von `sacred.ini` (`parse_settings`), ungültige Werte werden mit Meldung abgelehnt (docs/module-net.md) |
| Close the launcher when the game starts | Launcher schließt nach "Play" oder bleibt offen |
| Save / Play / Exit | "Save" schreibt `sacred.ini`, `mods/load_order.txt` und `launcher.ini`. "Play" speichert ebenso und startet die Engine. "Exit" fragt bei ungespeicherten Änderungen nach |

"Play" startet `re-sacredgold.exe` neben dem Launcher (installiert vom Setup), sonst `sacred.exe` (Entwicklung, `.local/bin`), mit `-data "<spielordner>" -mods "<mods-ordner>"` und den Zusatzargumenten aus `launcher.ini` (`args`). Arbeitsordner ist der Ordner des Launchers.

Kommandozeile (auch für Tests):

```
re-sacredgold-launcher.exe [-data <spielordner>] [-mods <ordner>] [-background]
                           [-install <mod.zip>] [-select <n>] [-shot <bild.png> [-quit]] [-play]
```

`-install` installiert beim Start (bei vorhandenem Ordner ohne Rückfrage überschreibend im Hintergrundmodus) und speichert die Ladereihenfolge sofort, `-select` wählt eine Zeile der Liste, `-shot` nimmt nach 0,8 s den Fensterinhalt als PNG auf, `-quit` beendet danach, `-play` drückt "Play" nach 0,5 s.

## Dateien des Launchers

| Datei | Ort | Inhalt |
|---|---|---|
| `sacred.ini` | neben dem Launcher (`default_settings_path` aus `ui/settings`, derselbe Ort wie bei der Engine) | Anzeige, Format der Engine (`engine/ui/settings.h`), gelesen und geschrieben mit `load_settings`/`save_settings`. Die Musiklautstärke bleibt unverändert erhalten |
| `mods/load_order.txt` | Mods-Ordner (`-mods`, sonst `mods` neben dem Launcher) | Ladereihenfolge, siehe unten |
| `launcher.ini` | neben dem Launcher | `game_dir` (nur wenn von der Vorgabe abweichend), `close_on_play` (Vorgabe 1), `args`. Gelesen mit `parse_mod_ini` der Engine |

## Entscheidungen

- **Ausgeschaltete Mods als Kommentar in `load_order.txt`, keine eigene Datei.** Der Launcher schreibt aktive Mods als Zeile und ausgeschaltete als `# <ordner>` an ihrer Stelle. Die Engine überspringt Zeilen mit `#` ohnehin (`ModSet::load`), es braucht also keine Änderung an ihr, und beim Wiedereinschalten bleibt der Platz in der Reihenfolge erhalten. Eine Kommentarzeile gilt nur dann als ausgeschalteter Mod, wenn hinter dem `#` genau ein vorhandener Ordner steht; Kopfzeilen und eigene Kommentare werden so nicht zu Mods. Der Launcher schreibt die Datei ganz neu, eigene Kommentare von Hand gehen dabei verloren (in der Kopfzeile erklärt).
- **Ordner, die nirgends stehen,** erscheinen ausgeschaltet am Ende der Liste (nach Namen sortiert, ohne Ordner mit `.` am Anfang). Ein frisch hineinkopierter Mod wirkt also erst, wenn man ihn einschaltet.
- **Fehlende Ordner** (aktive Zeile, Ordner weg, z. B. abgezogenes Laufwerk) bleiben rot in der Liste und in der Datei, damit die Reihenfolge nicht verloren geht. Ausgeschaltet verschwinden sie beim nächsten Lesen.
- **Neu installierte Mods kommen hinter den letzten aktiven Mod**, nicht an die Spitze: vorhandene Mods behalten ihren Vorrang, der neue gewinnt erst, wenn man ihn hochschiebt.
- **Konflikte mit dem Code der Engine:** `find_conflicts` lädt die aktiven Mods in der Reihenfolge des Fensters über `ModSet::load_lines` (dieselbe Zusammenführung wie beim Spielstart) und nimmt `ModSet::conflict_list`. NetScript-Konflikte entstehen in der Engine erst beim Laden eines Skriptbaums (`script/script_tree.cpp`); der Launcher übersetzt dafür die `.nsa`-Dateien mit dem Assembler der Engine (`script::assemble`) und vergleicht die Funktionsnamen in derselben Reihenfolge. Mods mit zu hoher Mindestversion nehmen wie in der Engine nicht teil.
- **Konfliktzeilen** zeigen den Schlüssel wie im Log der Engine (`textures/UI_MAIN_SKY`, `tables/weapon 7901.price`, `text/us: 7901`, `netscript bin/netscript: Name`), nur "wins over" statt "gewinnt vor", weil die Oberfläche englisch ist.
- **Spielordner und Mod-Texte:** Die Engine öffnet Pfade mit den A-Funktionen (Codepage des Systems). Der Launcher arbeitet intern mit UTF-16, wandelt Pfade aber nach ANSI und lehnt Ordner ab, deren Namen sich nicht abbilden lassen (`WC_NO_BEST_FIT_CHARS`), statt die Engine mit einem verfälschten Pfad zu starten. Texte aus `mod.ini` sind UTF-8.
- **Hintergrundmodus** (`SACRED_BACKGROUND=1` oder `-background`, `core/background.h`): Der Dialog wird unsichtbar angelegt (`CreateDialogParam` ohne `WS_VISIBLE`), dann mit `SW_SHOWNOACTIVATE` gezeigt und mit `SetWindowPos(HWND_BOTTOM, SWP_NOACTIVATE)` ganz nach hinten gelegt wie `platform/window.cpp`. `WM_INITDIALOG` gibt dann FALSE zurück (kein Fokus auf ein Steuerelement), Rückfragen und Fehlermeldungen erscheinen nicht (Vorgabeantwort, Meldung nur in `OutputDebugString`). "Play" gibt der Engine `SW_SHOWNOACTIVATE` mit, sie erbt die Variable und öffnet sich selbst hinten.
- **Kein `-ini`:** Launcher und Engine liegen im selben Ordner und teilen sich `sacred.ini`; ein abweichender Ort müsste beiden mitgegeben werden.

## Mods aus .zip

Eigener ZIP-Leser (`launcher/zip.h/.cpp`) nach PKWARE `APPNOTE.TXT` 6.3: Ende des zentralen Verzeichnisses rückwärts suchen (22 Byte plus bis zu 65.535 Byte Kommentar), zentrales Verzeichnis (46 Byte je Eintrag), lokaler Kopf (30 Byte). Methoden 0 und 8, Deflate mit dem eigenen Inflate aus `core/inflate`, CRC-32 aus `core/image_file`. Gelesen wird stückweise über `RandomAccessFile`. Abgelehnt: ZIP64, Verschlüsselung, andere Methoden, mehrteilige Archive, Einträge über 512 MB.

Installieren (`install_mod_zip`):

1. Jeder Name wird mit `safe_zip_path` geprüft. Ein einziger unsicherer Name lehnt das ganze Archiv ab, bevor etwas geschrieben wird: Teile `..`, absolute Pfade (`/x`, `\\server`), Laufwerke (`C:`), Doppelpunkt überhaupt (auch alternative Datenströme `a.txt:x`), Steuer- und in Windows verbotene Zeichen, Teile aus Punkten und Leerzeichen oder mit Punkt/Leerzeichen am Ende (Windows schneidet sie ab, `.. ` wäre ein verkleidetes `..`), Gerätenamen (`CON`, `NUL`, `COM1` auch mit Endung). Backslashes gelten als Trenner.
2. Unix-Verknüpfungen (externe Attribute `S_IFLNK`) und `__MACOSX/` werden übergangen.
3. Liegen alle Dateien unter einem gemeinsamen Ordner, wird er der Mod-Ordner; sonst der Name der .zip ohne Endung.
4. Gibt es den Ordner schon, fragt der Launcher; mit Ja werden die Dateien des Archivs ersetzt, andere Dateien im Ordner bleiben.
5. Alle Einträge werden vor dem Schreiben einmal ganz entpackt und geprüft (Größe, CRC-32). Ein kaputtes Archiv hinterlässt keinen halben Mod. Geschrieben wird mit den W-Funktionen, Namen in UTF-8 (Bit 11) oder Codepage 437.

Eine Sammlung mehrerer Mods in einer .zip (wie `mods-example/` mit `load_order.txt`) wird als ein Mod installiert; das bleibt offen.

## Tests (`tests/test_launcher.cpp`)

Alle mit Testdateien im Temp-Ordner, ohne Fenster. Am 05.12.2026 bestanden, zusammen mit dem ganzen `sacred_test` gegen die GOG-Daten (`SACRED_BACKGROUND=1`, 0 Fehler).

| Fall | Prüft |
|---|---|
| `launcher_zip_reader` | eigener Test-ZIP-Schreiber: Ordnereintrag, gespeicherter Eintrag, Deflate-Eintrag (Strom von zlib, feste Huffman-Codes mit Rückverweisen) mit dem eigenen Inflate, CRC wie zlib, falsche CRC wirft, Datei ohne Verzeichnisende wirft; `safe_zip_path` bereinigt `\`, `./`, `//` und lehnt 13 böse Namen ab |
| `launcher_install_zip` | gemeinsamer Ordner wird Mod-Ordner, `__MACOSX` übergangen, vorhandener Ordner gemeldet, Überschreiben ersetzt nur Dateien des Archivs, lose Dateien unter dem Namen der .zip; `..`, `C:/`, `/` und falsche CRC schreiben nichts; der Beispiel-Mod aus `mods-example/beispiel` als .zip installiert, in die Liste aufgenommen, `load_order.txt` gespeichert und von `ModSet::load` geladen (Himmel ersetzt), keine Konflikte |
| `launcher_mod_list` | `load_order.txt` mit aktiver, ausgeschalteter, fehlender und doppelter Zeile, Ordner ohne Eintrag sortiert hinten, versteckter Ordner fehlt, deutsche `mod.ini`-Schlüssel, `too_new`; Hoch/Runter mit Rändern; Schreiben in der Form oben, neu gelesen gleich, die Engine liest die Datei richtig; `add_installed` |
| `launcher_conflicts` | zwei Mods mit gleicher Textur, Tabellenzelle, Text und NetScript-Funktion: genau vier Konflikte mit dem oberen als Gewinner, ein dritter Mod mit `min_engine = 99.0` nimmt nicht teil; nach dem Tauschen gewinnt der andere; ausgeschaltet keine Konflikte |
| `launcher_settings` | `sacred.ini` mit Werten von Hand lesen, schreiben, Rundreise (Lautstärke bleibt), `launcher.ini` Rundreise und Vorgaben, Auflösungen `1920 x 1080`, `2560x1080`, `800*600` und Ablehnungen, Kommandozeile der Engine (kein Backslash vor dem Anführungszeichen) |

Von Hand geprüft (Entwicklungsrechner, Windows 11, alles im Hintergrundmodus):

- Bild oben per `-install`, `-select 1`, `-shot`, `-quit`; die .zip dafür kam aus `Compress-Archive` (echtes Deflate eines fremden Packers, vom eigenen Inflate gelesen).
- "Play" per `-play` in einer Kopie mit `re-sacredgold.exe`: `sacred.ini`, `launcher.ini` und `load_order.txt` geschrieben, die Engine startet mit `-data` und `-mods`, lädt den Beispiel-Mod und liest die `sacred.ini` des Launchers, der Launcher schließt sich.
- Setup still installiert (`/S /game`): `re-sacredgold-launcher.exe` im Programmordner, `re-sacredgold.lnk` zeigt auf den Launcher, `re-sacredgold (direct).lnk` auf die Engine mit `-data`. Der installierte Launcher findet den Spielordner über `SacredDir`. Danach `/S /uninstall`: Ordner, Startmenü-Ordner und Apps-Eintrag weg.
- `dumpbin /imports`: COMCTL32 (`InitCommonControlsEx`), COMDLG32 (`GetOpenFileNameW`), SHELL32, ole32, USER32 (darunter `PrintWindow`, ab XP), GDI32, ADVAPI32 (Registry, CryptoAPI aus `game_check`), KERNEL32 mit derselben CRT-Liste wie die Engine. Keine API ab Vista. Betriebssystem- und Subsystem-Version 5.01.
- Nicht geprüft: Bedienung mit Maus und Tastatur von Hand (Klicks an das Fenster sind im Hintergrundbetrieb nicht erlaubt), XP-Testrechner, hohe DPI-Stufen.

## Integration

Neue Dateien: `launcher/` (`main.cpp`, `launcher_logic.h/.cpp`, `zip.h/.cpp`, `launcher.rc`, `resource.h`, `launcher.manifest`, `CMakeLists.txt`), `tests/test_launcher.cpp`, `docs/launcher.md`, `docs/images/launcher.png`. Die Typen liegen in `sacred::launcher`, außerhalb von `engine/` (von `tools/check-names.ps1` nicht erfasst, Namen trotzdem eindeutig).

Geänderte bestehende Dateien:

- `engine/mods/mod_set.h/.cpp`: neu `ModSet::load_lines` (Ladereihenfolge aus Zeilen statt Datei; `load` ruft es auf), `ModConflict` und `conflict_list()` (Konflikte zerlegt, gleiche Reihenfolge wie `conflicts()`), `script_dirs()`, `mod_folder_path` und `read_mod_info` (vorher Teil von `load`). Verhalten der Engine unverändert, alle `mods_*`-Tests bestehen.
- `CMakeLists.txt`: `add_subdirectory(launcher)`.
- `tests/CMakeLists.txt`: `sacred_test` linkt `sacred_launcher_logic`.
- `setup/CMakeLists.txt`, `setup/resource.h`, `setup/setup.cpp`: Launcher als zweite Payload (`RCDATA` 2001), Startmenü und Desktop auf den Launcher, neuer Eintrag "re-sacredgold (direct)", Deinstallation entfernt den Launcher, "Open the launcher now?" nach dem Installieren.
- `tools/build.ps1`: kopiert `re-sacredgold-launcher.exe` nach `.local/bin`.
- `docs/installer.md`, `docs/mods.md`, `docs/xp-build.md`, `README.md`, `progress/features.txt`: Launcher beschrieben, Stand.

## Offen

- Sammlungen mehrerer Mods in einer .zip, Mods löschen aus dem Launcher, Ziehen und Ablegen von .zip-Dateien.
- Musiklautstärke im Launcher (bisher nur im Optionsmenü der Engine).
- Eingabefeld für Zusatzargumente (bis dahin `args` in `launcher.ini`).
- XP-Testrechner und Bedienung von Hand.
