# Modul gamedata: Spieldaten-Tabellen und Texte (Meilenstein 5)

Paket `engine/gamedata/`, Test `tests/test_gamedata.cpp`. Liest alle Tabellen der GOG-Fassung 2.28, die das Spiel neben Grafik, Welt und Skripten braucht: Texte (`global.res`), Item-Typen (`Items.pak` mit Überlagerung `Items03.pak`), Kreaturen, Ausrüstung, Bewegungsparameter, Tonprofile, Auslöser, die Tabellen unter `bin/` und die Heldenvorlagen. Der NetScript-Bytecode (`bin/**/FunkCode.bin` usw.) gehört nicht dazu (späteres Paket).

Stand 05.12.2026: `sacred_test.exe <spiel> gamedata` besteht mit 99 Prüfungen in 11 Fällen, alle Tabellen laden zusammen in unter 0,1 s.

## Quellen und Kennzeichnung

- **OpenSacred** (`_extern/zarcsis-OpenSacred`, Apache-2.0/MIT): `docs/02-data-formats.md` §4.2, §5.5, §6.1 bis §6.3, §8, §9, §10.1; `docs/re/items.md` ("The template", "Defects the community reports").
- **openheilig** (`_extern/openheilig-research`, MIT): `formats/global-res.md`, `formats/creature-pak.md`, `formats/pak-containers.md` ("Generated weapon definitions", "Three corrections", "Not this format"), `formats/balance-bin.md` ("Counted tail and HorseData"), `formats/pax-saves.md`.
- **Aytackydln** (`_extern/Aytackydln-SacredEngineRemake`, MIT): `docs/game-file-formats.md` (Feldnamen `SacredEquipmentLayout`, `ItemsPakEntryModelDescLayout`, `SoundProfilePakEntryLayout`, `SacredSetEntryLayout`).
- sacred-bild (GPL-3.0) nicht benutzt.

Kein Code übernommen, nur Formatwissen. **belegt** heißt: von `tests/test_gamedata.cpp` an den Dateien der GOG 2.28 geprüft (Zählung oder Wert steht als Prüfung im Test). **vermutet** heißt: aus einer Quelle übernommen, aber an den Daten nicht prüfbar. Adressen der Exe stammen aus den Quellen, nicht aus eigener Ghidra-Arbeit; deshalb kommt nichts davon in `symbols.txt`.

Texte des Spiels stehen in keiner Repo-Datei. Der Test vergleicht nur Kennungen, Zählungen und einen Klassennamen; die Übersicht (`gamedata_overview`) druckt Beispieltexte zur Laufzeit.

## Dateien des Moduls

| Datei | Inhalt |
|---|---|
| `text.h` | `sacred_hash`, `sacred_hash_number`, `utf16le_to_utf8`, `TextTable` (global.res) |
| `items.h` | `ItemType` (128 Byte roh mit benannten Zugriffen), `ItemTable`, `apply_weapon_inheritance` |
| `weapons.h` | `ItemValues` (130-Byte-Wertesatz), `WeaponRecord`, `WeaponTable` |
| `creatures.h` | `CreatureRecord`, `CreatureTable` |
| `motions.h` | `MotionParams`, `MotionTable` |
| `sound_profiles.h` | `SoundProfile`, `SoundProfileTable` |
| `sound_pak.h` | `SoundPak`: `PAK/sound.pak` über `PakFile`, Art je Kennung (`SoundKind::Wave`, `Mp3`, `Empty`), Rohdaten, `decode(id)` |
| `sound_profile_pick.h` | `SoundProfiles`: `PAK/sndProfiles.pak`, je Profil 8 Gruppen x 8 Plätze; `pick(group, rand)` wie das Original; Gruppennamen je Profilart |
| `music_table.h` | Musik-Kennung (6500 bis 6717) nach Dateiname unter `mp3/` und zurück, 171 Einträge |
| `sound_bank.h` | `SoundBank`: Zwischenspeicher dekodierter Töne nach Kennung, Profile, Musik öffnen über das Vfs (Mods können `sound.pak`, `sndProfiles.pak` und `mp3/*.mp3` ersetzen) |
| `sound_names.h` | Kennung und Name der Töne, die die Skripte nennen |
| `triggers.h` | `Trigger`, `TriggerTable` |
| `bin_tables.h` | `BalanceTable`, `WorldBin`, `World2Bin`, `SetsBin`, `WpmodBin`, `WeaBin`, `TreppeBin`, `StaticRemapBin`, `PointsBin` (merc, MultiStart), `RustBin` |
| `hero_template.h` | `HeroTemplate` (AMH-Container, Übersicht, Werte, Inventar, Rucksack) |
| `fixed_table.h` | gemeinsame Kopfprüfung der Tabellen fester Satzlänge (CIF, WPN, MHP) |
| `gamedata.h` | `GameData::load(const Vfs&)`: alles in Client-Reihenfolge, Namenshelfer |

