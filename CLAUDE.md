# re-sacredgold

Reverse Engineering von Sacred Gold (Ascaron, PC, Patchstand 2.28). Referenz: GOG-`Sacred.exe` 2.28, md5 `b35c68aa71b2df1f99ba7e8232fb1013`, PE-Timestamp `0x452F85C7`, ohne Kopierschutz (`docs/exe.md`). Tickets: Kanboard-Board "RE Sacred Gold".

Ziel (05.12.2026): eine eigene, saubere Engine in C++17 wie re-gruntz und re-silver (CMake, VS 2022, Toolset v141_xp, statische Runtime), die die Original-Spieldaten liest. Kein Code aus der Original-Exe, keine Hooks, keine Original-DLLs. Dazu Installer, moderner Auflösungsmodus (freie Auflösung, Breitbild, 4K) und Mod-Support. Läuft auf Windows XP und modernem Windows. Die Original-Exe dient in Ghidra nur als Wissensquelle für Verhalten und Formeln.

## Regeln

- `origin` hat zwei Push-Adressen, Server (`git@server:maluramichael/re-sacredgold.git`) und GitHub (`maluramichael/re-sacredgold`, öffentlich): ein `git push` liefert an beide aus. Normale History mit der Adresse des Besitzers, keine Snapshots mehr (05.12.2026, Karte 3338; re-playbook Handbuch Abschnitt 15). Basisbranch `master`, direkt darauf arbeiten, nur eigene Dateien per Pfad committen (`git add <pfade>`). Pushen erst am Ende einer Welle oder Karte, weil jeder Push den GitHub-Workflow startet (`.github/workflows/build.yml`). Kein Force-Push mehr.
- Alles Eingecheckte ist öffentlich, auch diese Datei und die History: keine Zugangsdaten, Tokens oder Seriennummern; Internes, das nicht raus soll, unter `.local/` oder per `.gitignore`. README und `docs/images/` aktuell halten, Releases über `tools/release.ps1` (Tag `v*`).
- Nie einchecken: Spieldateien, Exes, DLLs, Speicherabbilder, Ghidra-Projektordner (`*.gpr`, `*.rep`), Zugangsdaten, Seriennummern (`serials.txt` im GOG-Ordner). `.gitignore` deckt das ab, vor jedem Commit `git status` prüfen.
- Fremden Code nur lesen, nichts kopieren. Belegt und vermutet immer trennen; nur Belegtes kommt in `symbols.txt`. Namen aus sacred-bild, sacred-sdk und OpenSacred (`docs/quellen.md`) nur lokal einspielen, nicht ins Repo, Lizenzen beachten (GPL-3.0, MIT, Apache-2.0).
- Andere Repos nur lesen (re-nfsu, re-bfme, re-gruntz, re-silver, xp-gamefixes, Klone unter `_extern`). Dort arbeiten andere Sessions.
- `symbols.txt`: eine Zeile pro Symbol, `Name 0xADRESSE f|l` (f = Funktion, l = Stelle/Variable), Format wie re-nfsu.
- Ergebnisse je Subsystem als Markdown in `docs/` (Deutsch, echte Umlaute, keine Em-Dashes), jede Aussage mit Adresse und Beleg.
- Python nur über `uv run --no-project python -I`.
- Fallen auf Build-Rechner: Bash läuft über einen rtk-Hook, der Backslashes in Heredocs auswertet (`\b` wird Steuerzeichen). Windows-Pfade mit Vorwärtsschrägstrichen schreiben oder Dateien mit dem Write-Werkzeug anlegen.

## Bauen

- `pwsh -File tools/build.ps1 [-NoTest]`: baut `sacred.exe` und `sacred_test.exe` nach `.local/bin` und lässt den Test gegen `.local/game` laufen. Aus Worktrees nimmt das Skript die Spieldaten des Hauptarbeitsbaums.
- `.local/bin/sacred_test.exe <spielverzeichnis> [filter]`, `.local/bin/sacred.exe -shot <datei.bmp> -shot-at <s>` für Bildaufnahmen.
- Plan, Aufbau und Stand: `docs/xp-build.md`. Wissensquellen geklont unter `_extern/` (gitignored), nur lesen.

## Pfade

| | |
|---|---|
| Spieldaten (Eingabe) | Server `<Spieldatenordner>/setup_sacred_gold_2.28_(17769).exe` plus `-1.bin`, per `innoextract` nach `.local/game` (gitignored) |
| Vergleich | Retail-Image DE `<Spielearchiv>/Sacred Gold (2005)/Image/` (ProtectDISC, nicht als Referenz) |
| Ghidra | 12.1.4, Projekt unter `.local/ghidra/` über eine Junction ohne führenden Punkt (Ghidra 12 lehnt Pfade mit `.local` ab, Vorlage `ghidra/build.ps1` in re-nfsu) |
| Notizen | `docs/` |

## Playbook (gemeinsames Handbuch aller re-Projekte, der Auftraggeber, 06.12.2026)

Gemeinsames Handbuch und Vorlagen für alle re-Projekte: `../re-playbook` (`HANDBUCH.md`, `templates/`). Es ist die Quelle der Wahrheit für Renderer, Auflösung und Skalierung, Fenster und Alt+Enter, Maus, Launcher, Installer, CI, Icons, Hintergrundmodus, Tests, Orakel und Filme. Vor Arbeit an so einem Thema den Abschnitt lesen: `pwsh -File ../re-playbook/tools/handbuch.ps1 <Nummer oder Stichwort>` (ohne Argument die Abschnittsliste). Etwas Grundsätzliches, das besser gelöst ist als im Handbuch, als Datei nach `../re-playbook/.inbox/` legen (`<JJJJMMTT-HHMM>-<projekt>-<thema>.md`: was, wo gebaut mit Commit, warum, offen). Die Session `private-re-playbook` ordnet es ein und meldet Widersprüche.

## graphify

This project has a knowledge graph at graphify-out/ with god nodes, community structure, and cross-file relationships.

Rules:
- For codebase questions, first run `graphify query "<question>"` when graphify-out/graph.json exists. Use `graphify path "<A>" "<B>"` for relationships and `graphify explain "<concept>"` for focused concepts. These return a scoped subgraph, usually much smaller than GRAPH_REPORT.md or raw grep output.
- If graphify-out/wiki/index.md exists, use it for broad navigation instead of raw source browsing.
- Read graphify-out/GRAPH_REPORT.md only for broad architecture review or when query/path/explain do not surface enough context.
- After modifying code, run `graphify update .` to keep the graph current (AST-only, no API cost).
