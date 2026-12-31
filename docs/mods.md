# Mods für re-sacredgold

Stand 05.12.2026 (Meilenstein 15). Diese Anleitung ist für Modder: welche Ordner, welche Formate, welche Regeln. Die Technik dahinter steht in `docs/module-mods.md`.

Das Original kennt keine Mods: Mods wie Raven Rock schreiben dort die Pfade in der Exe um (openheilig `formats/pak-containers.md`, "There is no DLC/ override in retail"). Unsere Engine bringt die Überlagerung von sich aus mit, ohne dass ein Archiv angefasst wird.

## Schnellstart

1. Neben `sacred.exe` einen Ordner `mods` anlegen (oder einen anderen Ordner mit `sacred.exe -mods <ordner>` angeben).
2. Darin einen Ordner je Mod, z. B. `mods/meinmod/`.
3. In `mods/load_order.txt` den Ordnernamen eintragen.
4. Starten. `sacred.log` neben der Exe nennt die aktiven Mods, was sie ersetzen und jeden Konflikt.

**Im Original-Modus sind keine Mods geladen.** Der Original-Modus (`-original`, Haken "Original mode" im Launcher oder `original_mode=1` in der `sacred.ini`) und die unbeaufsichtigten Läufe (`-autopilot`, `-showcase`) zeigen das Spiel wie das Original; weder Daten (Texturen, Modelle, Töne, Texte, Tabellen, Dateien, NetScript) noch Lua-Skripte werden geladen, auch nicht mit `-mods <ordner>`. Das Log sagt dann "Mods: aus im Original-Modus". Zum Ausprobieren eines Mods den Original-Modus ausschalten.

Für Spieler geht das bequemer mit dem Launcher (`re-sacredgold-launcher.exe`, `docs/launcher.md`): Mods aus einer .zip installieren, ein- und ausschalten, ordnen und die Konflikte sehen, bevor das Spiel startet. Er schreibt dieselbe `load_order.txt`; ausgeschaltete Mods stehen darin als Kommentar `# <ordner>`.

Ausprobieren mit dem Beispiel-Mod aus dem Repository (Abendhimmel im Hauptmenü, neuer Menütext, stärkere Startwaffe der Seraphim):

```
sacred.exe -mods <repo>/mods-example -preview menu
```

![Hauptmenü mit Beispiel-Mod](images/mod-example.jpg)

## Ladereihenfolge: `load_order.txt`

```
# Kommentar
meinmod
grosser_mod
D:/Spiele/Mods/geteilter_mod
```

Die Datei ist UTF-8, Ordnernamen dürfen alle Zeichen tragen, die Windows erlaubt. Eine Zeile, die kein gültiges UTF-8 ist, wird unter Windows in der Codepage des Systems gelesen.

- Eine Zeile je Mod-Ordner, relativ zum Mods-Ordner oder als voller Pfad.
- **Voraussetzungen und Ausschluss** (`mod.ini`): `requires = basis>=1.2, anderes` nennt Mods nach Ordnernamen, mit Mindestversion (gepunktete Zahlen); fehlt eine, übergeht die Engine den Mod und alle, die ihn brauchen. `incompatible = ordner` schließt aus, in beide Richtungen: der untere der beiden entfällt. Steht eine Voraussetzung über ihrem Mod, rückt sie direkt darunter, damit der abhängige Mod sie überschreibt. Log und Launcher nennen den Grund. Deutsche Schlüssel: `benoetigt`, `unvertraeglich`.
- **Die oberste Zeile gewinnt.** Liefern zwei Mods dasselbe (dieselbe Textur, denselben Text, dieselbe Tabellenzelle, dieselbe Datei), gilt der weiter oben stehende; das Log meldet es als `Mod-Konflikt: textures/FOO: "Mod A" gewinnt vor "Mod B"`.
- Leere Zeilen und Zeilen mit `#` zählen nicht. Fehlende Ordner, doppelte Zeilen und Mods mit zu hoher Mindestversion werden übersprungen (`Mod übersprungen: ...` im Log).

## Beschreibung: `mod.ini`

```ini
[mod]
name = Mein Mod
version = 1.2
author = Ich
description = Was der Mod tut, in einer Zeile
min_engine = 0.15
script = main.lua
api = 1
```

