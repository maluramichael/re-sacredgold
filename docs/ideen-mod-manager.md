# Ideen aus dem "Sacred Mod Manager" (Gear Mod Manager und Sacred Gear)

Recherche vom 05.12.2026, strikt lesend: GitHub per `gh`-API (README, Dokus, Dateibäume, einzelne Quelldateien), dazu die schon vorhandenen Klone `_extern/kirides-sacred-bild` (Stand `f71b420`, 05.12.2026) und `_extern/Aytackydln-SacredEngineRemake` (Stand `1397137`, 29.11.2026). Nichts gebaut, gestartet oder heruntergeladen. Übernommen werden nur Ideen und beobachtbares Verhalten, kein Code.

**Kennzeichnung.** Alles unter "Technik" und in den Abschnitten zu Achievements und Auto-Save ist **Angabe der Quelle** (dort belegt oder behauptet, von uns nicht nachgeprüft). Spalten "Umsetzung bei uns" und "Aufwand" sind **eigene Einschätzung**. Adressen und Strukturstellen aus diesen Quellen gelten bei uns als vermutet und gehören erst nach eigener Lesung in Ghidra in `symbols.txt`.

## Quellen und Lizenz

Unter dem Namen gibt es genau ein aktuelles Projekt; es ist nur die Verwaltungsoberfläche. Die eigentlichen Funktionen stecken in drei Nachbarprojekten desselben Autors bzw. Umfelds.

