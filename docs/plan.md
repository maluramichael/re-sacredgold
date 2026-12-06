# Plan: Sacred Gold in Spielreihenfolge

Stand 06.12.2026. Auftrag der Auftraggeber (06.12.2026, über den Master): "Der soll auch Vollgas wie Evermore einen laufenden Stand von vorne an bauen und weitermachen." Vorbild ist re-evermore `docs/plan.md`, Abschnitt "Meilensteine: Slice 1 in Spielreihenfolge".

Daraus folgt: Gebaut und geprüft wird in der Reihenfolge, in der das Spiel abläuft. Ein Schritt ist erst fertig, wenn er gleich dem Original ist, automatisch gegen das Original geprüft, Bilder offscreen. Von vorn bis zum aktuellen Schritt gibt es immer einen lauffähigen Stand; nichts wird außerhalb der Reihenfolge gebaut. Die Meilensteine in `docs/xp-build.md` bleiben die Liste der Grundlagen, dieser Plan ersetzt sie als Arbeitsreihenfolge.

Am 05.12.2026 abends hat der Auftraggeber gesagt, dass vieles noch nicht geht und vieles komplett anders ist als im Original (Kommentar an Karte 3304). Deshalb ist nach der neuen Definition noch kein Schritt fertig: Was es schon gibt, steht als "vorhanden, ungeprüft" in der Tabelle, und was dazu schon als falsch bekannt ist, steht in `docs/abweichungen.md`.

## Was "gleich" heißt

Sacred ist ein PC-Spiel mit Zeitgeber, Zufall und Fließkomma; Bilder lassen sich nicht wie beim SNES Bild für Bild byte-gleich vergleichen. Festlegung:

- Verglichen wird in 1024x768, der einzigen Auflösung des Originals im Spiel. Die Engine hat dafür einen Original-Modus (1024x768, UI-Maßstab 1, keine eigenen Ergänzungen); freie Auflösung, Breitbild und 4K bleiben als eigene Einstellungen, geprüft wird ihr Bild gegen das 1024x768-Bild an derselben Stelle.
- Bildvergleich je Prüfpunkt: Anteil abweichender Pixel und mittlere Abweichung unter einer Schwelle, die pro Prüfpunkt im Test steht. Animierte Stellen (Wasser, Feuer, Figuren in Bewegung, Mauszeiger) werden per Maske ausgenommen und über den Zustand geprüft.
- Zustand aus dem Speicher des Originals, wo das Bild nicht reicht: Position und Richtung des Helden, Werte, Inventar, Zustand des Menüs. Die Adressen kommen aus Ghidra und stehen mit Beleg in `symbols.txt`.
- Takte und Abläufe (wann ein Knopf klickbar wird, wie lang ein Logo steht, Tempo beim Laufen) werden an der Exe belegt und gegen Zeitstempel des Orakel-Laufs geprüft.
- Zufall: wo das Original würfelt (Treffer, Beute), wird der Zufallsgenerator des Originals nachgebaut (`engine/rules`, schon vorhanden) und mit gleichem Startwert verglichen; geht das nicht, prüft der Test die Verteilung über viele Würfe.

## Orakel

Das Original läuft nicht auf dem Arbeitsrechner: dort wird nebenher gespielt, und `Sacred.exe` geht ins Vollbild und nimmt den Fokus. Stattdessen läuft `Sacred.exe` aus der GOG-Fassung 2.28 unter Wine in einem virtuellen X-Schirm (Xvfb, 1024x768x24) in einem eigenen Docker-Image auf einem Server (`oracle_host` in `.local/machine.json`) (nur Debian-Pakete, Container mit `--rm`, nichts am Host installiert). Eingaben per `xdotool`, Bilder per Bildschirmabzug, später Zustand aus dem Prozessspeicher. Ein Lauf legt seine Bilder und Zeitstempel unter `.local/oracle/<lauf>/` ab; Aufbau, Prüfpunkte und Fallen in `docs/slice.md`.

Grenze: Das Bild entsteht über wined3d und Mesa, nicht über einen Windows-Treiber. Wo das stört, entscheidet die Exe in Ghidra. Der XP-Testrechner XP-Testrechner ist in der Werkstatt und fällt als zweite Quelle vorerst weg.

## Schritte: Slice 1 in Spielreihenfolge

Held des Slice: Seraphim im Feldzug Ancaria (Sacred), Schwierigkeit Bronze. Reihenfolge nach dem Ablauf von 2.28, an der Exe belegt (`docs/module-video.md`): beim Programmstart nur die Logos, das Intro erst beim neuen Spiel (Entscheidung05.12.2026).