Alle Schlüssel sind freiwillig; deutsche Namen gehen auch (`autor`, `beschreibung`, `mindestversion`). Ohne `name` gilt der Ordnername. `min_engine` ist die kleinste Engine-Version, mit der der Mod läuft; die Engine nennt ihre im Log (`Mods: 1 aktiv (...), Engine 0.16`). Ist die Engine älter, wird der Mod übersprungen. `script` und `api` gehören zu Lua-Mods (Abschnitt unten): `script` ist die Lua-Datei im Mod-Ordner, `api` die Version der Lua-Schnittstelle, für die der Mod geschrieben ist (diese Engine: `1`). Ein Mod mit neuerer `api` gilt wie einer mit zu hoher `min_engine` als nicht ladbar und wird übersprungen; der Launcher zeigt ihn rot. Groß- und Kleinschreibung der Schlüssel ist egal, Kommentare beginnen mit `;` oder `#`, der erste Eintrag eines Schlüssels gilt.

## Was ein Mod-Ordner enthalten kann

Groß- und Kleinschreibung der Datei- und Ordnernamen ist überall egal.

| Ablage im Mod | Ersetzt | Hinweise |
|---|---|---|
| `textures/<NAME>.png` oder `.tga` | jeden Eintrag `<NAME>.<endung>` in `PAK/texture.pak` und `texture03.pak` | Name ohne Endung, also `UI_MAIN_SKY.png` für `UI_MAIN_SKY.TGA` und `MIX0001.png` für `MIX0001.444`. Liegen PNG und TGA im selben Mod, gilt das PNG |
| `models/<NAME>.grn` | den Eintrag `<NAME>.GRN` in `PAK/models.pak` und `models03.pak` | Granny 1.2b wie im Archiv; gilt für Modelle und Bewegungen |
| `sounds/<nummer>.wav` oder `.mp3` | den Ton dieser Nummer in `PAK/sound.pak` | auch leere Plätze unter 50.000 |
| `text/<sprache>.txt` | Texte in `scripts/<sprache>/global.res` | die GOG-Fassung hat nur `us` |
| `tables/Items.csv`, `Weapon.csv`, `Creature.csv` | einzelne Sätze in `PAK/Items.pak`, `Weapon.pak`, `Creature.pak` | nur die Spalten, die man angibt |
| `netscript/<verzeichnis>/*.nsa` | einzelne NetScript-Funktionen nach Namen | z. B. `netscript/bin/NetScript/meine.nsa` |
| die Datei aus `script` in `mod.ini` (z. B. `main.lua`) | nichts, sie ändert Logik | Lua-Skript, siehe "Lua-Skripte" |
| `mod.ini`, `readme*`, `liesmich*` | nichts | gehören zum Mod |
| jede andere Datei | die Datei gleichen Pfads im Spielverzeichnis | z. B. `bin/Balance.bin` oder ein ganzes Archiv `PAK/mixed.pak` |

### Texturen

- **PNG**: alle Farbtypen (Grau, RGB, Farbtabelle, mit und ohne Alpha), 1 bis 16 Bit, mit und ohne Zeilensprung. Transparenz über den Alphakanal oder `tRNS`.
- **TGA**: Echtfarbe 15/16/24/32 Bit, Graustufen 8 Bit, Farbtabelle 8 Bit, jeweils ungepackt oder RLE; erste Zeile oben oder unten. 24 Bit ist deckend; ein 32-Bit-TGA, dessen Alpha überall 0 ist und das keine Alpha-Bits angibt, gilt ebenfalls als deckend.
- **Gleiche Größe wie das Original verwenden.** Die Engine nimmt jede Größe, aber Atlanten (Oberfläche, Bodenkacheln, `MIX....444`) werden in Pixeln ausgeschnitten; ein anders großes Bild verschiebt dann die Ausschnitte. Das Log warnt: `Mod-Textur X: 512x128 statt 1024x256 wie im Original`.
- Den Namen und die Größe einer Textur zeigt die Prüfansicht `sacred.exe -preview textures -gallery <nummer>`.

### Texte: `text/us.txt`

```
# Kommentar
UI_MAINMENU_CAMPAIGN_SACRED=Ancaria at Dusk
1043=Options
7901=Blade of the Evening Star
0x1A2B3C=Text mit roher Kennung
```

- UTF-8 (mit oder ohne BOM). Je Zeile `schlüssel=text`, Leerzeichen um das `=` zählen nicht.
- Schlüssel ist der Name, unter dem das Spiel den Text sucht: ein Name wie `UI_OK` oder eine Zahl wie `1043`. Namen von Kreaturen und Gegenständen sind die Zahl ihres Typs (`7901` ist "Blade of Haste"). `0x...` setzt die Kennung in `global.res` direkt.
- `\n` ist ein Zeilenumbruch, `\t` ein Tabulator, `\\` ein Backslash.
- Unbekannte Schlüssel legen neue Texte an (für neue Skripte). Innerhalb einer Datei gilt bei doppelten Schlüsseln die letzte Zeile.