| Projekt | Was | Lizenz | Quelle |
|---|---|---|---|
| kirides/sacred-mod-manager ("Gear Mod Manager") | Desktop-Programm (C#, Avalonia) zum Installieren, Aktualisieren und Schalten von Sacred-Gear-Mods, Plugins (`ddraw.dll`, `SacredGear.dll`) und Werkzeugen. Seit 19.11.2026, 5 Sterne, nur Nightlies | MIT (`LICENSE`, GitHub `licenseInfo`) | https://github.com/kirides/sacred-mod-manager, `README.md`, `docs/Features.md`, `docs/ModIndex.md`, `docs/Links.md` |
| kirides/sacred-bild: SacredBild (`ddraw.dll`) und Sacred Gear (`SacredGear.dll`) | Ersatz-`ddraw.dll` mit D3D9Ex, die Sacred.exe per Byte-Signaturen findet und mit Detours-Hooks und geprüften Byte-Patches verändert; Sacred Gear ist die Lua-Mod-Laufzeit | GPL-3.0 (`LICENSE`) | `_extern/kirides-sacred-bild/README.md`, `docs/Gear.md`, `docs/Development.md` |
| kirides/sacred-gear-mods | Die Mods selbst (Lua), 41 Mod-Ordner plus Selbsttests, `mod-index.json` | **keine Lizenzdatei** (GitHub `licenseInfo: null`, API `/license` 404): alle Rechte vorbehalten, nur Ideen | https://github.com/kirides/sacred-gear-mods, `README.md`, `docs/`, `src/` |
| Aytackydln/SacredEngineRemake, `Sacred.GameServer/scripts-examples/` | Server-Skripte (Lua) für Achievements, Kopfgeld, Auktionshaus usw., die die Client-Mods brauchen | MIT (`LICENSE.md`) | `_extern/Aytackydln-SacredEngineRemake/docs/mods/achievements.md`, `Sacred.GameServer/scripts-examples/achievements.lua` |

Beide kirides-Repos geben an, mit Claude als KI-Assistent entwickelt zu sein (`sacred-gear-mods/README.md`, "AI disclosure"; `sacred-bild/README.md`).

Weitere Funde mit ähnlichem Namen (nicht vertieft):

- **MairwunNx/SacredUtils** (Apache-2.0, laut Beschreibung "Abandoned 05/07/2020"): Konfigurationsprogramm für Sacred und Underworld; laut Suchtreffer installiert es den Veteran-Mod und Patches und hat Editoren für `balance.bin` und PAK. https://github.com/MairwunNx/SacredUtils (steht schon in `docs/quellen.md`).
- **Modmerge Launcher** für Sacred 2 (anderes Spiel): https://www.nexusmods.com/sacred2/mods/25
- **Mod-Organizer-2-Plugin** für Sacred 2 Remaster (anderes Spiel): https://www.nexusmods.com/sacred2remaster/mods/22
- Einen eigenen Mod-Manager für Sacred Underworld gibt es laut Suche nicht. `gh search repos "sacred mod manager"` liefert nur kirides/sacred-mod-manager.

## Wie es technisch zusammenhängt (laut Quelle)

1. **Gear Mod Manager (Desktop).** Liest `mod-index.json`-Quellen (Standard: sacred-gear-mods und sacred-bild), lädt genau benannte Release-Archive mit SHA-256-Prüfung, entpackt Mods nach `<spiel>\mods\<ordner>`, Plugins in den Spielordner (vorhandene Dateien werden gesichert und beim Entfernen zurückgelegt), Werkzeuge in einen eigenen Ordner. Schaltet Mods nur über `enabled` und `order` in `<spiel>\mods\gear_mods.json` (atomar geschrieben). Eigenes Installationsprotokoll mit SHA-256 jeder geschriebenen Datei in `<spiel>\mods\sacred-mod-manager.json`. Führt nie Code aus dem Index aus; `mod.lua` wird in einer Lua-Umgebung ohne Bibliotheken gelesen (2 Mio. Befehle, 48 MB, 2 s, 256 KB Quelltext). Quelle: `docs/Features.md`, `docs/ModIndex.md`.
2. **SacredBild (`ddraw.dll`).** Wird vom Spiel statt der System-DLL geladen, findet den Code von Sacred.exe über Byte-Signaturen und patcht ihn mit Detours-Hooks oder Byte-Patches, die nur schreiben, wenn die erwarteten Bytes dort stehen. Lädt `SacredGear.dll`. Quelle: `_extern/kirides-sacred-bild/docs/Development.md` Zeilen 3 bis 9.
3. **Sacred Gear (`SacredGear.dll`).** Lua-Laufzeit (LuaJIT, ohne `io`, `os.execute`, `ffi`, `debug`), auch über ASI-Loader oder Injektor ladbar. Unterstützt laut Doku die englische GOG-`Sacred.exe` mit PE-Zeitstempel `0x452F85C7`, also genau unsere Referenz. Bietet Ereignisse (`frame`, `draw`, `damage`, `kill`, `drops.roll`, `shop.stock`, `creature.created`, `effect.add`, `effect.start`, `motion.speed`, `game.saved` ...), Zugriff auf Welt, Inventar, Tabellen, Speichern, RmlUi-Fenster, eine Mod-Verwaltung im Spiel (F11), einen Layout-Editor und eine Datei-Überlagerung (`overlay.txt`). Quelle: `docs/Gear.md` Zeilen 1 bis 280.

Für uns heißt das: Jede Funktion dort ist ein Eingriff in die Original-Exe. Wir übernehmen nur das sichtbare Verhalten und bauen es als Engine-Funktion, Einstellung oder Datenmod.

## Funktionen des Desktop-Managers

Quelle aller Zeilen: `kirides/sacred-mod-manager/docs/Features.md` und `docs/ModIndex.md`. Vergleich mit unserem Launcher (`docs/launcher.md`).

| Funktion | Zweck | Technik (laut Quelle) | Umsetzung bei uns | Aufwand |
|---|---|---|---|---|
| Quellen (`mod-index.json`, Meta-Indizes) | Mods aus mehreren Online-Listen durchsuchen | JSON-Schema 1, Indizes verweisen auf Indizes (Tiefe 8, höchstens 64), Bilder, Kategorien | Launcher: optional später; braucht HTTPS im XP-Launcher (WinINet/WinHTTP), heikel auf XP wegen TLS | 3 bis 5 Tage |
| Update all mit Änderungsliste | Alle Mods aktualisieren, zeigt `changelog` je Version | Versionsvergleich gepunkteter Zahlen, `changelog`-Datei im Archiv | erst mit Quellen sinnvoll | 1 Tag nach Quellen |
| `requires` mit Mindestversion, `incompatible`, `recommended` | Abhängigkeiten, gegenseitiger Ausschluss, Empfehlungen | Felder im Index; `incompatible` gilt in beide Richtungen; Einschalten fragt, welcher Mod aus soll | **lohnt**: Felder in unsere `mod.ini` (`requires = a>=1.2, b`, `incompatible = c`), Engine überspringt, Launcher warnt | 1 Tag |
| Installationsprotokoll mit SHA-256 | Erkennt von Hand geänderte Mod-Dateien ("touched"), entfernt genau das Installierte, behält Mod-Daten | `sacred-mod-manager.json` im Mods-Ordner | **lohnt**: Launcher schreibt `mods/<ordner>/.installed` mit Hashes; "Entfernen" und "geändert"-Anzeige | 1 Tag |
| Sicherung und Rückgängig (Strg+Z) | Vor Ersetzen/Entfernen Ordner kopieren, die letzten fünf behalten | Kopie nach `%LOCALAPPDATA%\SacredModManager\backups` | Launcher: Kopie vor Überschreiben beim Installieren | 0,5 Tag |
| Plugins mit Sicherung der Originale | `ddraw.dll` usw. einspielen, eigene Datei zurücklegen | Besitzer je Datei, Abfrage bei Kollision | **nicht sinnvoll** (wir laden keine DLLs) | |
| Werkzeuge | Externe Programme (Klasseneditor) mit Start-Knopf | `kind = tool`, `install.launch` | nicht sinnvoll | |
| Sperre, solange das Spiel läuft | Keine Änderung, während Dateien offen sind | prüft laufendes `Sacred.exe`, Banner | **lohnt**: Launcher prüft, ob `re-sacredgold.exe` läuft (Mutex) | 0,5 Tag |
| Ladereihenfolge | Reihenfolge der Mods | `"order": [...]` in `gear_mods.json`; Mods immer nach ihren Abhängigkeiten | haben wir schon (`load_order.txt`); Abhängigkeiten in die Sortierung aufnehmen | mit `requires` |
| Archivformate | zip, tar, tar.gz, tar.zst, erkannt an den ersten Bytes | eine Eingangsstufe für alles, Grenzen 20.000 Dateien, 200 MB je Datei | wir: zip mit eigenem Leser genügt | |
| Ziehen und Ablegen, "Öffnen mit" | Mod-Archiv aufs Fenster ziehen | | steht schon unter "Offen" in `docs/launcher.md` | 0,5 Tag |
| `gear-mod-manager://`-Links | "Installieren"-Knopf auf Webseiten | URI-Schema unter `HKCU\Software\Classes`, fragt immer nach, nur HTTPS | später, mit Quellen | 1 Tag |
| Fehlerbericht als zip | Bericht mit Exe-Hash, aktiven Mods, Einstellungen, Logs, Absturzabbildern, 5 neuesten Spielständen, persönliche Daten entfernt | Erkennung von Namen, IPs, Pfaden in Einstellungen und Logs | **lohnt**: Launcher-Knopf "Fehlerbericht" mit `sacred.log`, `sacred.ini`, Mod-Liste, Engine-Version | 1 Tag |

## Mods und Funktionen von Sacred Gear und sacred-gear-mods

Quelle je Zeile: Doku in `kirides/sacred-gear-mods` (Pfad in der ersten Spalte, `docs/` bzw. `src/<mod>/README.md`), technische Grundlage jeweils `_extern/kirides-sacred-bild/docs/Gear.md` und `docs/GearApi.md`. "Mod" in der Spalte "Umsetzung" heißt: über unser Mod-System (`docs/mods.md`); "Einstellung" heißt `sacred.ini` plus Optionsmenü und Launcher; "Engine" heißt fest eingebaute Funktion. Aufwand gilt ab dem Moment, in dem die Voraussetzung in der Engine steht.

### In Sacred Gear eingebaut

| Name (Quelle) | Zweck | Technik (laut Quelle) | Umsetzung bei uns | Aufwand |
|---|---|---|---|---|
| Mod-Verwaltung im Spiel, F11 (`Gear.md` "Mod manager") | Mods ein/aus, Einstellungen und Tasten je Mod, Warnung bei doppelt belegten Tasten | Mods deklarieren `settings` (bool, number mit min/max/step, text) und `keys` in `mod.lua`; gespeichert sofort in `mods\gear_mods.json`; nach 10 Fehlern wird ein Mod abgeschaltet | Engine: aktive Mods im Optionsmenü (steht schon unter "Offen" in `docs/module-mods.md`). Deklarierte Einstellungen in `mod.ini` (`[settings]`) erst sinnvoll, wenn Mods Logik haben (Lua) | 1 bis 2 Tage |
| Datei-Überlagerung `overlay.txt` (`Gear.md` "Replacing game files") | Spieldatei durch Mod-Datei ersetzen, `Save\` umleiten, Patch-Dateien | Hook auf das Öffnen von Dateien; Patches als Bytes, als 32-Bit-Wörter mit Satzfeldern (für `balance.bin`), als Texte (`global.res`), als NetScript-Befehle (`FunkCode.bin`, Suche nach Funktion und Befehl) | haben wir schon weitgehend: ganze Dateien, Texte, Tabellenzellen, NetScript-Funktionen. Neu als Idee: **Feld-Patch für `balance.bin`** und **Spielstand-Ordner je Mod** (`saves = save`) | 1 bis 2 Tage |
| Server-Überlagerung (`Gear.md`) | Gleiche `balance.bin` für Host und Gäste im LAN | injiziert `SacredGear.dll` in `GameServer.exe`, Mods über `SACREDGEAR_OVERLAY_MODS` | Engine: Host sendet Liste und Hashes der aktiven Mods, Gäste vergleichen beim Beitritt (`docs/module-net.md`) | 1 Tag |
| Daten je Spielstand (`gear.store.game`) | Mod-Daten, die zu einem Spielstand gehören | eigener Speicher neben dem Spielstand | Engine: unser Spielstandformat (Meilenstein 13) bekommt einen Block für Mod-/Zusatzdaten (Regionszähler, Achievements, Stadtportal) | 0,5 Tag |
| Layout-Editor (Alt halten, `docs/mods/layout.md`) | Fenster und Mod-Panels frei verschieben, Einrasten an Kanten, Pfeiltasten | Edit-Modus in `gear.ui`, Lagen in `mods\gear_layout.json` | Engine: Verankerung im HUD gibt es (`docs/module-hud.md`); Verschieben per Alt plus Speichern in `layout.ini` | 2 Tage |
| Einfügen-Knopf und Zwischenablage in Textfeldern (`Gear.md`) | Text in Namens- und Chatfelder einfügen | Hook auf die Textfelder des Spiels | Engine: Strg+V in unseren Eingabefeldern | 0,5 Tag |
| Automatisierung `-gear-auto` (`Gear.md` "Automation") | Selbsttests ohne Spieler: Spielstand N laden, Eingaben einspeisen, Bildschirmfotos, Watchdog, parallele Läufe | Import-Hooks auf Fokus-, Maus- und Tastatur-APIs, Ergebnis-JSON, Exit-Codes | Engine: Testmodus `-auto` mit Skript (Klick, Taste, Warten, Foto), passt zu `-shot` und `SACRED_BACKGROUND` | 2 bis 3 Tage |
| Pakete als Schichten (`vfs` in `mod.lua`) | Viele Mod-Dateien in wenigen zip-Paketen | zip ungepackt/deflate, Index beim Laden | Mod: Mod-Ordner darf `*.zip` als Schicht enthalten; ZIP-Leser haben wir im Launcher | 1 Tag |
| Realms (`gear.realm`, `docs/mods/realms.md`) | Online-Server wählen statt `Settings.cfg` zu ändern | ersetzt `NETWORK_LOBBY`/`NETWORK_LOBBYPORT` beim Öffnen der Menüs | Einstellung: Launcher hat ein Master-Feld; Liste mehrerer Master-Server als Auswahl | 0,5 Tag |

### Spielstand und Komfort

| Name (Quelle) | Zweck | Technik (laut Quelle) | Umsetzung bei uns | Aufwand |
|---|---|---|---|---|
| Autosave (`docs/Autosave.md`, `src/autosave/README.md`) | Alle paar Minuten Spielzeit speichern, eigene rotierende Plätze, F6 sofort | Lua-Zeitgeber über `frame`, `gear.game.can_save`/`save`/`save_info`, Kampferkennung; Einzelheiten unten | **Engine plus Einstellung**, siehe Abschnitt Auto-Save | 1 Tag nach Meilenstein 13 |
| Better SaveLoad (`src/better-saveload/README.md`) | Klarerer Speichern/Laden-Bildschirm, Reiter "Speichern" zuerst | ersetzt das Spielstandfenster (`gear.ui.replace_window`), Liste, Metadaten, Löschen | Engine: gleich so bauen, wenn unser Laden/Speichern-Fenster entsteht (Meilenstein 10 Rest, 13): Liste mit Held, Stufe, Klasse, Zeit, Ort, Löschen | im Fenster enthalten |
| Shared stash (`docs/SharedStash.md`) | Eine Truhe für alle Helden eines Spielers, auch im LAN | Panel neben dem Truhenfenster, nur bei offener Truhe; Datei `mods\shared-stash\stash.json` mit `stash.bak.json`; Gegenstände mit Eigenschaften und Runen; Hinweis auf Duplikate durch Laden älterer Stände | **Engine plus Einstellung**: zusätzliche Truhenseite, Datei im Profilordner neben den Spielständen, atomar geschrieben. In Closed-Net-artigen Spielen aus (Quelle schaltet sie dort ab) | 2 bis 3 Tage nach Truhe und Meilenstein 13 |
| Key bindings (`docs/mods/key-bindings.md`) | Zwei Tasten je Aktion, Maustasten 3 bis 5, F13 bis F24, Strg/Umschalt/Alt; "Quick cast" wählt Kampfkunst und wirkt sie am Mauszeiger | `gear.input` bildet Tasten um; Vorgaben sind die Originaltasten (1 bis 5, 6 bis 0, Leertaste Q W E R, B, I F C L M A S H O P N laut Doku) | **Einstellung**: `[keys]` in `sacred.ini`, Seite im Optionsmenü, Konfliktanzeige | 2 bis 3 Tage |
| Enhanced Chat (`docs/mods/enhanced-chat.md`) | Chatfenster mit Verlauf, Reitern (alle, privat, System), Spielerfilter, Gegenstandsnamen in Seltenheitsfarbe | `gear.chat`, Fund von Beute wie im Loot log | Engine: unser Chat (`docs/module-net.md`) bekommt Verlauf und Reiter | 1 bis 2 Tage |
| Name editor (`docs/mods/name-editor.md`) | Heldennamen mit Farben, Symbolen, Verläufen; Rohtext kopieren | schreibt die Steuerzeichen, die Sacred im Namen speichert | Engine: in der Namenseingabe; braucht das Format der Farbcodes im Namen (Schrift-Steuerzeichen) aus der Exe | 1 Tag nach Namenseingabe |
| Item comparison (`docs/mods/item-compare.md`) | Beim Überfahren grün/rot, was ein Gegenstand gegenüber dem getragenen ändert | zerlegt den Tooltip-Text beider Gegenstände und zieht Zahlen ab; Bonus-Plätze über `gear.inv.values` | **Engine**: wir haben die Werte direkt aus `engine/rules`, kein Textzerlegen nötig; Ringe/Amulette gegen den schwächeren, Schild gegen Schild | 1 Tag |
| Art bars (`docs/mods/art-bars.md`) | Zusätzliche Leisten für Kampfkünste, Zauber, Kombos mit Tasten (Strg+1 ...) und Abklingzeit | `creature:order_ability`, `gear.world.cursor` | Engine: zweite Leiste im HUD, Option | 1 bis 2 Tage nach Kampfkünsten |
| Minimap (`docs/mods/minimap.md`) | Weltkarte als runde/eckige Einblendung, die dem Helden folgt, 8 Zoomstufen, Händlersymbole | Kacheln `UI_WORLDMAP*.TGA` (8x11), Sektorbilder `MINIMAP<x><y>.TGA` aus `texture.pak` (256x256, 6.046 Stück), Umrechnung Welt auf Karte wie die Engine; nur im Freien | **Engine**: wir lesen alle Texturen und haben einen Weltrenderer; Umrechnung Welt auf Karte muss aus der Exe belegt werden | 2 bis 3 Tage |
| Loot filter (`docs/mods/lootfilter.md`) | Nur gewünschte Gegenstände aufheben (Klasse, Qualität je Art, Tränke), Rest am Boden abgedunkelt, F5 | `gear.world.items_near` mehrmals je Sekunde, `gear.world.pickup_rules` (Sperr- und Dimmliste, im Spiel abgelehnt); Regeln in `lootfilter.json`; Questgegenstände immer | **Engine plus Einstellung**: Regeln beim Aufheben und beim Zeichnen der Namen | 1 bis 2 Tage nach Aufheben und Namensanzeige |
| Loot log (`docs/mods/lootlog.md`, `docs/SessionMods.md`) | Liste von Fallen und Aufheben, F3 | geschlossen aus Umgebungs- und Rucksackvergleich (es gibt kein Aufheben-Ereignis) | Engine: wir kennen Beute und Aufheben direkt; Protokollfenster | 0,5 bis 1 Tag |
| Session tracker (`docs/SessionMods.md`) | Spielzeit, Kills, Gold, Erfahrung, Stufen je Stunde, letzte drei Sitzungen | `kill`-Ereignis, Gold/EP zweimal je Sekunde abgefragt, `session_totals.json` | Engine: Statistik-Zähler (Grundlage auch für Achievements), Fenster | 0,5 Tag |
| Damage meter (`docs/mods/damagemeter.md`) | Schaden und DPS für Held und Gruppe, Strg+D | `damage`-Ereignis mit Endschaden und Typen von Angreifer und Opfer | Engine: Zähler im Kampfpfad | 0,5 bis 1 Tag nach Kampf im Spiel |
| Quest helper (`docs/mods/questhelper.md`) | Questgegenstände im Rucksack und in der Nähe, Questeinträge mit Hinweisen vom Server | `gear.net`-Kanal zum Server-Skript `quest_helper.lua` | Engine: wir kennen den Queststand selbst (NetScript, `docs/module-script.md`); Hinweise im Questbuch | 1 bis 2 Tage nach Questbuch |
| Sprite browser (`docs/mods/sprite-browser.md`) | Alle UI-Bilder mit Nummern | RmlUi-Seite | haben wir fast: `sacred.exe -preview textures -gallery`; für Modder um UI-Atlanten erweitern | 0,5 Tag |
| Sacred theme (`src/sacred-theme`) | Gemeinsamer Spiel-Look für RmlUi-Fenster der Mods | RCSS-Stilblatt | nicht nötig (wir zeichnen mit den Originalgrafiken) | |

### Beute, Balance, Kampf

| Name (Quelle) | Zweck | Technik (laut Quelle) | Umsetzung bei uns | Aufwand |
|---|---|---|---|---|
| Drop tuning (`docs/DropTuning.md`) | Mehr/weniger Beute, Seltenheitsgewichte, Kreaturen lassen getragene Ausrüstung fallen, "faire" Zufallszahlen | `gear.drops` hakt die Beutefunktionen; getragene Gegenstände aus der Kreaturstruktur (Versatz aus Fremdquelle, bleibt lokal) | **Einstellung oder Mod**: Faktoren an der Beute in `engine/rules` (`docs/module-rules.md`), z. B. `[rules] drop_chance = 1.0` oder als Mod-Datei `rules.ini` | 1 Tag |
| Balance editor (`docs/mods/balance-editor.md`) | 320 Werte aus `bin\balance.bin` im Spiel ändern (Schwierigkeit, Kreatur-HP, Fertigkeitskurven, Beute, Preise, Tempo), Austausch als JSON-Patch | Überlagerung `patch:balance.lua`, Katalog mit Byte-Stellen, nur für die 24.328-Byte-Datei von Sacred Gold; wirkt erst nach Neustart | **Mod plus Launcher**: `tables/Balance.csv` bzw. `balance.ini` mit benannten Feldern (Namen aus openheilig `balance-keymap.tsv`, eigene Prüfung); Editor im Launcher, nicht im Spiel | 2 bis 4 Tage |
| Spawn rate (`docs/mods/spawn-rate.md`) | Feindliche Kreaturen 1x bis 100x vervielfachen, mit Bremsen für die Bildrate | Hook auf die Objekterzeugung der Exe, Fraktion aus der Kreaturstruktur (Adressen und Namen aus Fremdquellen bleiben nach AGENTS.md lokal), Angriffsbefehl für Kopien, Stufe wie das Original | **Einstellung**: Faktor beim Füllen der Sektoren (`FillSector` im Skript-Host); Fraktion und Stufe kommen bei uns aus demselben Pfad, dadurch einfacher | 1 Tag plus Bildraten-Bremse |
| Improved shops (`docs/mods/improved-shops.md`) | Händler führen manchmal magische/seltene Stücke auf Heldenstufe | Ereignis `shop.stock` nach dem Füllen der drei Seiten, `gear.shop.add`; kein neuer Wurf beim erneuten Öffnen | **Einstellung**: Option in der Händlerlogik (`engine/rules` Handel) | 1 Tag nach Händlern |
| No global cooldown (`docs/mods/no-global-cooldown.md`) | Jede Kampfkunst behält ihre eigene Abklingzeit | Hook `effect.add`: das Spiel schreibt allen Künsten einer Gruppe eine große negative Zeit, der Mod nur der benutzten; unverträglich mit ReBorn | **Einstellung** in den Regeln (Gruppenabklingzeit an/aus, nur Buffs) | 0,5 Tag nach Kampfkünsten |
| Spell tuning (`docs/mods/spell-tuning.md`) | Dauer, Stärke, Schaden von Zaubern je Wirker (Held, Begleiter, Feind, neutral, Falle) | schreibt 20-mal je Sekunde die Zauberwerte kurz vor dem Lesen um; Wirkung auf Opfer laut Quelle nicht sicher belegt | **Einstellung**: Faktoren je Rolle direkt in der Effektberechnung, kein Umschreiben nötig | 1 Tag nach Zaubern |
| Region counter (`docs/mods/region-counter.md`) | Kills bis zur Regions-Boss-Quest einstellbar (Prozent), Fortschritt bleibt beim Verlassen und Speichern | Regionstabelle über `gear.data.regions`, Vergleich alle 0,5 s; laut Quelle zählt das Original nur im Speicher und setzt beim Verlassen zurück (dort "not tested in the game yet") | **Einstellung plus Spielstand**: Zähler im Skript-Host (`RegionChange`, `RegionFrei`, `docs/module-script.md`), im Spielstand gespeichert, Faktor in `sacred.ini` | 0,5 bis 1 Tag nach Regionslogik |
| Item effects, Weapon veils (`docs/mods/item-effects.md`, `weapon-veils.md`) | Partikeleffekte an Gegenständen (Blitzhammer, Giftnebel, Schleier entlang der Klinge) | `gear.pfx.bind`, `gear.pfx.item_effect`, Emitter an Knochen | Mod: erst mit Partikelsystem; dann Datenformat "Effekt an Gegenstandstyp" | später, 2 bis 3 Tage |

### Begleiter, Klassen, Welt

| Name (Quelle) | Zweck | Technik (laut Quelle) | Umsetzung bei uns | Aufwand |
|---|---|---|---|---|
| Companions (`docs/mods/companions.md`) | Gruppe von Helden im Einzelspiel: rekrutieren, steuern (Bildnis klicken, Bild ab), die anderen folgen und kämpfen mit Künsten; Helden aus `Save\HeroNN.pax` | `gear.party` (rekrutieren, steuern, Befehle, Fähigkeiten, Kombos, geteilte Erfahrung) | Engine: großes Thema, braucht Kampf-KI für Helden; später | 1 bis 2 Wochen |
| Beastmaster (`docs/mods/beastmaster.md`) | Tiere begleiten den Helden, als Verbündete auf Heldenstufe oder unverwundbare Haustiere | `set_pet`, `copy_allegiance`, `set_level`, `order_move`, Laufgang `gait(2)` zum Aufholen | Engine oder späteres Lua: nach Kreatur-KI (Meilenstein 8) | 3 bis 5 Tage |
| Custom classes (`docs/mods/custom-classes.md`) | Eigene Klassen als Profil auf einem der acht Heldenkörper, Künste aus allen Klassen | `gear.classes`, `gear.models`, Fähigkeitskopien; im LAN brauchen alle dieselben Dateien | Mod: Format für Heldenvorlagen fehlt noch (`docs/module-mods.md` "Offen"); dann Klasse als Datendatei | 1 bis 2 Wochen |
| Town Portal (`docs/mods/town-portal.md`) | Stadtportal-Rolle: zu einem gefundenen Teleporter und zurück durch ein Rückkehrportal | neuer Gegenstandstyp 6150 als Kopie eines Tranks (`gear.inv.define_type`), eigene Textur, Rückkehrpunkt im Spielstand, Portal als eigener NPC; eigene Punkte in `custom_points.json` | Engine oder Mod: unser Mod-System kann noch keine neuen Archiveinträge/Typen (nur Ersetzen); erst Typen-Neuanlage in `Items.csv`, dann als Mod mit NetScript möglich | 2 bis 3 Tage |
| NPC example (`docs/mods/npc-example.md`) | Beispiel-NPC mit eigenem Namen, Dialogseiten, Tagesablauf | `gear.npc` | Mod: Beispiel-Mod mit NetScript-Funktion, sobald der Host NPCs und Dialoge kann | 1 Tag |
| Bounty board (`docs/mods/bounty.md`) | Kopfgelder mit Fortschritt und Belohnung, tägliche/wöchentliche Aufgaben mit Serienbonus; im Einzelspiel eigene Tafel | `kill`-Ereignis, im Netz Server-Skript `bounty_board.lua` | Engine oder späteres Lua: auf denselben Zählern wie Achievements | 3 bis 5 Tage |
| World events (`src/world-events/README.md`) | Fortschrittsbalken für ein serverweites Ziel ("1000 Orks in 2 Stunden") | Server-Skript `world_events.lua`, eigene Netznachrichten | Engine/Master-Server: erst mit Server-Logik | später |
| Sector tools (`src/sector-tools/README.md`) | Für Server-Admins: Sektor und Zelle anzeigen, Bereiche aufzeichnen | Overlay, Zwischenablage | Engine: Debug-Overlay (Sektor, Zelle, Koordinate) in den Prüfansichten | 0,5 Tag |

### Mehrspieler und Server-Mods

| Name (Quelle) | Zweck | Technik (laut Quelle) | Umsetzung bei uns | Aufwand |
|---|---|---|---|---|
| Achievements (`docs/mods/achievements.md`) | Meldungen für Achievements und tägliche Login-Belohnung, Liste mit Fortschritt (Strg+G) | Client zeigt nur an; Logik im Server-Skript `achievements.lua`; Einzelheiten unten | **Engine**, lokal auch im Einzelspiel, siehe Abschnitt Achievements | 2 bis 3 Tage nach Kampf/Quests im Spiel |
| Auction house (`src/auction-house/README.md`) | Gegenstände zwischen Spielern kaufen und verkaufen | Server-Skript `auction_house.lua`, im Closed Net vom Server geprüft | Master-Server: nur mit serverseitigen Helden sinnvoll | Wochen, später |
| Build sharer (`docs/mods/buildsharer.md`) | Eigenen Build veröffentlichen, fremde ansehen (Strg+K) | `gear.net`-Kanal, Server liest Klasse, Stufe, Fertigkeiten, Ausrüstung | Engine: Build als Text exportieren (lokal, Zwischenablage); Server später | 1 Tag (Export) |
| Server feed (`docs/mods/serverfeed.md`) | Seltene Funde und Heldentode der anderen auf dem Bildschirm | Server-Skripte `rare_drops.lua`, `graveyard.lua` | Engine: Host verschickt Meldung bei Unikat/Tod (`docs/module-net.md`) | 0,5 Tag |
| Twitch Integration, Twitch actions (`docs/mods/twitch_integration.md`, `twi_sacred.md`) | Zuschauer lösen Monster, Gold, Heilung, Teleport aus | Named Pipe zu externem Connector, `twitch.command`-Ereignis | nicht sinnvoll jetzt; höchstens allgemeine lokale Befehlsschnittstelle für Tests | |

Summe: 9 eingebaute Funktionen von Sacred Gear und alle 41 Mod-Ordner aus sacred-gear-mods (Item effects und Weapon veils sowie die beiden Twitch-Mods je in einer Zeile, `realms` und `layout` bei den eingebauten Funktionen, `sacred-theme` und `sprite-browser` sind Hilfsmods), dazu 13 Funktionen des Desktop-Managers.

## Achievements

### Wie es dort gebaut ist (laut Quelle)

- **Client-Mod** `src/achievements` (sacred-gear-mods, `docs/mods/achievements.md`): zeigt nur an. Kurze Meldung oben am Bildschirm ("Toast") bei jedem Freischalten und bei der Tagesbelohnung, Panel mit allen Achievements und Fortschritt auf **Strg+G**. Einstellungen: Meldungen an/aus, Anzeigedauer 2 bis 15 s. Ohne den passenden Server zeigt der Mod nur, dass der Server nichts liefert.
- **Server-Skript** `Sacred.GameServer/scripts-examples/achievements.lua` (SacredEngineRemake, MIT, 611 Zeilen) entscheidet alles. Nachrichten über den Netzkanal `achievements:sync`: Server schickt `{op="unlock", id, name, desc, reward}`, `{op="streak", streak, best, reward}`, `{op="state", ach={{id,name,desc,have,need,done,reward},...}, streak, best, days, claimed, next}`; Client fragt mit `{op="get"}` (`docs/mods/achievements.md` im Remake, Abschnitt "Gear client").

**Erkennung** (`achievements.lua` Zeilen 464 bis 514):

| Zähler | Ereignis | Regel |
|---|---|---|
| `kills` | `kill` | +1 je besiegter Kreatur |
| `species` | `kill` | Menge der `monster.type` je Held, Zähler = Größe der Menge |
| `giants` | `kill` | Kreaturstufe >= Heldenstufe + 10 |
| `deaths` | `death` | +1 je Heldentod |
| `pvp` | `death` mit `by.player` | +1 für den Spieler, der getötet hat |
| `level` | kein Ereignis | Heldenstufe abgelesen bei Kill, Beitritt, Verlassen und alle 20 s |
| `online` | Zeitgeber | alle 60 s +60 für Helden in der Welt (Absturz kostet höchstens eine Minute) |
| `days`, `best` | Eintritt in die Welt, alle 20 s | Login-Serie, siehe unten |

Prüfung: nach jeder Zähleränderung alle Definitionen dieses Zählers mit `wert >= ziel` freischalten (`check`, Zeile 418). Nicht abgedeckt, weil das Server-API es nicht kennt: verdientes/gehaltenes Gold, Erkundung, Quests, gefundene Gegenstände (`docs/mods/achievements.md` im Remake, "Limits").

**Die 31 Achievements** (`achievements.lua` Zeilen 204 bis 234; Belohnung Gold, "Q" = Gegenstand dieser Qualitätsstufe 0 bis 14, "laut" = Meldung an alle im Chat):

| Zähler | Ziel: Name (Belohnung) |
|---|---|
| kills | 1: First Blood (50) · 100: Monster Hunter (250) · 1.000: Slayer (1.000, Q3, laut) · 5.000: Exterminator (3.000, Q7, laut) · 20.000: Legend of the Wilds (10.000, Q10, laut) |
| level | 10: Apprentice (100) · 25: Veteran (400) · 50: Champion (1.500, Q4, laut) · 100: Hero of Ancaria (5.000, Q7, laut) · 150: Demigod (10.000, Q10, laut) |
| species | 10: Curious (150) · 50: Bestiary Scholar (800, Q3) · 150: Master of Beasts (3.000, Q8, laut) |
| giants | 1: Giant Slayer (300) · 25: Bane of Titans (2.500, Q6, laut) |
| deaths | 1: A Taste of Death (25) · 10: Persistent (200) · 50: Phoenix (1.000) |
| pvp | 1: Duelist (200) · 10: Gladiator (2.000, Q5, laut) |
| online | 1 h: Settled In (100) · 10 h: Regular (800) · 100 h: Part of the Furniture (6.000, Q8, laut) |
| days | 3: Returning Visitor (150) · 14: Regular Guest (700) · 60: Fixture (3.000, Q6, laut) |
| best (Serie) | 3: On a Roll (200) · 7: Week Warrior (700, Q4) · 14: Fortnight (2.000, Q6, laut) · 30: Devoted (5.000, Q9, laut) · 100: Unbreakable (20.000, Q12, laut) |

**Login-Serie** (Zeilen 290, 301 bis 308, 435 bis 454): Tag = `floor((Zeit + utc_offset_hours * 3600) / 86400)`. Beim ersten Eintritt an einem neuen Tag: war der letzte Tag gestern, Serie +1, sonst Serie = 1; `days` +1; Bestwert nachziehen. Belohnung `100 * min(Serie, 10)` Gold, an jedem 7. Serientag zusätzlich ein Gegenstand der Qualität `min(14, 4 + floor(Serie / 7))`.

**Belohnungen** (Zeilen 349 bis 382): in eine Warteschlange je Held, neben dem Helden fallen gelassen, sobald er in der Welt ist; bis zu 8 Versuche; ohne Spieldaten auf dem Server statt eines Gegenstands 1.000 Gold.

**Speicherung**: je Held als Schlüssel `ach.*` des Servers (Zähler, `ach.u` = Tabelle Kennung auf Zeitstempel des Freischaltens, `ach.seen` für Arten, `ach.pending`), dazu eine Liste aller Helden für die Webseite (höchstens 500, älteste zuerst verworfen), alles in `script-data/achievements.json`. Konfiguration (Liste, Belohnungen, Zeitzone) liegt als Daten im Speicher und lässt sich zur Laufzeit ändern. Chat-Befehle `!ach` und `!streak`, Webseite `/mods/achievements/` mit JSON-Endpunkten.

### Umsetzung bei uns (Einschätzung)

- **Als Engine-Funktion, nicht als Server-Skript.** Unsere Engine kennt im Einzelspiel alles selbst und kann deshalb mehr messen als das Remake: Quests (NetScript-Questbaum), Regionen betreten, Gold, gefundene Unikate und Sets, Schwierigkeitsstufen, Akte, Underworld.
- **Bausteine**: (1) ein Ereignisbus in der Engine (`kill` mit Kreaturtyp und Stufe, `hero_death`, `level_up`, `quest_solved`, `item_found` mit Qualität, `region_entered`, `gold_changed`); dieselben Ereignisse speisen Session-Statistik, Kopfgelder und Loot log. (2) Definitionen als Datei `achievements.ini` oder `.csv` (Kennung, Text-Schlüssel, Zähler, Ziel, optional Belohnung), damit Mods eigene ergänzen können: passt zu unseren Mod-Texten und -Tabellen. (3) Toast-Anzeige und Liste im HUD.
- **Speichern**: Zähler und Freischaltungen je Held im Spielstand (Block für Zusatzdaten, Meilenstein 13), zusätzlich eine kontoweite Datei `achievements.json` neben den Spielständen, damit "irgendein Held hat X geschafft" sichtbar bleibt. Freischalten mit Zeitstempel wie dort.
- **Belohnungen** im Einzelspiel standardmäßig aus (verändert die Balance), als Einstellung zuschaltbar. Login-Serie und Online-Zeit nur im Mehrspieler mit unserem Master-Server sinnvoll; im Einzelspiel durch Spielzeit ersetzen.
- **Daten aus dem Original**: keine Exe-Formeln nötig. Gebraucht werden Kreaturtypen und -stufen (`Creature.pak`, haben wir), Quest- und Regionskennungen (NetScript, `docs/module-script.md`), Qualitätsstufen der Gegenstände (`engine/rules`).
- **Aufwand**: Ereignisbus und Zähler 1 Tag, Definitionen, Speichern, Toast und Liste 1 bis 2 Tage; Voraussetzung ist Kampf und Beute im laufenden Spiel (Meilensteine 7 und 8) und Speichern (13).

## Auto-Save

### Wie es dort gebaut ist (laut Quelle)

Quelle: `kirides/sacred-gear-mods` `docs/Autosave.md`, `src/autosave/README.md`, `src/autosave/mod.lua` (Version 1.3.0), `src/autosave/main.lua` (rund 320 Zeilen).

- **Nur Einzelspiel.** Getrennt von der Original-Option "Auto-Save".
- **Zeitgeber über aktive Spielzeit**: zählt nur, solange das Spiel sichtbar ist und kein Fenster (Inventar, Karte, Handel ...), kein Escape-Menü, keine Meldung, keine Hilfe offen ist; Hauptmenü, Ladebildschirme und Filme zählen nicht. Ein einzelnes Bild zählt höchstens 1 s, damit ein Hänger nicht als Spielzeit gilt.
- **Abstand**: Vorgabe 5 Minuten, im Menü 1 bis 60 in ganzen Minuten, über das Ereignis `autosave.configure` 0,05 bis 240.
- **Gültiger Moment**: ist die Zeit um, wird gespeichert, sobald das Spiel speichern kann (Einzelspiel, Held lebt, Spiel sichtbar, kein Fenster allein gezeichnet, kein Film, kein Speichern/Laden anhängig, kein Handels-, Truhen- oder Schmiedefenster, die das Speichern verhindern). Bis dahin neue Prüfung alle 2 s, nicht jedes Bild.
- **Nicht im Kampf** (Vorgabe an): solange der "Feinde in der Nähe"-Zustand des Helden gesetzt ist (`hero:in_combat()`) oder der Held in den letzten 3 s Schaden genommen oder ausgeteilt hat, wartet die Speicherung und erfolgt etwa 3 s nach Kampfende; nach 180 s Warten wird trotzdem gespeichert. F6 und "Save now" speichern sofort.
- **Plätze**: rotierend `Save\GAME97.PAK`, `GAME98.PAK`, `GAME99.PAK`; zuerst ein noch freier Platz, sonst der mit der ältesten Änderungszeit, damit die zwei vorigen erhalten bleiben. Bis zu 8 Plätze von 1 bis 32.766 einstellbar. Die Plätze werden reserviert, damit manuelles Speichern sie nie zuerst nimmt. Schnellspeichern (`GAME00.PAK`, F9) und manuelle Stände (ab `GAME01`) werden nie überschrieben.
- **Name im Spielstand**: `Autosave %H:%M` (Uhrzeit), höchstens 40 Zeichen im Menü.
- **Rückmeldung**: Hinweis "Autosaved (slot N)" für 4 s oben am Bildschirm (abschaltbar), "More"-Seite zeigt Zeit bis zur nächsten Speicherung, Wartegrund und letzten Platz.
- **Fehler**: abgelehnte oder gescheiterte Speicherung ins Log, neuer Versuch nach 10, 30, 60, dann alle 120 s; kommt 90 s lang kein Ergebnis, wird die Anfrage vergessen. Jede andere Speicherung (Schnellspeichern, manuell, Original-Auto-Save) setzt den Zeitgeber zurück, ebenso ein neuer Spielbeginn.
- **Einstellungen** in `mods\gear_mods.json`: `enabled`, `interval_minutes`, `defer_in_combat`, `show_confirmation`, `slots`, `name`, Taste `save_now` = F6.

**Original-Verhalten** (laut `src/autosave/README.md`, Abschnitt "Together with the game's own Auto-Save", von uns nicht geprüft): Die Option `AUTOSAVE : 1` in `Settings.cfg` speichert nur, wenn ein Quest- oder Kartenskript einen Speicherpunkt erreicht, jedes Mal in den ersten freien `GAMEnn`-Platz (neue Datei, nie überschrieben), ohne auf offene Fenster zu achten. Dazu passt bei uns der NetScript-Befehl 121 `AutoSave` mit 428 Datensätzen (`docs/module-script.md`). Das Spiel bearbeitet nur eine Speicherung zugleich; eine Anfrage während einer laufenden wird verworfen.

### Umsetzung bei uns (Einschätzung)

- **Engine-Funktion mit Einstellungen** in `sacred.ini` (Vorschlag: `autosave = 1`, `autosave_minutes = 5`, `autosave_slots = 3`, `autosave_wait_combat = 1`, `autosave_note = 1`), im Optionsmenü und im Launcher. Taste "Jetzt speichern" über die Tastenbelegung.
- **Gleiche Regeln** wie oben: aktive Spielzeit mit Deckel je Bild, Bedingungen für einen gültigen Moment (die Fensterzustände kennt unser HUD), Kampfaufschub mit Höchstwartezeit, Rotation über eigene Plätze nach Änderungszeit, Rücksetzen bei jeder anderen Speicherung.
- **Besser als dort möglich**, weil wir das Speichern selbst schreiben: (1) atomar schreiben (temporäre Datei, dann umbenennen), dadurch kein halber Spielstand nach Absturz; (2) Speichern ohne Ruckler, Zustand im Hauptfaden kopieren, Schreiben im Hintergrund; (3) Kampfzustand direkt aus der Engine (feindliche Kreatur mit Ziel Held in einem Umkreis), der Umkreis ist eigene Festlegung, solange der Wert des Originals nicht belegt ist.
- **Original-Befehl `AutoSave`** im Skript-Host getrennt umsetzen (Option "Speicherpunkte der Quests"), dabei als Verbesserung in die Autosave-Rotation statt in immer neue Plätze. Verhalten des Originals vorher in Ghidra belegen.
- **Mehrspieler**: Host speichert beim Verlassen (`docs/module-net.md`); periodisches Speichern des eigenen Helden auf jedem Rechner später.
- **Aufwand**: 1 Tag, sobald Meilenstein 13 (Speichern und Laden) steht; ohne ihn nicht machbar.

## Empfehlung

Die lohnendsten Ideen in Reihenfolge, gewichtet nach Nutzen für Spieler, Aufwand und dem, was bei uns schon steht:

1. **Auto-Save mit rotierenden Plätzen und Kampfaufschub** (Engine plus `sacred.ini`): sehr kleiner Aufwand nach Meilenstein 13, schützt vor Abstürzen, sofort spürbar. Gleich mit atomarem Schreiben.
2. **Gegenstandsvergleich im Tooltip** (Engine): 1 Tag, unsere Regeln liefern die Werte direkt; großer Komfortgewinn bei jedem Fund.
3. **Tastenbelegung mit zwei Tasten je Aktion und Quick cast** (Einstellung): gehört ohnehin ins Optionsmenü, Grundlage für Autosave-Taste, Lootfilter-Taste und Controller später.
4. **Lootfilter mit abgedunkelten Namen** (Engine plus Einstellung): klassischer Wunsch für ein Beutespiel, wenig Aufwand, sobald Aufheben und Namensanzeige stehen.
5. **Gemeinsame Truhe** (Engine): mit eigenem Spielstandformat einfach, beliebt laut Quelle (Issue kirides/sacred-bild#9); Duplikat-Regeln dort übernehmen ("erst verschieben, dann speichern").
6. **Minimap-Einblendung** (Engine): nutzt vorhandene Texturen (`MINIMAP<x><y>.TGA`, `UI_WORLDMAP*.TGA`) und unseren Renderer; Umrechnung Welt auf Karte muss belegt werden.
7. **Achievements lokal mit Ereignisbus** (Engine plus Datendatei): der Ereignisbus trägt gleich Session-Statistik, Loot log, Schadensmesser und Kopfgelder; Definitionen als Mod-Daten.
8. **Regler als Daten statt Hooks**: Feld-Patch für `balance.bin` im Mod-System mit Editor im Launcher, dazu Faktoren für Beute, Spawnrate, Gruppenabklingzeit und Regionszähler (in `sacred.ini` oder als Mod-Datei `rules.ini`). Für den Launcher aus dem Desktop-Manager: `requires`/`incompatible` in `mod.ini`, Installationsprotokoll mit SHA-256 und Fehlerbericht als zip.

Bewusst nicht empfohlen: Plugins/DLL-Verwaltung, Twitch-Anbindung, RmlUi-Themen (passen nicht zu einer Engine ohne Hooks), Begleiter und eigene Klassen (lohnend, aber Wochen und abhängig von Kampf-KI und Heldenvorlagen-Format).