Jeder Satz behält seine rohen Bytes (`raw`), auch wo alle Felder benannt sind. Keine Windows-Header im Modul; Dateien kommen über `core/file.h` und `assets/pak.h`.

## global.res (Texte)

Datei `scripts/us/global.res`, 2.760.574 Byte. Die deutsche Retail-Fassung legt ihre Datei unter `scripts/de/global.res` ab (im Installer des deutschen Image nachgesehen); `GameData::load` nimmt sie, wenn `scripts/us` fehlt. Im Spiel gesehen: Fensterreiter, Gegenstandsnamen und Werte deutsch. Der GOG-Installer (2.28) bietet Deutsch und Englisch als Installersprache an, seine `global.res` ist in beiden Fällen byte-gleich die englische.

| Stelle | Inhalt | Herkunft |
|---|---|---|
| `0x00` | u32 Anzahl n = 23.123 (`0x5A53`, liest sich wie `"SZ\0\0"`) | openheilig "The first u32 is a count"; belegt: `4 + 16 n` ist genau der Beginn des ersten Textes |
| `0x04` | n x {u32 Kennung, u32 offset, u32 flags, u32 Länge in Bytes} | OpenSacred §8, openheilig "Layout"; belegt |
| Texte | UTF-16LE ohne Nullzeichen, Text bei `offset + 4` | beide Quellen sagen dasselbe in anderen Worten; belegt: lückenlos in Verzeichnisreihenfolge bis Dateiende |

Belegt: Kennungen streng aufsteigend (binäre Suche), 4 Einträge mit flags != 0, kein Text mit ungepaartem Ersatzzeichen, 1.195.301 UTF-16-Zeichen, 1.257 Texte mit Zeichen außerhalb ASCII, 7.444 Kennungen sind Hashes der Zahlen 0 bis 99.999.

**Hashformel** (OpenSacred §8 nach sacred-sdk, openheilig "The hash"): h = 0 (int32); je Byte c, a bis z groß, `h = int32(h * 113 + c) % 999999991` mit 32-Bit-Überlauf und C-Rest; Kennung `h & 0x7fffffff`. Zahlen werden dezimal geschrieben und gehasht. Belegt mit den Paaren der Quellen (`"1"` 49, `"1024"` 71.320.567, `"37"` 5818, `EWT_Schwert` und `ewt_schwert` 444.989.805) und am Datensatz: die Fertigkeitsnamen 9400 bis 9432 (33 von 33), die symbolischen Schlüssel `UI_QUICKSAVE`, `INVENTAR_RES_PHYSICAL`, alle 9 Regionsschlüssel aus `Balance.bin`, alle 65 Setschlüssel. Ein Gegentest zeigt, dass die Rechnung ohne Überlauf bei langen Namen abweicht.

Vermutet: Bytes ab `0x80` gehen vorzeichenerweitert ein (openheilig); an keinem bekannten Namen prüfbar.

Zugriff: `TextTable::find(id)`, `text(id)`, `text_by_name(name)`, `text_by_number(n)`, UTF-8 über eine eigene Wandlung (Ersatzpaare, ungepaarte werden U+FFFD).

## Items.pak, Items03.pak (Item-Typen)