### Tabellen: `tables/<datei>.csv`

```
# Kommentar
id,damage_min_0,damage_max_0,price
7901,30,36,250
```

- Erste Zeile: Spaltennamen, eine davon `id`. Trennzeichen `,` oder `;` (wird an der Kopfzeile erkannt, Excel mit deutscher Einstellung schreibt `;`). Felder mit Trennzeichen in `"..."`, `""` ist ein Anführungszeichen.
- `id` ist bei `Items.csv` der Typplatz (0 bis 32.767), bei `Weapon.csv` der Item-Typ, bei `Creature.csv` die Kennung der Kreatur.
- **Leere Zellen ändern nichts.** Ein Mod setzt nur, was er braucht; zwei Mods dürfen verschiedene Spalten derselben Zeile ändern.
- Zahlen dezimal oder `0x...`, Kommazahlen mit Punkt. Werte außerhalb des Felds (z. B. 70000 in einem 16-Bit-Feld) werden mit Logzeile abgelehnt.
- Unbenannte Stellen gehen über `<typ>@<offset>`, z. B. `u8@0x1e` oder `i16@0x30` (Typen `u8 i8 u16 i16 u32 i32 f32`).
- `Weapon.pak` und `Creature.pak` werden vor dem Einlesen geändert, `Items.pak` nach der Überlagerung durch `Items03.pak` und der Vererbung der Waffentypen; die Zeilen des Mods haben also das letzte Wort.
- Achtung: die Startausrüstung eines neuen Helden bringt ihre Werte in `Templates/Hero0x.ptx` selbst mit. Eine Zeile in `Weapon.csv` ändert den Typ für alles, was die Engine neu erzeugt (Beute, Händler), nicht den Gegenstand in der Vorlage.

Spalten (Namen wie in `engine/gamedata/items.h`, `weapons.h`, `creatures.h`; mehrteilige Felder mit `_0`, `_1` ...):

| Datei | Spalten |
|---|---|
| `Items.csv` | `kind`, `item_class`, `subclass`, `flags_word`, `mini_atlas`, `texture`, `color`, `sprite`, `hit_size`, `book_text`, `resource_id`, `sound_profile`, `category`, `light_radius`, `name` (32), `angle`, `shadow_cell`, `shadow_x`, `shadow_y`, `shadow_shape`, `shadow_size`, `effect_texture`, `gib_set` |
| `Weapon.csv` | `preview_scale`, `preview_rotation_0..2`, `preview_offset_0..2`, `width`, `height`, `weapon_kind`, `event_sets_0..3`, `set_number`, `parent`, `name` (64), `flags`, `price`, `sockets_0..7`, `required_level`, `required_0..3`, `level`, `skill`, `skill_level`, `damage_min_0..3`, `damage_max_0..3` (physisch, Feuer, Magie, Gift), `attack`, `defense`, `value_30`, `resist_0..3`, `bonus_condition_0..7`, `bonus_effect_0..7`, `bonus_value_0..7`, `smith_level` |
| `Creature.csv` | `creature_class`, `flags`, `exp_a`, `exp_b`, `base_0..5` (Stärke, Widerstand, Geschick, phys. Abwehr, mag. Abwehr, Charisma), `skills_0..1`, `skills_extra_0..15`, `speed_walk`, `speed_run`, `bonus_kind_0..5`, `bonus_target_0..5`, `bonus_value_0..5`, `bonus_class_0..5`, `damping_<art>_<stufe>` (Art 0..3, Schwierigkeit 0..4) |

### Skripte: `netscript/<verzeichnis>/*.nsa`

Fast der ganze Inhalt der Welt steckt in NetScript (Kreaturen, Spawns, Beute, Quests, Dialoge, Auslöser; `docs/module-script.md`). Ein Mod kann einzelne Funktionen eines Skriptverzeichnisses ersetzen oder neue anlegen, ohne die ganzen `FunkCode.bin`/`Vectoren.bin` mitzuliefern.

- Verzeichnis wie im Spiel: `netscript/bin/NetScript/`, `netscript/bin/TYPE_NPC_SERAPHIM/`, `netscript/bin/Addon/NetScript/` ... (die 20 Verzeichnisse stehen in `docs/module-script.md`).
- Die Textform ist die des Disassemblers. Eine vorhandene Funktion als Vorlage holen:

```
sacred.exe -preview mods -tree bin/TYPE_NPC_SERAPHIM -function QIS_OnEnter1 -out QIS_OnEnter1.nsa
```

  (`-function *` schreibt alle Funktionen des Verzeichnisses.) Die Datei kann unverändert in den Mod; geänderte Zeilen werden beim Start übersetzt.
