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

Das Original läuft nie auf dem Windows-Desktop: dort wird nebenher gespielt, und `Sacred.exe` geht ins Vollbild und nimmt den Fokus. Stattdessen läuft `Sacred.exe` aus der GOG-Fassung 2.28 unter Wine in einem virtuellen X-Schirm (Xvfb, 1024x768x24) in einem eigenen Docker-Image (`oracle_host` in `.local/machine.json`, derzeit WSL auf dem Arbeitsrechner) (nur Debian-Pakete, Container mit `--rm`, nichts am Host installiert). Eingaben per `xdotool`, Bilder per Bildschirmabzug, später Zustand aus dem Prozessspeicher. Ein Lauf legt seine Bilder und Zeitstempel unter `.local/oracle/<lauf>/` ab; Aufbau, Prüfpunkte und Fallen in `docs/slice.md`.

Grenze: Das Bild entsteht über wined3d und Mesa, nicht über einen Windows-Treiber. Wo das stört, entscheidet die Exe in Ghidra.

**Stand 06.12.2026 spät:** Das Orakel läuft auf dem Arbeitsrechner in Docker unter WSL, unsichtbar und ohne Ton (der Auftraggeber: "Hier kannst du testen im Hintergrund, wie du willst."), nichts auf dem Server und kein Warten auf XP-Testrechner. Was in der Tabelle noch "wartet auf XP-Testrechner" heißt, wird mit neuen Läufen nachgeholt.

## Schritte: Slice 1 in Spielreihenfolge

Held des Slice: Seraphim im Feldzug Ancaria (Sacred), Schwierigkeit Bronze. Reihenfolge nach dem Ablauf von 2.28, an der Exe belegt (`docs/module-video.md`): beim Programmstart nur die Logos, das Intro erst beim neuen Spiel (Entscheidung05.12.2026).

