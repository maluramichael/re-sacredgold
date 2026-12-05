# Quellen und Vorbilder

Recherche vom 05.12.2026: GitHub per `gh`-API (README und Dateibäume gelesen), übriges Netz per Websuche. Nichts davon selbst getestet, Reifeangaben sind Selbstauskunft der Projekte. Sterne und Datum Stand 05.12.2026, Lizenzen laut GitHub. Fremder Code wird nur gelesen, nichts kopiert. Nexus, PCGamingWiki und SacredWiki lieferten HTTP 403, davon gibt es nur Suchtreffer.

Auffällig: Seit Oktober 2026 arbeiten mehrere Projekte mit Ghidra 12.1.4 und KI-Hilfe an genau der GOG-Exe 2.28 (`0x452F85C7`, siehe `exe.md`). Fast alle Repos sind jünger als zwei Monate.

## Reverse Engineering, Nachbau, Symbole

| Projekt | Was | Lizenz | Nutzen |
|---|---|---|---|
| [zarcsis/OpenSacred](https://github.com/zarcsis/OpenSacred) | Offene Engine in Rust/Bevy, Konverter der GOG/Steam-Installation in offene Formate. Laut README M0 bis M5 fertig (Kampf, Items, Quests als Luau, UI, Speichern, Filme), 1.0 wartet auf Durchspieltest. 30 Sterne, seit 17.10.2026, mit Claude Code gebaut. | Apache-2.0 | `docs/re/*.md` (47 Dokumente) mit Adressen der GOG-Exe, getrennt nach confirmed/seen/hypothesis, z. B. Creature-Update `0x5375C0`, `cEngine::renderThread::run` `0x60E350`, Timer-Pause `0x641720`. Ghidra-Skripte in `tools/ghidra/`, Unicorn-Orakel für Kampfformeln, Frida-Treiber. `community_names.py` übernimmt 266 Adressen aus sacred-bild und sacred-sdk. Eigene Symboldateien privat. |
| [kirides/sacred-bild](https://github.com/kirides/sacred-bild) | `ddraw.dll`-Ersatz mit D3D9Ex (beliebige Auflösung, SMAA, GPU-Skinning, SDL3-Controller, UDP-Netz mit Matchmaker), dazu Sacred Gear (Lua-Mods). 40 Sterne. `ccellado/sacred-bild` ist nur ein Fork. | GPL-3.0 | `docs/RE_NOTES.md` (958 Zeilen): `dxDriver7`, `cUI_Manager_runThread` `0x757060`, `cEngine_renderThreadRun` `0x60E350`, Weltansicht, Skinning, Netz, Savegame. `tools/sigs/data/functions_eng.tsv` und `addresses.json` (laut OpenSacred rund 193 echte Namen), Byte-Signaturen DE und ENG, `docs/UDP_PROTOCOL.md`. |
| [Drashi/sacred-native](https://github.com/Drashi/sacred-native) | `Sacred.exe`, `granny.dll` und `tincat2.dll` per Ghidra-Export ahead-of-time nach C übersetzt, läuft nativ auf macOS ARM64 und Linux, eigene Laufzeit für Win32, DirectDraw/D3D7, Miles, DirectShow. 10 Sterne, seit 19.11.2026. | GPL-3.0 | Machbarkeitsbeleg für statische Rekompilation. Export und generierter Code nicht im Repo. |
| [pederadoT/MacUnderworld](https://github.com/pederadoT/MacUnderworld) | Gleiche Idee für die deutsche `sacred.exe` 2.0 (`0x451BBE74`) auf Apple Silicon, P-Code-Interpreter, HLE auf SDL3/Metal. | GPL-3.0 | Zweite Rekompilation, deutsche Exe. |
| [openheilig/research](https://github.com/openheilig/research), [openheilig/engine](https://github.com/openheilig/engine) | Godot-4-Nachbau (frühe Alpha, Seraphim-Eröffnung spielbar) und Doku als Prosa und Tabellen ohne Spielbytes. | MIT (laut README) | Formate: pak, Weltsektoren, granny, pax, Skript-Bytecode, `balance.bin`, `global.res`, `creature.pak`. Engine: Kampfformeln, `script-opcodes.json`, `balance-keymap.tsv`. |
| [bssth/sacred-sdk](https://github.com/bssth/sacred-sdk) | Mod-SDK über `ijl15.dll`-Proxy, kompiliert Lua in das Bytecode-Format `FunkCode.bin`. Verifiziert gegen Steam 2.0.2.28. 13 Sterne. | MIT | `engine/addresses.h` (76 Adressen), RE-Notizen unter `.claude/knowledge/re/`. Bestätigt `ijl15.dll` als Proxy-Slot für eine Hook-DLL. [DarkMatters-Thread](https://darkmatters.org/forums/index.php?/topic/73326-sacred-gold-underworld-modding-sdk-with-lua-support) |
| [Aytackydln/SacredEngineRemake](https://github.com/Aytackydln/SacredEngineRemake) | C#-Formatbibliothek `Sacred.Core` (65 Strukturen), AssetViewer, ItemViewer, DX12-Gerüst. 15 Sterne. | MIT | `docs/game-file-formats.md`: Items/Weapon/texture-PAK, `game.bin`, `global.res`, Granny, Combat Arts, Loot. |
| [ancaria-dev/mappings](https://github.com/ancaria-dev/mappings) | Rund 810 Adressen mit Aufrufkonvention, per Frida, Cheat Engine, Ghidra. | MIT | Gilt für `pureHD.exe` 2.0.2.118, nicht für die Original-Exe. Übrige Repos der Organisation: Mod-Loader (Go, Rust, Frida, Java/Kotlin). |
| Resacred von LordSk | Nachbau-Versuch 2017, `texture.pak` und TGA gelöst, dann eingeschlafen. | ? | [Blog](https://tleroy.io/blog/post/resacred_part_1/), Spiegel bei Sacred Tribute. |

## Formate und Werkzeuge

| Projekt | Was | Lizenz |
|---|---|---|
| [karolak6612/open-grn](https://github.com/karolak6612/open-grn) | Ersatz für `granny.dll` 1.2b, alle 105 Exporte, gegen Sacred Gold getestet (Proof of Concept, KI-erstellt) | MIT |
| [karolak6612/open-grn-converter](https://github.com/karolak6612/open-grn-converter) | Granny `.grn` zu glTF/GLB und zurück | MIT |
| [ancaria-dev/grn2glb](https://github.com/ancaria-dev/grn2glb), glb2grn | Granny-Konverter mit C-ABI | MIT |
| [sonicmouse/SacredGameTools](https://github.com/sonicmouse/SacredGameTools) | Quellen von 2005: Sacred Item Manager, `SacredFilter` mit `LobbyManager.cpp`, `SacredCRC32.h`, `SacredCDKeyFix` | MIT |
| [MairwunNx/SacredUtils](https://github.com/MairwunNx/SacredUtils), [SacredMagician](https://github.com/MairwunNx/SacredMagician) | Konfiguration, `balance.bin`-Editor (archiviert) | Apache-2.0 |
| prod538/sacred-texture-from-pak-extractor, gonX/sacred-savepak-system | Textur-Extraktor, Savegame-PAK (Umfang nicht geprüft) | keine |
| [Sacred Tribute Archiv](https://sacred-tribute.com/community/SACRED/Tools/) | Spiegel alter Community-Werkzeuge, teils mit Quellcode: SacredVault (GlobalResViewer, HeroDump, Process_Analyser, Gameserver_Manager), SonicMouse `SacredMdlExtr`, Paul Siramy `sacred_tex_extractor`, LordSk | gemischt |
| [ModDB Modding Tools](https://www.moddb.com/games/sacred/downloads/sacred-gold-modding-tools) | `global.res`, sound/texture/models.pak, `balance.bin` | ? |

Bekannt aus den Foren: Heldendateien `Hero00.pax` bis `Hero07.pax`, `Sound.PAK` lässt sich entpacken, aber nicht neu packen (DarkMatters, 2022).

## Exe-Eingriffe, Mods, Fixes

- **Inoffizieller Patch 2.29/2.30** im [Sacred-Tribute-Archiv](https://sacred-tribute.com/community/SACRED/Tools/SacredVault/Inoffizieller_Sacred_Patch/): patcht 2.28 per `Patch.bat` zu `sacred_229.exe`, behebt laut Forum Mehrspielerfehler, Niob/Platin und einen Gold-Überlauf. Der Byte-Diff gegen 2.28 wäre eine direkte Quelle für Funktionsbedeutungen (Vermutung). Der Ordner enthält `DEPRECATED_USE_PUREHD_OR_NL.txt`.
- **pureHD, Sacred NL, Raven Rock** (Vitaly Tokarev): Ersatz-Exe plus `pHD.dll`, aufgebaut auf einer "Sacred API" und "Ecx Library", die nirgends dokumentiert sind. [pureHD bei DarkMatters](https://darkmatters.org/forums/index.php?/files/file/783-purehd-mod-for-sacred/)
- [jotatwister/Ancaria-Reforged](https://github.com/jotatwister/Ancaria-Reforged) (GPL-3.0): `ddraw.dll` mit D3D11-Renderer, Widescreen, Stabilitätsfixes.
- [kirides/sacred-gear-reborn-decomp](https://github.com/kirides/sacred-gear-reborn-decomp): vergleicht `SacredReborn.exe` mit der deutschen `sacred.exe` und schneidet die Differenz in Patches.
- DarkMatters 06.2025: Auflösungen über 1080p ohne dgVoodoo per "LegacyD3DResolutionHack" (efrenmanuel).

## Netz

- [kryotek777/Sacred-Gold-LobbyServer](https://github.com/kryotek777/Sacred-Gold-LobbyServer) (C#, AGPL-3.0, 49 Sterne): Lobby-Server für Vanilla-Clients, Open- und ClosedNet, SQLite, Web-API.
- efrenmanuel/SacredServer (Java, 2019), Alby1987/SacredAncariaConnection (C#, MIT, 2021).
- sacred-bild: UDP-Transport, Matchmaker, Notizen zu `tincat2.dll`.
- Ohne Emulator: Hamachi, ZeroTier, RadminVPN, fester Lobby-Eintrag in `settings.cfg`, Ports 2005 bis 2010 (GOG-Forum).

## Communities

- DarkMatters, Forum 428 "Sacred Gold (Underworld) Mods and Modding", aktiv 2025/2026.
- Sacred Tribute: [Archiv](https://www.sacred-tribute.com/archive/), Discord, [GOG-Forum](https://www.gog.com/forum/sacred_series/sacred_tribute_project), [World of Players](https://forum.worldofplayers.de/forum/threads/1575618-SACRED-Tribute-Web-Archiv).
- Nexus "Sacred", ModDB, SacredWiki, [Steam-Diskussionen](https://steamcommunity.com/app/12320/discussions/).

## Nicht gefunden

Quellcode-Leak oder offizielle Freigabe, veröffentlichte Ghidra- oder IDA-Datenbank mit Symbolen, Doku zu "Sacred API" und "Ecx", ein systematischer Abgleich der deutschen 2.0 gegen GOG-ENG (nur Signaturen in sacred-bild). GitLab und Codeberg sind noch nicht durchsucht.

## Fazit

Die Dateiformate sind weitgehend gelöst, es gibt einen weit fortgeschrittenen Nachbau (OpenSacred) und zwei lauffähige Rekompilationen. Was fehlt, ist eine offene, belegte Symbol-Datenbank der `Sacred.exe` mit reproduzierbarem Ghidra-Build. Die Namen sind über OpenSacred `docs/re/`, sacred-bild `RE_NOTES.md` und `functions_eng.tsv` sowie sacred-sdk `addresses.h` verstreut. Diese Namen werden nur lokal eingespielt (wie Open-BFME bei re-bfme) und kommen erst nach eigener Prüfung in `symbols.txt`.
