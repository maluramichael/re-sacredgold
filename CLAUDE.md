# re-sacredgold

Reverse Engineering von Sacred Gold (Ascaron, PC, Patchstand 2.28). Referenz: GOG-`Sacred.exe` 2.28, md5 `b35c68aa71b2df1f99ba7e8232fb1013`, PE-Timestamp `0x452F85C7`, ohne Kopierschutz (`docs/exe.md`).

Lokales (Rechner, Pfade, Board, Spieldatenquelle, gemeinsames Handbuch) steht in `CLAUDE.local.md`, die nicht eingecheckt wird.

Ziel: eine eigene, saubere Engine in C++17 wie re-gruntz und re-silver (CMake, VS 2022, Toolset v141_xp, statische Runtime), die die Original-Spieldaten liest. Kein Code aus der Original-Exe, keine Hooks, keine Original-DLLs. Dazu Installer, moderner Auflösungsmodus (freie Auflösung, Breitbild, 4K) und Mod-Support. Läuft auf Windows XP und modernem Windows. Die Original-Exe dient in Ghidra nur als Wissensquelle für Verhalten und Formeln.

## Regeln

- Normale, gerade History ohne Merge-Commits (Zweige vorher rebasen), keine Snapshots. Basisbranch `master`, direkt darauf arbeiten, nur eigene Dateien per Pfad committen (`git add <pfade>`). Pushen erst am Ende einer Welle, weil jeder Push den GitHub-Workflow startet (`.github/workflows/build.yml`).
- Alles Eingecheckte ist öffentlich, auch diese Datei und die History: keine Zugangsdaten, Tokens, Seriennummern, Rechnernamen, lokalen Pfade oder internen Adressen; Internes, das nicht raus soll, unter `.local/`, in `CLAUDE.local.md` oder per `.gitignore`. README und `docs/images/` aktuell halten, Releases über `tools/release.ps1` (Tag `v*`).
- Nie einchecken: Spieldateien, Exes, DLLs, Speicherabbilder, Ghidra-Projekte und Archive (`*.gpr`, `*.rep`, `*.gar`), Decompilat, Zugangsdaten, Seriennummern (`serials.txt` im GOG-Ordner). `.gitignore` deckt das ab, vor jedem Commit `git status` prüfen.
- Fremden Code nur lesen, nichts kopieren. Belegt und vermutet immer trennen; nur Belegtes kommt in `symbols.txt`. Namen aus sacred-bild, sacred-sdk und OpenSacred (`docs/quellen.md`) nur lokal einspielen, nicht ins Repo, Lizenzen beachten (GPL-3.0, MIT, Apache-2.0).
- `symbols.txt`: eine Zeile pro Symbol, `Name 0xADRESSE f|l` (f = Funktion, l = Stelle/Variable), Format wie re-nfsu.
- Ergebnisse je Subsystem als Markdown in `docs/` (Deutsch, echte Umlaute, keine Em-Dashes), jede Aussage mit Adresse und Beleg.
- Python nur über `uv run --no-project python -I`.

## Bauen

- `pwsh -File tools/build.ps1 [-NoTest]`: baut `sacred.exe` und `sacred_test.exe` nach `.local/bin` und lässt den Test gegen `.local/game` laufen. Aus Worktrees nimmt das Skript die Spieldaten des Hauptarbeitsbaums.
- `.local/bin/sacred_test.exe <spielverzeichnis> [filter]`, `.local/bin/sacred.exe -shot <datei.bmp> -shot-at <s>` für Bildaufnahmen.
- `uv run --no-project python -I tools/sauber.py [--gate|--update]`: Befund über Schichten, Doppelungen, Dateigröße, Namen und clang-tidy-Komplexität (Handbuch 35). `--gate` läuft im Pre-Push und bricht ab, wenn eine Datei gegenüber `.sauber-basis.json` schlechter wird oder eine neue Datei Funde hat; nach einem Abbau `--update` und die Basis committen. Nicht in der CI.
- Fortschritt (Playbook 16): `uv run --no-project python -I tools/progress.py --record` übernimmt den letzten vollen Testlauf nach `progress/results.json`, `python -I tools/progress.py --check` prüft Chart, `docs/progress.md` und README-Block (Pre-Push und CI), Näheres in `docs/xp-build.md`. Galerie (Playbook 21): `pwsh -File tools/shots.ps1 -Check` prüft README gegen `docs/images/shots.txt`, Aufruf und Herkunft je Bild stehen dort.
- Original als Orakel nativ unter Windows: `pwsh -File tools/oracle/native/build.ps1`, dann `uv run --no-project python -I tools/oracle/native/run.py <Wegwerfkopie> <Ausgabe> --from <GOG-Installation> --scenario <datei>`. Unsichtbarer Desktop, stumm, Zeit- und Speichergrenze; `hook.dll` speichert Bilder und ruft Funktionen des Spiels (Befehle in `hook.cpp`). Beispiel: `7622-*.txt`, Ergebnis in `docs/abweichungen.md` Abschnitt 5. Slice checkpoints (`tools/oracle/scenarios/`, comparison with `tools/oracle_compare.py`): `docs/slice.md`.
- Gemeinsamer Code (Log, Testrahmen, Lua-Host, Menü, Lobby-Kern) kommt aus anvil per FetchContent auf einem festen Tag (`CMakeLists.txt`), nicht mehr aus `common/`. Tag anheben: `uv run --no-project python -I tools/anvil_bump.py --to latest --cmd "pwsh -File tools/build.ps1"`. Der Master-Server-Container klont denselben Tag (`master_server/Dockerfile`, Baukontext `master_server engine/net CMakeLists.txt`). Hooks und `re-history` liegen in `.githooks/`.
- Plan, Aufbau und Stand: `docs/xp-build.md`. Wissensquellen geklont unter `_extern/` (gitignored), nur lesen.
- Spieldaten: eigene GOG-Installation 2.28, per `innoextract` nach `.local/game` (gitignored).

## Original: the Ghidra repository

The analysis of the original (Ghidra 12.1.4: `sacred.exe`, `gameserver.exe`, `tincat2.dll`) lives in its own private repository `re-sacredgold-ghidra`, cloned next to this one. Where to clone it from is in the shared knowledge base, scope `re-sacredgold`.

- Before guessing how the original behaves, look it up there: `uv run tools/ghidra.py find <0xaddress|name>`.
- Write what you find out back at once (`tools/ghidra.py name` / `comment`, structs in `types/`, mark guesses with `assumption:`), then add a summary with the address to `docs/` here. Proven addresses also go into `symbols.txt`.
- Never in this repository: Ghidra projects or archives (`*.gpr`, `*.rep`, `*.gar`), decompiled code, original game files.

## graphify

This project has a knowledge graph at graphify-out/ with god nodes, community structure, and cross-file relationships.

Rules:
- For codebase questions, first run `graphify query "<question>"` when graphify-out/graph.json exists. Use `graphify path "<A>" "<B>"` for relationships and `graphify explain "<concept>"` for focused concepts. These return a scoped subgraph, usually much smaller than GRAPH_REPORT.md or raw grep output.
- If graphify-out/wiki/index.md exists, use it for broad navigation instead of raw source browsing.
- Read graphify-out/GRAPH_REPORT.md only for broad architecture review or when query/path/explain do not surface enough context.
- After modifying code, run `graphify update .` to keep the graph current (AST-only, no API cost).