- Aufbau:

```
; Kommentar
funktion "Beispiel_Abendstern"
  IncVar 01:"BeispielZaehler" 0B:1
  IF 48:5,"BeispielZaehler"
  AddGold 0B:100
ende
```

  Je Zeile ein Datensatz: Typname (Tabelle in `docs/module-script.md`), dann Operanden `TT` oder `TT:wert` mit dem Tag in Hex. Werte: `5`, `(3236,2511,1)`, `"Text"`, `5,"Name"`, `@"Positionsname"`, `$"Variablenname"`; in Zeichenketten `\xNN` für ein Byte. Sonderformen `DialogEintrag "Name" fn=<n> bild=<n>` und `BlockWahl <n>`.
- Gibt es die Funktion schon (Name ohne Rücksicht auf Groß-/Kleinschreibung), ersetzt der Mod ihren Code; sie behält ihre Nummer, Quests und Dialoge zeigen weiter auf sie. Sonst entsteht eine neue Funktion, die andere Skripte mit `CallFunktion 01:"Name"` aufrufen. `quest=<n>` und `region=<n>` in der Kopfzeile setzen die Zuordnung, ohne sie bleibt die des Originals.
- Fehler stehen mit Datei und Zeile im Log; eine Funktion mit Fehler bleibt weg, die übrigen gelten.
- Grenzen von NetScript selbst: keine Ausdrücke außer `+Var()`-Namen, keine Schleifen außer ToBegin, nur ganzzahlige Variablen. Eigene Logik schreibt man in Lua (nächster Abschnitt).

## Lua-Skripte

Ein Mod kann Logik mit Lua 5.4 mitbringen. In der `mod.ini` stehen `script = main.lua` und `api = 1`; die Datei liegt im Mod-Ordner. Die Engine startet je Mod eine eigene Lua-Maschine und lädt die Datei beim Beginn einer Sitzung. Im Original-Modus (`-original`, Haken im Launcher) und im Autopiloten werden keine Skripte geladen, ebenso wenig wie die Daten des Mods (siehe Schnellstart).

```lua
-- main.lua
local frames = 0

engine.register_handler("on_game_start", function()
  engine.log("Los geht's, Würfel: " .. engine.random(1, 6))
end)

engine.register_handler("on_frame", function(dt)
  frames = frames + 1
  if frames % 1000 == 0 then engine.log(frames .. " Bilder") end
end)
```

| Was | Bedeutung |
|---|---|
| `engine.register_handler(name, fn)` | meldet `fn` für ein Ereignis an; mehrere Handler je Ereignis laufen in der Reihenfolge der Anmeldung. Unbekannte Ereignisnamen sind ein Fehler |
| `on_game_start()` | die Sitzung beginnt (neues Spiel oder geladener Spielstand) |
| `on_frame(dt)` | jedes Spielbild, solange das Spiel läuft; `dt` in Sekunden |
| `engine.random([m [, n]])` | Zufall der Engine, Aufruf wie `math.random` (Kommazahl in [0,1), Ganzzahl in [1,n] oder [m,n]); `math.random` gibt es nicht |
| `engine.log(...)`, `print(...)` | schreiben ins `sacred.log` ("Mod <Name>: ..."), höchstens 100 Zeilen je Aufruf |
| `engine.api` | Version der Schnittstelle (`"1"`) |

Verfügbar sind `string` (ohne `string.dump`), `table`, `math` (ohne `random`, `randomseed`), `utf8`, `coroutine` und die Grundfunktionen von Lua. Es gibt kein `io`, `os` (auch keine Uhr), `debug`, `package` und `require`, kein `dofile` und `loadfile`; `load` nimmt nur Text, nie Bytecode. Ein Mod kann keine Dateien öffnen, keine Bibliotheken laden und keine Adressen des Spiels lesen oder schreiben. Das Spiel selbst (Helden, Kreaturen, Oberfläche) ist in dieser Fassung noch nicht über Lua erreichbar; die Schnittstelle wächst mit neuen Ereignissen und Funktionen, ohne dass sich `api` ändert.

Grenzen je Aufruf: höchstens 2 Mio. Befehle der Lua-Maschine und 48 MB Speicher je Mod. Wirft ein Mod einen Fehler oder überschreitet er eine Grenze, steht eine Meldung im Log, der Mod wird für den Rest der Sitzung angehalten, und alle anderen Mods und das Spiel laufen weiter. Mods laufen in umgekehrter Ladereihenfolge: der oberste Mod bekommt jedes Ereignis zuletzt und hat damit das letzte Wort.