PAK-Kopf `ITM` v5, 32.768 Plätze, Verzeichnis zu 12 Byte, Sätze zu 128 Byte lückenlos hinter dem Verzeichnis. Belegt: 17.408 Plätze mit Flag 2, 15.360 mit Flag 0, size überall 128; Arten (Byte `+0x00`) 9.010 x 9, 4.533 x 25, 2.485 x 2, 737 x 13, 543 x 34, 38 x 12, 11 x 29, 8 x 8, 5 x 6, 2 x 1, 36 x 0 (wie OpenSacred §6.1); `+0x18` und `+0x1A` sind in allen belegten Sätzen 0 (füllt der Lader, openheilig "Three corrections").

| Feld | Bedeutung | Herkunft |
|---|---|---|
| `+0x00` u8 (u32) | Art; als u32 die Bits für die Zeichenlisten | OpenSacred §6.1 |
| `+0x01`, `+0x02` | Klasse, Unterklasse | OpenSacred |
| `+0x04` | Atlas der Miniaturen | OpenSacred, Aytackydln |
| `+0x08` | texture.pak-Satz des Modells | OpenSacred |
| `+0x0C` | Farbe ARGB | Aytackydln (vermutet) |
| `+0x10` | mixed.pak-Satz | OpenSacred |
| `+0x14` | Größe für Pfeiltreffer | OpenSacred |
| `+0x18` u16 | Zeile in Weapon.pak (Lader) | openheilig, Aytackydln |
| `+0x1A` u16 | Zeile in Creature.pak (Lader) | OpenSacred §6.2 |
| `+0x1C` | Buchtext | Aytackydln (vermutet) |
| `+0x20` | eigene Kennung | OpenSacred, Aytackydln |
| `+0x24` | sndProfiles-Platz | OpenSacred; belegt an 1724 (500) und 5171 (600) |
| `+0x2E` | Kategorie (3 Kreatur, 5 Waffe, 6 Rüstung, 8 Ring, 9 Trank ...) | OpenSacred; belegt an 1, 1724, 5171 |
| `+0x32` u16 | Lichtradius | OpenSacred |
| `+0x37` char[32] | Name (Modell oder Editor), Latin-1 | OpenSacred; belegt (`SERAPHIM.GRN` an 1) |
| `+0x57` f32 | Blickwinkel in Grad | OpenSacred (Aytackydln sagt Radiant, OpenSacred belegt Grad im Client) |
| `+0x5B` bis `+0x64` | Schatten (Zelle, Fuß x/y, Form, Größe) | OpenSacred |
| `+0x66` | Effekttextur | OpenSacred, Aytackydln |
| `+0x6F` | Satz für Blut und Teile | OpenSacred |
| `+0x70` | Modellindex in Models.tmp | OpenSacred |
| `+0x76` u16 | Zielplatz in einer Überlagerung | OpenSacred; belegt: in Items.pak überall 0, in Items03.pak 3999 |

**Überlagerung** (OpenSacred §6.1 nach `0x429190`): ein Satz mit Flag 2 und Kategorie != 0 geht in den Platz `+0x76`, `+0x08` und `+0x66` werden um die Texturzahl der vorher geladenen Texturarchive erhöht, `+0x70` wird 0. Belegt: `Items03.pak` hat genau einen belegten Satz (3999, `Krombacher.grn`), seine Textur 1 wird 25.536 (Zählung von `texture.pak` 25.535 plus 1, wie OpenSacred). Vermutet: nur Werte != 0 werden erhöht (in 2.28 ist `+0x66` dieses Satzes 0), und die Verschiebung für andere `Items<n>.pak` ist die Summe von `texture.pak` und `texture00` bis `texture<n-1>` (OpenSacred nennt die Regel, geprüft ist nur n = 3).

**Vererbungsdurchlauf** (openheilig "Generated weapon definitions", OpenSacred §6.2): erst schreibt jede Weapon.pak-Zeile ihren Index nach `+0x18` ihres Typs; dann kopiert jede Zeile mit Elterntyp in Dateireihenfolge, einmal und nicht rekursiv, den ganzen Eltern-Satz in ihren Typ und behält `+0x18` und `+0x20` (ein `+0x20` von 0 wird der eigene Typ). Belegt: 4.883 Zeilen gestempelt, 2.374 Typen kopiert, alle 2.374 Ziele waren vorher leer (170 davon mit einer höheren Elternkennung als der eigenen, nachgezählt mit einem Probeskript, deshalb zählt die Reihenfolge); danach 19.783 belegte Typen. Belegt an der Stichprobe der Quelle: Typ 7901 hat danach das Modell `SWORD_BASTARD.GRN` von 1724, Weapon.pak-Zeile 4748, Kennung 7901.

