# re-sacredgold

Reverse Engineering von Sacred Gold (Ascaron, PC, Patchstand 2.28). Referenz: GOG-`Sacred.exe` 2.28, md5 `b35c68aa71b2df1f99ba7e8232fb1013`, PE-Timestamp `0x452F85C7`, ohne Kopierschutz (`docs/exe.md`). Tickets: Kanboard-Board "RE Sacred Gold".

Ziel (Michael, 05.12.2026): eine eigene, saubere Engine in C++17 wie re-gruntz und re-silver (CMake, VS 2022, Toolset v141_xp, statische Runtime), die die Original-Spieldaten liest. Kein Code aus der Original-Exe, keine Hooks, keine Original-DLLs. Dazu Installer, moderner Auflösungsmodus (freie Auflösung, Breitbild, 4K) und Mod-Support. Läuft auf Windows XP und modernem Windows. Die Original-Exe dient in Ghidra nur als Wissensquelle für Verhalten und Formeln.

## Regeln

- `origin` hat zwei Push-Adressen, vault (`git@vault:maluramichael/re-sacredgold.git`) und GitHub (`maluramichael/re-sacredgold`, öffentlich): ein `git push` liefert an beide aus. Normale History mit michael@malura.de, keine Snapshots mehr (Michael, 05.12.2026, Karte 3338; re-playbook Handbuch Abschnitt 15). Basisbranch `master`, direkt darauf arbeiten, nur eigene Dateien per Pfad committen (`git add <pfade>`). Pushen erst am Ende einer Welle oder Karte, weil jeder Push den GitHub-Workflow startet (`.github/workflows/build.yml`). Kein Force-Push mehr.
- Alles Eingecheckte ist öffentlich, auch diese Datei und die History: keine Zugangsdaten, Tokens oder Seriennummern; Internes, das nicht raus soll, unter `.local/` oder per `.gitignore`. README und `docs/images/` aktuell halten, Releases über `tools/release.ps1` (Tag `v*`).
- Nie einchecken: Spieldateien, Exes, DLLs, Speicherabbilder, Ghidra-Projektordner (`*.gpr`, `*.rep`), Zugangsdaten, Seriennummern (`serials.txt` im GOG-Ordner). `.gitignore` deckt das ab, vor jedem Commit `git status` prüfen.
- Fremden Code nur lesen, nichts kopieren. Belegt und vermutet immer trennen; nur Belegtes kommt in `symbols.txt`. Namen aus sacred-bild, sacred-sdk und OpenSacred (`docs/quellen.md`) nur lokal einspielen, nicht ins Repo, Lizenzen beachten (GPL-3.0, MIT, Apache-2.0).
- Andere Repos nur lesen (re-nfsu, re-bfme, re-gruntz, re-silver, xp-gamefixes, Klone unter `_extern`). Dort arbeiten andere Sessions.
- `symbols.txt`: eine Zeile pro Symbol, `Name 0xADRESSE f|l` (f = Funktion, l = Stelle/Variable), Format wie re-nfsu.
- Ergebnisse je Subsystem als Markdown in `docs/` (Deutsch, echte Umlaute, keine Em-Dashes), jede Aussage mit Adresse und Beleg.
- Python nur über `uv run --no-project python -I`.
- Fallen auf beast: Bash läuft über einen rtk-Hook, der Backslashes in Heredocs auswertet (`\b` wird Steuerzeichen). Windows-Pfade mit Vorwärtsschrägstrichen schreiben oder Dateien mit dem Write-Werkzeug anlegen.

## Bauen

- `pwsh -File tools/build.ps1 [-NoTest]`: baut `sacred.exe` und `sacred_test.exe` nach `.local/bin` und lässt den Test gegen `.local/game` laufen. Aus Worktrees nimmt das Skript die Spieldaten des Hauptarbeitsbaums.
- `.local/bin/sacred_test.exe <spielverzeichnis> [filter]`, `.local/bin/sacred.exe -shot <datei.bmp> -shot-at <s>` für Bildaufnahmen.
- Plan, Aufbau und Stand: `docs/xp-build.md`. Wissensquellen geklont unter `_extern/` (gitignored), nur lesen.

## Pfade

| | |
|---|---|
| Spieldaten (Eingabe) | vault `/tank/games/gog/sacred_gold/setup_sacred_gold_2.28_(17769).exe` plus `-1.bin`, per `innoextract` nach `.local/game` (gitignored) |
| Vergleich | Retail-Image DE `/tank/games/pc/Sacred Gold (2005)/Image/` (ProtectDISC, nicht als Referenz) |
| Ghidra | 12.1.4, Projekt unter `.local/ghidra/` über eine Junction ohne führenden Punkt (Ghidra 12 lehnt Pfade mit `.local` ab, Vorlage `ghidra/build.ps1` in re-nfsu) |
| Notizen | `docs/` |