| Nr | Schritt | Fertig, wenn | Stand |
|---|---|---|---|
| S0 | Orakel: Original unsichtbar starten, feste Eingaben, Prüfpunkte, `docs/slice.md` | Prüfpunkte vom Programmstart bis zur ersten Spielszene reproduzierbar abgelegt, zwei Läufe gleich bis auf die Masken | fertig (06.12.2026): `tools/oracle.ps1` mit Szenario `slice1.txt`, 9 Prüfpunkte vom Start bis in die Kapelle samt Logo-Filmen und Intro, zwei Läufe mit Masken 0,00 bis 0,96 % (`docs/slice.md`); offen für spätere Schritte: Zustand aus dem Speicher, Ton aufnehmen, Intro überspringen |
| S1 | Programmstart: Logos (ASCARON, OEM-Film), Übergang ins Hauptmenü | Bildfolge und Dauer gleich dem Orakel, Überspringen wie im Original | fertig (06.12.2026): Abfolge wie im Original: 0,5 s schwarz, ASCARON, OEM, Ladebild des Programmstarts (Zustand `startup`, `loading0.bmp`, Balken und Schrittnamen TypeManager bis Ready aus der Exe), Hauptmenü; Filmlängen gleich (in Echtzeit); Überspringen mit Esc, Leertaste, linker und rechter Maustaste wie 0x6A11DD, Enter entfernt; Ladebild gegen das Orakel außerhalb des Schriftzugs 0 abweichende Pixel (`ui_startup_loading_vs_oracle`); wartet auf XP-Testrechner: Schriftzug (Wine ersetzt Times New Roman), Dauer des Ladebilds auf echter Hardware |
| S2 | Hauptmenü mit Musik, Optionen, Abspann | Bild gleich je Untermenü, gleiche Musik zur gleichen Zeit, Knöpfe ab demselben Zeitpunkt klickbar, Optionen mit allen Kästen des Originals | vorhanden, ungeprüft; bekannt anders: sofort klickbar, Ränder; Orakel vorhanden: Hauptmenü `p02-menu`; Untermenüs, Optionen, Abspann, Musik, Zeitpunkt der Klickbarkeit: wartet auf XP-Testrechner; in Arbeit (06.12.2026): erledigt: Mauszeiger MOUSE_MAIN in den Menüs (gleich dem Orakel), Load Game wählbar, Einträge wie cUI_StaticText64FX (Effekt-Texturen, Schatten, Halo; a30d347), Schrift wie cFontTTF gerastert (0994cf7, Strichstärke gleich dem Orakel), Versionszeile bleibt eigene (der Auftraggeber), Optionsfenster mit allen sechs Kästen, Reglern, Auswahlgruppen und Haken nach der Exe (eigene Anzeige-Seite per Knopf); Untermenü Mehrspieler (Local Network, Closed Internet, Open Internet, Zurück nach menus.md; alle drei führen in die eigene Spielsuche), Abspann nach der Exe schon gebaut; Bau fertig, offen nur der Bildvergleich; wartet auf XP-Testrechner: Bilder dieser Untermenüs, Zeitpunkt der Klickbarkeit, Musik; 07.12.2026 (Karte 3482): Optionen, Untermenüs und Laden ohne Spielstände am Orakel `menus/` gemessen und angeglichen (Tests `ui_options_vs_oracle`, `ui_submenus_vs_oracle`, `ui_load_empty_vs_oracle`); offen: Zeile "Display of violence" und 3D-Stufe der Tonqualität |
| S3 | Einzelspieler: Feldzug wählen, neues Spiel oder Held laden | Bilder und Ablauf der Untermenüs gleich | vorhanden, ungeprüft (Untermenüs, kein "Spiel laden"); Orakel vorhanden: "Ancaria Campaign" führt direkt in die Heldenwahl (`p03`); "Load Game": wartet auf XP-Testrechner |
| S4 | Heldenwahl und -erstellung: Klasse, Name, Schwierigkeit | jedes Bild gleich, Figuren mit Ausrüstung, gleiche Eingaberegeln für den Namen | in Arbeit (06.12.2026): Schauausrüstung der Figuren gebaut (Karte 3418), Umrisse gleich dem Orakel `p03`; bekannt anders: dunkle Figuren in Haut und Haar zu dunkel, Werteband eigene Ergänzung, Namenslänge geraten; Orakel vorhanden: `p03-heldenwahl`, `p04-seraphim`; Namenseingabe, andere Klassen, Schwierigkeit: wartet auf XP-Testrechner; Karte 3418 (06.12.2026): Gladiator ohne Rüstung und Schwert, Hose ohne Textur, nicht gewählte Figuren schwarz statt abgedunkelt, Underworld-Heldenwahl eigens prüfen (Figurentabelle 0x9E3248) |
| S5 | Intro-Film beim neuen Spiel, Ladebildschirm | Film und Ladebild gleich (Zierstücke, Schrittnamen) | Ladebild gebaut (06.12.2026): Schrittnamen Initializing, Mixloader, Views, Initgame, Initquest, Openquest, Scripts, Ready aus 0x60AD25 bis 0x60C4D4, Bild außerhalb des Schriftzugs 0 abweichende Pixel gegen `p05-laden-002` (`ui_newgame_loading_vs_oracle`; Scripts steht im Orakel bei 95,4 % statt der 98 des Codes); Film Intro vorhanden, ungeprüft; Orakel vorhanden: Ladebild mit `loading0.bmp` und Schrittnamen, Intro (`p05-*`); Ladebild beim neuen Spiel aus `GFXLOADING`, `LOADGAME.BMP` nur beim Laden eines Spielstands (0x61BB89); Intro überspringen: wartet auf XP-Testrechner |
| S6 | Erste Spielszene: Seraphim an der Startzelle (Kapelle), HUD, Uhrzeit, Licht, Musik | Bild am Prüfpunkt gleich, Zustand (Position, Richtung, Werte, Inventar) gleich | in Arbeit (06.12.2026): Kapelle ohne Fenster gegen `s6-gog` 3,4 % abweichende Pixel (vorher 29,9 %), geprüft von `scene_chapel_vs_oracle`: Lage der Rauten und Figuren, Kamera und Lage des Helden wie im Speicher des Originals, Licht der Figuren, Schatten (Gestalt und Punkte). Dialogfenster mit Rahmen der Tooltips, Schrift 3 und Textfarbe 0xFFFFFF80. Dazu wie im Original: Schwert im Waffenplatz, Kompassnadel zur ersten Quest, "+" der Boni. Bekannt anders: Novizin läuft an ein anderes Ziel, Sonar-Ring am Start fehlt, Nacht und Lichtquellen, Bäume werden nicht ausgeblendet, Haltung ohne Waffenklasse. Gebietsmusik gebaut (`docs/module-audio.md`, ohne Kampf und Nacht), Truhendeckel und "?!" über der Novizin wie im Original (Karte 3483). Werte und Inventar aus dem Speicher noch nicht verglichen |
| S7 | Speichern und Laden: Esc-Menü, Spielstand schreiben, aus dem Menü laden | Spielstand des Originals lädt in der Engine, eigener Spielstand lädt im Original, Bild nach dem Laden gleich | in Arbeit (06.12.2026): Menü im Spiel (UI_WND_ESCMENU) und Fenster der Spielstände (UI_WND_SAVEGAME) nach menus.md gebaut (Lagen und Größen aus der Exe-Vorlage, Bild der Engine unter ~/.claude/screenshots/re-sacredgold/3414), SaveStore (GAMEnn.RSG, Bild 128x96, Test); Speichern und Laden laufen (06.12.2026): eigenes Format RSG1 (game/savegame, interact/interact_save, `docs/module-savegame.md`, Rundlauftest Feld für Feld), Dateien `save/GAMEnn.RSG` neben der Exe, Bild 128x96, Esc-Menü, Fenster aus dem Hauptmenü und im Spiel, F9 und F8, Laden ohne Intro; Fenster, Abfragen, Menü im Spiel und Ladebilder an Orakelbildern nachgemessen (06.12.2026, Karte 3481, `docs/module-ui.md`); 07.12.2026: Spielstände des Originals (GAMEnn.PAK, Version 27) stehen im Fenster und laden Held, Werte, Inventar, Ausrüstung, Lage, Uhrzeit, Questflags und Skriptvariablen (`docs/module-savegame.md` "Spielstände des Originals"); offen: Welt, Questbuch und Karte aus dem Originalstand, eigener Spielstand im Original, Mana und flüchtiger Zustand (Doku), Fenster "Export" |
| S8 | Laufen: Klick, gehaltene Taste, Wegsuche, Kollision, Kamera, Animation | gleiche Eingaben ergeben gleiche Wege und Positionen im Zustand, Bild unterwegs gleich | in Arbeit (07.12.2026): am Orakel gemessen und gleich: Zielpunkt des Klicks, Tempo 296 und 115, Wege Zelle für Zelle (Wegsuche an der Exe nachgelesen samt ihren Fehlern), Wegpunkte, erneute Suche, zweiter Befehl beim Loslassen, gehaltene Taste, Ankunft, Überblenden, Haltung der Waffenklasse, Kamera, Novizin am Start (Karte 3494); Tests `walk_*`, `path_exe_*`, `scene_chapel_vs_oracle`. Offen: Bilder unterwegs sind nur angesehen, nicht geprüft; am Zaun (g1) entscheiden wenige Einheiten, die Engine kommt dort vom selben Klick aus vorbei; Befehl ohne Verzögerung des Welttakts; Ausweichen bei gehaltener Taste vereinfacht; Kreaturen ohne Überblenden und erneute Suche beim Verfolgen (module-game "Laufen gegen das Original") |
| S9 | Erster Kampf: die ersten Gegner vor der Kapelle, Treffer, Schaden, Erfahrung, Beute | gleiche Treffer und Schäden bei gleichem Zufall, Gegner besiegbar, Beute gleich verteilt und sichtbar | vorhanden, ungeprüft; bekannt anders: Beute ohne Flug und Funkeln (liegende Gegenstände werden seit 06.12.2026 gezeichnet), keine Kampfkünste, Kreaturen ohne ihre Waffen; Orakel: wartet auf XP-Testrechner |
| S10 | Inventar, Ausrüstung, Werte-Fenster, Aufheben und Ablegen | jedes Fenster gleich, Ziehen und Ablegen wie im Original | vorhanden, ungeprüft; bekannt anders: Raster und Ränder, Gegenstandsbilder, Taste C, gehaltener Gegenstand fällt nicht in die Welt; Orakel: wartet auf XP-Testrechner |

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
- Wegsuche A* statt des Generationen-Verfahrens der Exe; im Original-Modus läuft das Verfahren der Exe, S8 prüft damit. Skriptwege (NPC_Goto) suchen immer wie die Exe, weil ihr Ende Verhalten des Skripts ist.

Karten: S0 bis S10 sind die Karten 3407 bis 3417 im Board "RE Sacred Gold".