## Weapon.pak (Ausrüstung)

`WPN` v8, 4.883 Sätze, kein Verzeichnis. Zwei parallele Tabellen: 4.883 x 258 Byte ab `0x100`, dann 4.883 x 64 Byte (openheilig "Three corrections"). Belegt: Dateigröße genau `0x100 + 4883 * 322`, die 64-Byte-Tabelle ganz 0, Kennungen (`+0x80`) streng steigend von 925 bis 8047, 2.374 Sätze mit Elterntyp, 4.317 Kennungen haben einen Text (wie OpenSacred §6.2).

| Feld | Bedeutung | Herkunft |
|---|---|---|
| `+0x00` f32, `+0x04` f32[3], `+0x10` f32[3] | Vorschau im Inventar: Skala, Drehung, Verschiebung | Aytackydln |
| `+0x1C`, `+0x1D` | Breite, Höhe in Inventarzellen | Aytackydln; belegt an 7901 (1 x 3) |
| `+0x1E` | Waffenart (wählt die Bewegungen) | OpenSacred; belegt an 7901 (1, Schwert) |
| `+0x1F` bis `+0x22` | Ereignissätze (Treffer, Parade, Fehlschlag, "Lol") | Aytackydln (vermutet) |
| `+0x23` | Setnummer, schreibt der Client aus sets.bin | OpenSacred §6.3 |
| `+0x24` | Elterntyp | openheilig, OpenSacred |
| `+0x28` | interner Name, Latin-1 | belegt: höchstens 48 Zeichen |
| `+0x68` u32[6] | Aytackydln "slotDefault"; OpenSacred rechnet es zum Namen (88 Byte) | belegt: überall 0, also Name höchstens 64 Byte und dieser Bereich leer; Bedeutung offen |
| `+0x80` | 130-Byte-Wertesatz `ItemValues` | OpenSacred docs/re/items.md, Aytackydln |

**ItemValues** (Offsets relativ zum Satz): `+0x00` Typ, `+0x04` Flags (Klassenbits, Vorlagenwort 38, Qualität), `+0x08` Preis, `+0x0C` acht Sockel, `+0x14` verlangte Stufe, `+0x15` bis `+0x18` verlangte Attribute, `+0x19` eigene Stufe, `+0x1A`/`+0x1B` Fertigkeit und Stufe, `+0x1C` und `+0x24` Mindest- und Höchstschaden der vier Arten, `+0x2C` A, `+0x2E` D, `+0x30` offen (Aytackydln "BW"), `+0x32` vier Widerstände, acht Bonusplätze aus Bedingung (`+0x3A`), Effekt (`+0x4A`, u32) und Wert (`+0x6A`), `+0x7A` sieben Byte (Aytackydln "minOld"), `+0x81` Schmiedestufe (Aytackydln). Die Namen der Bonusfelder folgen OpenSacred; Aytackydln nennt dieselben Offsets "BonusTypes/Groups/Values" in anderer Zuordnung. Belegt an Satz 7901 mit den Werten aus OpenSacred §9: physischer Schaden 21 bis 23, A 5, D 2, Effekte 811 und 812 mit 14 und 2 (Effekt also bei `+0x4A`).

Name im Spiel: `GameData::weapon_name(id)` = Text der Kennung `sacred_hash_number(id)` (OpenSacred §6.2, belegt 4.317 von 4.883).

## Creature.pak (Kreaturen)

`CIF` v0, 474 x 86 Byte ab `0x100`, kein Verzeichnis. Felder nach openheilig `creature-pak.md` (aus dem Schreiber der Verkaufsfassung), Rollen nach OpenSacred §6.2: Kennung (u32, zugleich Items.pak-Platz des Modells), Klasse, Flags (FLY, BIG, NOSHADOW, GHOST, BANANE, KURVE), Erfahrung a + Stufe * b, sechs Grundwerte, zwei plus 16 Fertigkeitsbytes, Gehen/Laufen (`+0x26`/`+0x28`; Namen nach OpenSacred, im Client belegt; openheilig nennt nur ein Paar), sechs Boni {Art, Ziel}, Werte, Gegnerklassen, Dämpfung 4 x 5.