| Nr | Schritt | Fertig, wenn | Stand |
|---|---|---|---|
| S0 | Orakel: Original unsichtbar starten, feste Eingaben, Prüfpunkte, `docs/slice.md` | Prüfpunkte vom Programmstart bis zur ersten Spielszene reproduzierbar abgelegt, zwei Läufe gleich bis auf die Masken | fertig (06.12.2026): `tools/oracle.ps1` mit Szenario `slice1.txt`, 9 Prüfpunkte vom Start bis in die Kapelle samt Logo-Filmen und Intro, zwei Läufe mit Masken 0,00 bis 0,96 % (`docs/slice.md`); offen für spätere Schritte: Zustand aus dem Speicher, Ton aufnehmen, Intro überspringen |
| S1 | Programmstart: Logos (ASCARON, OEM-Film), Übergang ins Hauptmenü | Bildfolge und Dauer gleich dem Orakel, Überspringen wie im Original | vorhanden, ungeprüft (Filme über DirectShow, Abfolge an der Exe belegt); Orakel: 12 s schwarz, ASCARON 12,5 bis 25 s, OEM 25 bis 33 s, Ladebild 34,8 s, Menü ab 36 s |
| S2 | Hauptmenü mit Musik, Optionen, Abspann | Bild gleich je Untermenü, gleiche Musik zur gleichen Zeit, Knöpfe ab demselben Zeitpunkt klickbar, Optionen mit allen Kästen des Originals | vorhanden, ungeprüft; bekannt anders: sofort klickbar, vier Optionskästen fehlen, Ränder |
| S3 | Einzelspieler: Feldzug wählen, neues Spiel oder Held laden | Bilder und Ablauf der Untermenüs gleich | vorhanden, ungeprüft (Untermenüs, kein "Spiel laden") |
| S4 | Heldenwahl und -erstellung: Klasse, Name, Schwierigkeit | jedes Bild gleich, Figuren mit Ausrüstung, gleiche Eingaberegeln für den Namen | vorhanden, ungeprüft; bekannt anders: Ausrüstung an den Figuren fehlt, Werteband eigene Ergänzung, Namenslänge geraten |
| S5 | Intro-Film beim neuen Spiel, Ladebildschirm | Film und Ladebild gleich (Zierstücke, Schrittnamen) | vorhanden, ungeprüft; bekannt anders: Ladebild ohne Zierstücke und Schrittnamen |
| S6 | Erste Spielszene: Seraphim an der Startzelle (Kapelle), HUD, Uhrzeit, Licht, Musik | Bild am Prüfpunkt gleich, Zustand (Position, Richtung, Werte, Inventar) gleich | vorhanden, ungeprüft; bekannt anders: keine Schatten, kein Licht und keine Tageszeit, Ausrüstung am Helden fehlt, Bäume werden nicht ausgeblendet, Musiklogik fehlt |
| S7 | Speichern und Laden: Esc-Menü, Spielstand schreiben, aus dem Menü laden | Spielstand des Originals lädt in der Engine, eigener Spielstand lädt im Original, Bild nach dem Laden gleich | offen (kein Speichern, Esc-Menü eigene Gestaltung); wann das Original zuerst schreibt, wird an der Exe geprüft |
| S8 | Laufen: Klick, gehaltene Taste, Wegsuche, Kollision, Kamera, Animation | gleiche Eingaben ergeben gleiche Wege und Positionen im Zustand, Bild unterwegs gleich | vorhanden, ungeprüft; bekannt anders: A* statt des Verfahrens der Exe, Animationen nicht überblendet |
| S9 | Erster Kampf: die ersten Gegner vor der Kapelle, Treffer, Schaden, Erfahrung, Beute | gleiche Treffer und Schäden bei gleichem Zufall, Gegner besiegbar, Beute gleich verteilt und sichtbar | vorhanden, ungeprüft; bekannt anders: Gegenstände am Boden unsichtbar, keine Kampfkünste, Kreaturen ohne ihre Waffen |
| S10 | Inventar, Ausrüstung, Werte-Fenster, Aufheben und Ablegen | jedes Fenster gleich, Ziehen und Ablegen wie im Original | vorhanden, ungeprüft; bekannt anders: Raster und Ränder, Gegenstandsbilder, Taste C, gehaltener Gegenstand fällt nicht in die Welt |

Danach in dieser Reihenfolge (eigene Schritte, sobald S10 fertig ist): erstes Gespräch und erste Quest, Händler, Questbuch und Karte, Kampfkünste, Tag und Nacht, das ganze Startgebiet.

## Grundlagen

Was der Slice unterwegs braucht und schon steht (Einzelheiten in `docs/xp-build.md`, Abschnitt "Stand"):

| Nr | Inhalt | Stand |
|---|---|---|
| G1 | Gerüst, Toolchain v141_xp, Hintergrundmodus, Icon, Setup, Launcher, CI, Fortschrittsmessung | fertig |
| G2 | Formate: PAK, Texturen, Welt, Granny-Modelle, Tabellen und Texte, Ton, Filme, NetScript | fertig (alle Dateien ohne Rest gelesen) |
| G3 | Renderer D3D9 mit Software-Rückfall, freie Auflösung, Fenstermodi, Anzeige-Tests | fertig; Original-Modus 1024x768 für den Vergleich kommt mit S1 |
| G4 | Mods, Mehrspieler-Grundstufe | vorhanden, ruht bis nach dem Slice (Karten 3334, 3343 bis 3351 im Backlog) |

## Bewusste Abweichungen im Original-Modus

Entscheidung(06.12.2026, über den Master): Diese fünf Abweichungen bleiben, jede als Einstellung. Im Original-Modus sind sie aus, und dort wird gegen das Orakel geprüft:

- Hauptmenü sofort klickbar statt erst nach einigen Sekunden (S2).
- Taste C öffnet das Werte-Fenster allein (S10).
- HUD auf breiten Schirmen an den Rändern verankert (S6).
- Werteband und gesperrte Einträge in der Heldenwahl (S4).
- Wegsuche A* statt des Generationen-Verfahrens der Exe; im Original-Modus läuft das Verfahren der Exe, S8 prüft damit.

Karten: S0 bis S10 sind die Karten 3407 bis 3417 im Board "RE Sacred Gold".
