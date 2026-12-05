# re-sacredgold

Reverse Engineering von Sacred Gold (Ascaron, 2004/2005, Sacred plus Addon Underworld, Patchstand 2.28). Referenz ist die DRM-freie GOG-`Sacred.exe` 2.28 (md5 `b35c68aa71b2df1f99ba7e8232fb1013`, PE-Timestamp `0x452F85C7`), Details in `docs/exe.md`.

Privat (Server), weil hier Analysen der Exe liegen. Keine Spieldateien, keine Exe, keine DLLs und keine Seriennummern einchecken.

## Stand

- `docs/exe.md`: Referenz-Exe und weitere Varianten, mit Beleg.
- `docs/quellen.md`: Recherche vom 05.12.2026 zu bestehenden Projekten (OpenSacred, sacred-bild, sacred-native und andere), Formaten und Communities.
## Ziel

Eine eigene, saubere Engine in C++17 (wie re-gruntz und re-silver), die die Original-Spieldaten der GOG-Fassung liest, ohne Code aus der Original-Exe und ohne Original-DLLs. Mit Installer, modernem Auflösungsmodus (freie Auflösung, Breitbild, 4K) und Mod-Support. Läuft auf Windows XP und modernem Windows. Plan folgt in `docs/xp-build.md`.

Tickets: Kanboard-Board "RE Sacred Gold".