Belegt: Kennungen eindeutig; kein Flag-Bit außerhalb von `0xF3`; Füllbytes `+0x05`, `+0x07`, `+0x12`, `+0x13` überall 0; Kreatur 1 hat die Werte 22 19 25 22 22 17, Gehen 70, Laufen 180; Kreatur 9 läuft 220; Satz 0 hat Erfahrung 10/10; Kreaturen 36 und 50 teilen ein Modell mit verschiedenen Werten; 449 Kennungen haben einen Text (OpenSacred §8: 25 ohne). Name im Spiel: `GameData::creature_name(id)`.

Die Namensbezeichnungen der Grundwerte (Stärke, Widerstand, Geschick, physische und magische Abwehr, Charisma) sind die Übersetzung der Kürzel STK, RES, GES, REPHY, REMAG, CHARISMA aus dem Schreiber (openheilig); vermutet, wie das Spiel sie anzeigt.

## MOTIONS.PAK (Bewegungsparameter)

`MHP` v1, 3.423 x 198 Byte ab `0x100`. Felder nach OpenSacred §4.2. Belegt: `+0x00` und `+0x04` sind der eigene Index, `+0x02` 0, `+0x06` in einem Satz und `+0xBE` in zwei Sätzen nicht 0, außerhalb der Felder `+0x00..+0x07`, `+0x46` f32[4], `+0x62` f32[9], `+0xBE` ist jedes Byte 0; Satz 0 beginnt mit 0,6 / 0,401854 / 0,508987; 29 Sätze haben einen eigenen Geschwindigkeitsfaktor ungleich 0 und 1 (wie OpenSacred). Vermutet (nur Quelle): `floats_62[0]` ist der Geschwindigkeitsfaktor, `[1]`, `[2]` die Trefferzeitpunkte eines Angriffs. Die Namen der Bewegungen stehen in models.pak (anderes Paket).

## sndProfiles.pak (Tonprofile)

`SPF` v1, 8.192 Plätze, Verzeichnis überall {35, offset, 184}. Satz: Name char[32], u32 1, 20 Byte 0, u16[8][8] sound.pak-Nummern (OpenSacred §10.1, Aytackydln). Belegt: 175 benannte Profile, alle mit `+0x20` = 1 und `+0x24..+0x37` = 0, 2.355 verschiedene Nummern von 100 bis 21.613, Platz 1 ist `music` mit 64 Nummern, `weapon_bow` liegt in 500 bis 516. Welche Gruppe welches Ereignis meint, steht in der Exe (OpenSacred docs/re/sound.md), offen für das Tonpaket.

## World/Triggers.PAK (Auslöser)

`TRG` v1, 2.268 Plätze; bei `0x100` ein einziger Verzeichniseintrag {136, `0x10C`, 36.288} für die ganze Tabelle, deshalb eigener Leser statt `PakFile` (openheilig "Not this format", OpenSacred §5.5). Satz zu 16 Byte: id, u16 16, u16 lo, u16 hi, u16 Zustand, u32 0. Belegt: 1.246 belegt, id = Platz, `+0x04` = 16, Zustand 1, `+0x0C` = 0, hi höchstens 15, `hi << 16 | lo` von 6.102 bis 1.035.146. Vermutet (OpenSacred): der 20-Bit-Wert ist ein Static.PAK-Index; im Client sind `+0x0A` der Türzustand und `+0x04` ein Laufzeitbit.

## bin/*.bin

Jeder Leser verbraucht die Datei genau bis zum Ende (sonst Ausnahme); das ist für alle Dateien belegt.