Wiederholbar: bei gleicher Folge von Ereignissen und Argumenten tut ein Mod immer dasselbe. Der Zufall kommt aus `engine.random` (je Mod eine eigene Folge aus dem Startwert der Sitzung); es gibt keine Uhr und kein Datum. Die Ereignisse selbst sind es nur so weit wie das Spiel: `on_frame(dt)` bekommt die Bildzeit, die auch die Spiellogik benutzt (gemessen, höchstens 0,1 s; im Testskript und im Zeitraffer fest 1/60 s). Ein Mod, der `dt` aufsummiert oder Bilder zählt, hängt deshalb wie die Spiellogik von der Bildrate ab. Der Zustand eines Mods gilt für eine Sitzung: es wird nichts gespeichert, und nach dem Laden eines Spielstands beginnt jeder Mod von vorn (mit der Zufallsfolge aus dem Startwert dieses Spielstands). Man verlässt sich nicht auf die Reihenfolge von `pairs()` über Tabellen und Funktionen als Schlüssel und gibt keine Adressen aus (`tostring(tabelle)`, `string.format("%p")`): beides hängt vom Speicher ab. Mustersuche (`string.find` und Verwandte) und `table.sort` laufen in C ohne Befehlszähler, ein böswilliger Mod kann damit länger rechnen als erlaubt. Einzelheiten: `docs/module-mods.md`.

## Beispiel-Mod

`mods-example/` im Repository ist ein Mods-Ordner mit zwei Mods, `beispiel` (Daten) und `lua-beispiel` (Lua-Skript, schreibt beim Start und alle 1000 Bilder eine Zeile ins Log, `lua-beispiel/main.lua`):

| Datei | Wirkung |
|---|---|
| `load_order.txt` | aktiviert `beispiel` und `lua-beispiel` |
| `beispiel/mod.ini` | Name, Version, Autor, Beschreibung, `min_engine = 0.15` |
| `beispiel/textures/UI_MAIN_SKY.png` | eigener Abendhimmel mit Mond und Sternen statt des Taghimmels im Hauptmenü (1024x256, gemalt von `tools/mods/make_example_sky.py`) |
| `beispiel/text/us.txt` | erster Menüeintrag "Ancaria at Dusk" statt "Ancaria Campaign", die Klinge der Hast heißt "Blade of the Evening Star" |
| `beispiel/tables/Weapon.csv` | Klinge der Hast (Typ 7901, Startwaffe der Seraphim): Schaden 30-36 statt 21-23, Preis 250 |
| `beispiel/netscript/bin/NetScript/beispiel.nsa` | neue Funktion `Beispiel_Abendstern` (zählt eine Variable hoch) |

Benutzen: Inhalt von `mods-example/` nach `mods/` neben `sacred.exe` kopieren (oder `-mods <repo>/mods-example`). Das Log zeigt dann:

```
Mods: 2 aktiv (...\load_order.txt), Engine 0.16
  1. Beispiel-Mod: Abendhimmel 1.0 von re-sacredgold [beispiel]: Abendhimmel im Hauptmenü, ...
  2. Beispiel-Mod: Lua-Skript 1.0 von re-sacredgold [lua-beispiel]: Zählt Spielbilder und würfelt ...
Mod-Inhalt: 2 Mods: 1 Texturen, 0 Modelle, 0 Töne, 2 Texte, 1 Tabellenzeilen, 1 Skriptdateien, 0 Dateien
Mods: 1 Einträge in ...\PAK\texture.pak durch lose Bilder ersetzt
Mods: 2 Texte für "us" gesetzt (0 neu)
Mods: 1 Sätze in Weapon geändert
```

Der Test `mods_example` in `tests/test_mods.cpp` prüft, dass der Mod so lädt.

## Was (noch) nicht geht

- Neue Einträge in Archiven (eine Textur unter neuem Namen, ein neues Modell): nur Ersetzen. Neue Texte und neue Skriptfunktionen gehen.
- Tabellenzeilen für `MOTIONS.PAK`, `sndProfiles.pak`, `Triggers.PAK` und die `bin/*.bin`-Tabellen: nur als ganze Datei.
- Die aktiven Mods im Optionsmenü anzeigen: offen (braucht eine Änderung im Paket ui); bis dahin zeigt sie der Launcher, und alles steht in `sacred.log` und in `sacred.exe -preview mods`.
- Lua-Mods sehen vom Spiel noch nichts außer den beiden Ereignissen: Spielzustand lesen und ändern, Oberfläche und Eingabe folgen mit dem Ausbau der Schnittstelle (`docs/module-mods.md`, "Offen").
