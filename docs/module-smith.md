# Schmied

Sockeln und Schmieden wie im Original (#3710). Code: `engine/rules/smith.*` (Rechnung), `engine/game/smith.*` (Werkbank), `engine/interact/smith.cpp` (wer schmiedet), `engine/hud/smith_window.*` (Fenster), Test `tests/test_smith.cpp`. Pferde stehen in `docs/module-horses.md`.

Herkunft: **belegt** heißt an der GOG-Exe 2.28 selbst disassembliert oder an den Spieldaten im Test geprüft. **Übernommen** heißt aus OpenSacred `docs/re/blacksmith.md` (dort am Code belegt), hier nicht nachgelesen.

## Wer schmiedet

- Eine Kreatur mit Bit `0x1000` (Marke 23 von `CreateNPC`) ohne Dialog öffnet Inventar und Schmiedefenster, vor Handel und Kampfmeister (`0x52AB70`, übernommen).
- Der Zwerg mit der Fertigkeit 33 hat im Ausrüstungsfenster bei (190, 105) einen Knopf, der dasselbe Fenster mit ihm als Schmied zeigt (`0x6BAC80`, `0x6B6690`, übernommen).
- Stufe des Schmieds (`0x6A2230`, belegt): Schwierigkeit 0 bis 4, beim Typ 367 eins mehr. Beim Zwerg `floor(min(0,025 s + 0,5, 5))` mit dem Wert `s` der Fertigkeit.

## Raster und Sockel

- Das Raster 3 x 5 nimmt Waffen, Schilde und Rüstungsteile mit mindestens einem Sockel (Kategorien 5, 6, 13, 17, 18, 19, 21 bis 25, 33; übernommen).
- In einen Sockel dürfen Ringe, Amulette, Schmiedeupgrades (26), Runen und die Typen 5100, 6075, 6076, 6089, 6112, 6113 (`0x428780`, belegt).
- Die drei Knöpfe geben die Upgrades der Stufe `t`: 8000 + t (Schleifen), 8020 + t (Härten), 8030 + t (Veredeln), beim Zwerg 8042 + t. Alle stehen in `Weapon.pak` mit Kategorie 26 (belegt im Test `smith_upgrades_in_tables`).

## Preis (`0x6A2B20`, belegt)

`floor((0,05 P + 0,1 S + 500) · n · f)`: `P` Preis des Gegenstands (`+0x08`), `S` Summe dessen, was wartet (Rune 2000, sonst Satzpreis), `n` Sockel aller acht (mindestens 1), `f` 1 oder beim Zwerg `100 / (s + 79)` als float. Gerechnet wie auf der x87 mit 53 Bit und dem float 0,01 (`0x890CB0`): Wert 1000 mit einem Sockel kostet 549.

## Füllen (`0x5BFF60`, `0x5BFB60`, belegt)

- Vor dem ersten Teil merkt sich der Gegenstand `+0x14` bis `+0x18`, `+0x1A` und `+0x1B` in `+0x7A` bis `+0x80` seines Satzes (`0x5C0044`: Objekt `+0x192` ist Satz `+0x7A`). Dafür braucht der Spielstand kein neues Feld.
- Fertigkeit und Fertigkeitsstufe steigen auf die des Teils, wenn dessen Stufe höher ist.
- Schaden (min und max), Widerstände, A, D und `+0x30` des Teils werden addiert, je mal `1 + (k + t)/100` abgeschnitten; `k` 1, 3, 9 für Bronze, Silber, Gold (Art 4 wie Gold, Tabellen `0x5C0420`, `0x5C07F4`).
- Die Schmiedestufe steht im Satz des Teils bei `+0x81`.
- Danach rechnet `0x5D3AB0` den Gegenstand neu: Stufe mindestens die höchste der Teile (`0x5D409A`), verlangte Stufe daraus, verlangte Attribute 0 (`0x5D490B` bis `0x5D491C`), Preis neu.

## Leeren (`0x5C0430`, belegt)

Ein Druck auf einen gefüllten Sockel mit leerem Zeiger kostet nichts und leert alle Sockel: Anteile ab (jeweils mindestens 0), Anforderungen zurück, Stufe `floor((r + 9)/0,8 − 8,5)`. Das Teil des gedrückten Sockels kommt an den Zeiger, ein Upgrade ist verloren, die Teile der anderen Sockel auch. Der Preis des Gegenstands bleibt. Abweichung: Teile, die in diesem Moment erst warten, gehen hier zurück in den Rucksack; das Original verliert sie (`0x6A28C1` bis `0x6A293A`).

## Wirkung beim Helden

- Die Werte des Trägers zählen von den Teilen in den Sockeln nur die Bonusplätze; Schaden, Widerstände, A und D stecken schon im Gegenstand (`0x579DFF`, `0x57A19C`, übernommen).
- Der Händler rechnet mit dem Wert des Gegenstands plus den Preisen der Teile (`0x5BEC70`, übernommen).

## Fenster

640 x 352 oben links. Raster bei (16, 64), vier Sockel ab x 16 alle 88 bei y 232, Knöpfe bei (512, 192), (576, 192), (544, 256), Arbeitsknopf bei (432, 232), Preis mittig darunter, Bildnis bei (524, 42) nach dem Typ (`0x4345C0`, Fälle belegt: 37, 85, 129, 226, 241, 243, 367, 688). Bilder aus der Tabelle `0x9ECEB0` (belegt), Lagen übernommen, Ankerpunkte der Rahmenstücke angenähert. Töne 7108 beim Öffnen und bei der Arbeit, dazu 7100 für das Gold. Auch die rechte Taste auf dem Arbeitsknopf schmiedet.

Beim Schließen (Esc, I, Klick in die Welt) gehen Gegenstand und wartende Teile in den Rucksack, ohne Platz zu Füßen des Schmieds. Vor dem Speichern schließt das Fenster so; das Original speichert bei offenem Fenster nicht.

## Offen

- Sockelzeile im Tooltip eines Gegenstands (welche Sockel er hat und was darin steckt, sieht man nur im Schmiedefenster).
- Das Skript `PlayAnim` mit dem Namen `schmiede` öffnet das Fenster im Original; die Skripte der GOG-Daten rufen es nirgends so.
- Mit einem Bild des Originals ist das Fenster nicht verglichen. Im Bild aus dem Testrenderer (`smith_window_picture`) stimmen Aufbau und Bilder.
- Der Knopf des Zwergs ist nur in der Logik getestet, nicht gesehen.

## Ausprobieren

`tools/try.ps1`, Eintrag `schmied`: Start neben dem Schmied bei Zelle 3253,2867 mit 100000 Gold (`-gold`, nicht im Original-Modus), einer Rüstung mit zwei Sockeln und einem Ring (`-wear 3081,4864`). Schmied anklicken, die Rüstung aus dem Ausrüstungsfenster nehmen und ins Raster legen, einen der runden Knöpfe oder den Ring in einen Sockel, dann den Arbeitsknopf (Hammer). Die Klinge eines neuen Spiels hat keinen Sockel.