| Datei | Aufbau | belegt |
|---|---|---|
| `Balance.bin` | u32 4.896, Abbild der Balance-Variablen, dann 7 gezählte Tabellen (OpenSacred §6.3, openheilig "Counted tail") | Werte an OpenSacreds Offsets: BalanceDmg 1,0 (`+0x000`), skilllearn2 6 (`+0x30C`), GameSpeed 1,25 (`+0x6FC`), WaffenAll 0,6 bis 0,95 (`+0x7AC`), AllOverLv 0/4/10/20/35 (`+0x7FC`), DropSonst 1000 (`+0x8A8`), GoldProLevel 20/2000 (`+0x8AC`, `+0x8B0`), TransSize 190 (`+0x960`), TransValu 50 (`+0x964`), DaemonDamageBonus 2,0 (`+0x131C`); Tabellen 33 Item-Listen, 18 Qualitätsgewichte (16 und 17: 300, 544), 16 Qualitätsstufen, 9 HorseData (Klasse 1: 140, 5, 25, 5, 15, 55, 0), 5 Effektchancen (862: 300, 301, 75), 6 Waffenfertigkeitslisten, 32 Regionen (9 benannt, Tötungen 7.500 in Region 1, 3.500 in Region 7) |
| `World.bin` | u32 3.855, 3.855 x i32[3] | erste Zeile (-1, -1, -1), letzte (3854, 4096, 6336); Bedeutung vermutet (OpenSacred) |
| `World2.bin` | u32 32.768, 32.768 Byte | 11.822 Byte nicht 0 (OpenSacred zählt 11.823, vermutlich mit einem Byte des Kopfes); Karte 256 x 128 vermutet |
| `sets.bin` | u32 66, 66 x 112 Byte (OpenSacred §6.3, Aytackydln) | Satz 0 ganz `0xCC`; 65 Sätze mit Setnummer = Platz, Teilezahl = Zahl der Items != 0, Schlüssel mit Bit 31, alle 65 Namen in global.res |
| `wpmod.bin` | u32 572, je Vorlage 53 Wörter, u32 k, k x u32[6] (OpenSacred §6.3, docs/re/items.md) | 572 Vorlagen, 1.010 Boni |
| `wea.bin` | Listen {u32 k, k Kennungen} bis Dateiende | 256 Listen, 906 Kennungen |
| `treppe.bin` | Paare (Zelle, Ziel), Zelle `Stockwerk << 26 \| y << 13 \| x` | 2.494 Paare, Schlüssel streng steigend, 661 verschiedene Ziele |
| `static10_18.bin` | `"map\0"`, u32 2.574, Nullen bis `0x100`, 2.574 x u32[4] | 8 Zeilen ohne zweites Paar (`0xCCCCCCCC`) |
| `merc.bin`, `Addon/merc.bin` | 117 x (0, x, y, Art) | beide gleich; 46 Händler, 28 Schmiede, 23 Kampfmeister, 20 Pferdehändler (Zuordnung der Arten nach OpenSacred) |
| `MultiStart.bin` | 48 x (0, x, y, 0) | 48 Punkte |
| `Rust.bin` | u32 85, je Eintrag u32 k, k x (u32, u32) | 85 Einträge, 506 Paare; Rüstungswechsel: Eintrag = Items.pak `+0x74`, Paare (Kreaturtyp, Gegenstand), `0x43CA20` (`module-combat.md`) |

Bei `Balance.bin` sind nur die oben genannten Schlüssel benannt (`BalanceTable::k*`); alle anderen Wörter liest `f32(offset)`/`i32(offset)` roh. OpenSacred kennt 357 Schlüssel mit Offsets (`opensacred_formats::bin_tables::BALANCE_KEYS`); die Liste ist nicht übernommen.

## Templates/Hero0*.ptx (Heldenvorlagen, AMH)

Kopf `"AMH"`, `0x1B`; u32 bei 4 = 16, bei 8 = 556, bei `0x1C` bis `0x28` = 1, 9, 2, 20000 (OpenSacred §9, korrigierte Lesart). Bei `0x100` 16 Plätze {Kennung, offset, Größe}. Gepackte Abschnitte: `0xBAADC0DE`, gepackte Länge, 24 Byte 0, zlib (`core/inflate`). Belegt an allen 8 Vorlagen: Kopf wie angegeben; 8 Abschnitte in der Reihenfolge `0xC7`, `0xCA`, `0xCB`, `0xC8`, `0xC3`, `0xC4`, `0xCD`, `0xCE`, lückenlos; `0xCD` entpackt genau 822.824 Byte; `0xC4` hat 64 Byte auf der Platte bei 556 im Verzeichnis (deshalb nimmt der Leser für ungepackte Abschnitte die Länge bis zum nächsten).

