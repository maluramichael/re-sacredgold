# Mod-Support

Stand 05.12.2026, Entwurf. Umgesetzt ist nur die Überlagerung ganzer Dateien (`engine/assets/vfs`).

Das Original kennt keine Überlagerung: Mods wie Raven Rock schreiben die Pfade in der Exe um (openheilig `formats/pak-containers.md`, "There is no DLC/ override in retail"). Unsere Engine bringt sie von sich aus mit.

## Ordner und Ladereihenfolge (umgesetzt)

- Neben `sacred.exe` liegt `mods/` (oder ein Ordner per `-mods <pfad>`).
- `mods/load_order.txt` nennt je Zeile einen Unterordner, die oberste Zeile gewinnt. Leere Zeilen und Zeilen mit `#` am Anfang zählen nicht, fehlende Ordner werden übersprungen.
- Jeder Mod-Ordner spiegelt das Spielverzeichnis: `mods/meinmod/bin/Balance.bin` ersetzt `bin/Balance.bin`, `mods/meinmod/PAK/texture.pak` ersetzt das ganze Archiv.
- Test: `core_vfs_overlay` in `tests/test_core.cpp`.

## Einzelne Einträge (geplant, Meilenstein 15)

Ganze Archive zu ersetzen ist für Mods unpraktisch (`texture.pak` hat 860 MB). Deshalb sollen Mods einzelne Einträge als lose Dateien mitbringen:

| Art | Ablage im Mod | Ersetzt |
|---|---|---|
| Textur | `textures/<NAME>.tga` oder `.png` | Eintrag gleichen Namens in `texture.pak` (Namen sind nicht eindeutig, es gilt der erste Treffer wie bei `TextureArchive::find`) |
| Modell | `models/<NAME>.grn` | Eintrag gleichen Namens in `models.pak` |
| Ton | `sounds/<nummer>.wav` | Eintrag dieser Nummer in `sound.pak` |
| Text | `text/<sprache>.txt` mit `kennung=text` | Eintrag in `global.res` |
| Tabelle | `tables/<datei>.csv` | Datensätze in `Items.pak`, `Creature.pak`, `Weapon.pak` nach Nummer |

## Skripte

Befund aus dem Paket script (`docs/module-script.md`, 05.12.2026): fast der ganze Inhalt der Welt (Platzierung, Spawns, Beute, Quests, Dialoge, Auslöser, Filme, Musik) steckt in NetScript, die Regeln (Kampf, KI, Bewegung, Gegenstände) nicht. NetScript selbst ist für neue Inhalte zu arm (keine Ausdrücke, keine Schleifen außer ToBegin, nur ganzzahlige globale Variablen, kein Quelltext). Plan:

1. Originalinhalte bleiben NetScript und laufen über den eigenen Interpreter.
2. Erste Stufe ohne Fremdbibliothek: ganze Skriptverzeichnisse über die Überlagerung ersetzen (geht heute schon) oder einzelne Funktionen nach Namen in einem Textformat, das der Disassembler ausgibt und ein eigener Assembler zurückliest.
3. Lua (MIT, C89, baut mit v141_xp) erst, wenn Mods Logik brauchen, die NetScript nicht ausdrücken kann; dann mit derselben Host-Schnittstelle und demselben Zustand wie NetScript.

Entschieden wird das endgültig in Meilenstein 15.
