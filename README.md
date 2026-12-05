# re-sacredgold

Reverse Engineering von Sacred Gold (Ascaron, 2004/2005, Sacred plus Addon Underworld, Patchstand 2.28). Referenz ist die DRM-freie GOG-`Sacred.exe` 2.28 (md5 `b35c68aa71b2df1f99ba7e8232fb1013`, PE-Timestamp `0x452F85C7`), Details in `docs/exe.md`.

Privat (Server), weil hier Analysen der Exe liegen. Keine Spieldateien, keine Exe, keine DLLs und keine Seriennummern einchecken.

## Stand

- `docs/exe.md`: Referenz-Exe und weitere Varianten, mit Beleg.
- `docs/quellen.md`: Recherche vom 05.12.2026 zu bestehenden Projekten (OpenSacred, sacred-bild, sacred-native und andere), Formaten und Communities.
- `docs/xp-build.md`: Plan der eigenen Engine mit Meilensteinen und Stand.
- `docs/mods.md`: Mod-Support (Ordner, Ladereihenfolge, geplante Einzeleinträge).
- Engine-Gerüst (CMake, `engine/`, `app/`, `tests/`): Meilenstein 1 Texturen erledigt, alle 25.538 Texturen lesbar.

Bauen und testen: `pwsh -File tools/build.ps1` (Visual Studio 2022 mit Toolset v141_xp, Spieldaten in `.local/game`). Prüfansicht: `.local/bin/sacred.exe -preview textures -gallery 8000`.

## Ziel

Eine eigene, saubere Engine in C++17 (wie re-gruntz und re-silver), die die Original-Spieldaten der GOG-Fassung liest, ohne Code aus der Original-Exe und ohne Original-DLLs. Mit Installer, modernem Auflösungsmodus (freie Auflösung, Breitbild, 4K) und Mod-Support. Läuft auf Windows XP und modernem Windows. Plan in `docs/xp-build.md`.

Tickets: Kanboard-Board "RE Sacred Gold".