| Abschnitt | Gelesen | Herkunft |
|---|---|---|
| `0xC3` Übersicht | Stufe, Klasse, Name (UTF-16), 19 Ausrüstungstypen ab `0x88`, Siege ab `0xED`, hardcore at `0xF3` | OpenSacred §9 |
| `0xC7` Kreatur | Marken `0xFEEDF00D` (16), `0xC0DEF00D` (263), `0xDEADBEEF` (961); Ausrüstung 19 x u32 (435); Klasse (989), Erfahrung, Attribute, verteilte Punkte, Fertigkeiten mit Basis und Bonus, Fertigkeitspunkte, Gold (1051), Grundattribute (1055), Stufe (1067); Kampfkünste ab 1227 (u16 Anzahl, 22 Byte je Eintrag) | OpenSacred §9 "The creature", openheilig "The 0xC7 character stream", "The combat-art LIST" |
| `0xC8` Inventar | Item-Blöcke über ihre Marken: Typ, Objektkennung, Namensschlüssel, gesockelte Sätze, eigener `ItemValues` | OpenSacred §9 "The inventory" |
| `0xCA`, `0xCB` Behälter | sechs u16 (Breite, Höhe an 4 und 5), Raster ab `12 + 0x400` mit 12-Byte-Zellen; at 4,436 the list of main quest items (u32 count, {type, name key} each) and the scrolls (u32 count, u32 each), `0x5DDA30` | OpenSacred §9 "The inventory containers" |
| `0xCD`, `0xCE`, `0xC4` | nur roh | |

Belegt: Klassen 1 bis 6, 8, 9; alle Stufe 1, 5.000 Gold, keine Erfahrung, ohne Namen; Übersichtsklasse = Kreaturklasse; die Grundattribute jeder Vorlage sind genau die Grundwerte des Creature.pak-Satzes mit der Klasse als Kennung; 46 Items und 19 Kampfkünste/Zauber insgesamt (wie die Quellen); jeder Rucksack 20 x 8 mit drei Heiltränken 5171 und der Fackel 5633 (1 x 2, Zelle 60), der zweite Behälter 20 x 10 leer; Hero01.ptx ist der Seraphim mit Typ 7901 in der rechten Hand (Platz 13, Objekt 18) und sonst nichts angelegt.

**Widerspruch zu OpenSacred, am Datensatz entschieden**: OpenSacred §9 sagt, die Wertesätze der Vorlagen-Items gleichen ihren Weapon.pak-Sätzen bis auf den Gürtel 4054. Belegt sind 44 von 46 gleich: neben 4054 (Stufenbytes) weicht auch 7904 in Hero05.ptx ab (Preis um 1 höher). OpenSacreds Aussage, der Seraphim trage im neuen Spiel die Objekte 17 und 18, gilt für das laufende Spiel; in der Datei steht nur 18 in Platz 13 (das kosmetische Item ergänzt der Client).

## Verknüpfungen mit global.res

Belegt (Zählungen im Test): Kreatur und Weapon.pak-Satz über `sacred_hash_number(kennung)`; Sets über die unteren 31 Bit ihres Schlüssels; Regionen über `sacred_hash(name_key)`; Heldenklasse über `sacred_hash_number(klasse)` (Text 1 ist der Klassenname Seraphim, die Übersicht druckt alle acht).

Vermutet: der Name eines Item-Typs ist der Text zu `sacred_hash_number(resource_id)` (+0x20); 2.269 von 2.718 belegten Typen mit Kennung != 0 haben einen solchen Text, nachgezählt mit einem Probeskript, nicht im Test.

## Offene Punkte

- **Kennungskorrektur im Vererbungsdurchlauf**: geklärt am 05.12.2026 in der Exe (docs/module-rules.md "Kennungskorrektur beim Vererben"): beide Korrekturen laufen, erst `0x429950` (Typen 32..713, 7 Typen, ohne `0x4293B0` einer mehr als bei OpenSacred), dann `0x434100` (116 Weapon.pak-Typen, 4053 Kategorie 6 über seine Zeile), dann die Vererbung. `apply_weapon_inheritance` macht das so (`InheritanceStats::range_fixes`).
- **Einzelkorrekturen des Clients**: OpenSacred §6.1 "The client's changes" listet rund hundert Änderungen, die `0x4293B0` und `0x429950` beim Laden an Items-Sätzen vornehmen (Winkel der Helden, Flags, Handschuhe, Tonprofile, Kategorien 163 bis 166 ...). Nicht umgesetzt; gehört zu Meilenstein 7 (Kampf und Items) mit eigener Prüfung in Ghidra.
- **Setnummer nach Weapon.pak +0x23**: der Client schreibt sie beim Laden von sets.bin (OpenSacred §6.3); nicht umgesetzt.
- `Balance.bin`: nur 16 Schlüssel benannt; die übrigen 341 aus OpenSacreds Liste brauchen eine eigene, an der Exe geprüfte Tabelle (Ghidra, Parser um `0x5EAC70`).
- Bedeutung offen: `global.res` flags, Items `+0x0C` und `+0x1C`, Weapon.pak `+0x68..+0x7F` und `+0x1F..+0x22`, ItemValues `+0x30` und `+0x7A`, World.bin, World2.bin, MOTIONS.PAK außer den drei ersten Floats.
- Hash für Bytes ab `0x80` (vorzeichenerweitert nach openheilig) ist an keinem Namen geprüft.
- Der AMH-Behälter und der der Spielstände (AMS) haben einen gemeinsamen Leser, `gamedata/am_container.h`; die Leser für Kreatur, Behälter und Item sind einzeln nutzbar (`hero_template.h`), `gamedata/original_save.h` setzt sie auf die Spielstände an (`docs/module-savegame.md`).
- `HeroTemplate` liest auch die Heldendateien `save/heroNN.pax`: belegt an `__support/save/save/hero06.pax` und `hero07.pax` (Zwerg und Dämonin, Stufe 29; `tests/test_hero_save.cpp`). Hinter dem Raster des Rucksacks `0xCA` fünf Waffensätze zu zwei Hälften von 12 Byte (`HeroContainer::weapon_sets`). Die Fertigkeiten stehen als Basis (`@1025`) und Anteil der Items (`@1033`) getrennt; die Engine nimmt die Basis und rechnet die Items selbst.

## Integration

- **Keine bestehende Datei geändert.** Neu: `engine/gamedata/*` (Glob in `engine/CMakeLists.txt` nimmt sie auf), `tests/test_gamedata.cpp` (Glob in `tests/CMakeLists.txt`), dieses Dokument.
- Abhängigkeiten: `core` (file), anvil (`re/bytes.h`, `re/inflate.h`) und `assets` (pak, vfs). Keine Windows-Header, keine neuen Bibliotheken.
- Einstieg für andere Pakete: `GameData::load(vfs)` lädt alles in rund 0,1 s; einzelne Tabellen haben eigene `load(path)` bzw. `parse(ByteView)`.
- Für die anderen Pakete: Welt (`ItemType::sprite`, `mini_atlas`, Schatten, Triggers), Modelle (`ItemType::model_index`, `texture`, MOTIONS.PAK, `WeaponRecord::weapon_kind`), Ton (`ItemType::sound_profile`, `SoundProfileTable`), Kampf (`CreatureRecord`, `ItemValues`, `BalanceTable`, `WpmodBin`), Oberfläche (`TextTable`).
- Vorschlag für den Integrations-Agenten: in `docs/xp-build.md` die Aufbau-Tabelle um `engine/gamedata/` und die Stand-Tabelle um Meilenstein 5 ergänzen (hier nicht gemacht, um Konflikte mit parallelen Paketen zu vermeiden). Eine Prüfansicht `-preview gamedata` gibt es nicht; die Übersicht druckt `sacred_test.exe <spiel> gamedata_overview`.
- Mods: `GameData::load` geht über `Vfs`, ganze Dateien (`global.res`, `Items0n.pak`, Tabellen) lassen sich also schon jetzt überlagern. Einzelne Texte oder Sätze nach Kennung zu ersetzen (docs/mods.md) braucht noch eine Schreibschnittstelle an `TextTable` und `ItemTable` (Meilenstein 15).
