# Doku: Index

Dokumentation von re-sacredgold, einer inoffiziellen Fan-Engine für Sacred Gold.

Eine Zeile je Datei. Suchen mit `git grep "Begriff" docs`.

## Überblick

- [architecture.md](architecture.md): Schichten der Engine und Ordner (englisch)
- [xp-build.md](xp-build.md): Ziel, Meilensteine, Stand und Bauen
- [plan.md](plan.md): Slice 1 in Spielreihenfolge, was "gleich dem Original" heißt
- [slice.md](slice.md): Oracle (the original on a hidden desktop) and checkpoints
- [abweichungen.md](abweichungen.md): wo die Engine bewusst oder noch fehlerhaft abweicht
- [progress.md](progress.md): Fortschritt aus dem letzten vollen Testlauf (erzeugt)
- [manual.md](manual.md): install, launcher, keys, extras, saves, multiplayer, mods (English)
- [building.md](building.md): requirements, build and test commands, command line, autopilot, master server, folders (English)
- [macos.md](macos.md): nativer macOS-Build
- [testing.md](testing.md): what testers can play, with videos of the original (English)

## Spiel durchspielen

- [durchspielen.md](durchspielen.md): Autopilot, Beweislauf und was er findet
- [loesungsweg.md](loesungsweg.md): Lösungsweg der Hauptquest in Spielreihenfolge

## Module der Engine

- [module-audio.md](module-audio.md): Ton, Musik, Tonprofile
- [module-combat.md](module-combat.md): Kampf, Waffen, Tod, Erfahrung
  - [combat/kampfkuenste.md](combat/kampfkuenste.md): Kampfkünste im Spiel
    - [combat/kampfkuenste/ablauf.md](combat/kampfkuenste/ablauf.md): Bedienung, Ablauf, Regeln für alle Künste
    - [combat/kampfkuenste/klassen.md](combat/kampfkuenste/klassen.md): Künste je Klasse und gerufene Kreaturen
    - [combat/kampfkuenste/combos.md](combat/kampfkuenste/combos.md): Combos
  - [combat/nachtform.md](combat/nachtform.md): Nachtform der Vampirin
  - [combat/creature-spells.md](combat/creature-spells.md): Zauber der Kreaturen
  - [combat/region-bosses.md](combat/region-bosses.md): Kills that bring the boss of a region
  - [combat/messung-original.md](combat/messung-original.md): Messungen gegen das laufende Original
- [module-events.md](module-events.md): Ereignisbus und Erfolge, Sitzungsstatistik, Beute-Protokoll, Schadensanzeige
- [module-flow.md](module-flow.md): vom Menü ins Spiel, Skript-Host, Kreaturen und Objekte
- [module-game.md](module-game.md): Welt, Held, Laufen, Wegsuche, Darstellung
  - [game/licht-wetter-partikel.md](game/licht-wetter-partikel.md): Tag und Nacht, Licht, Wetter, Partikel, Wirkungen
- [module-gamedata.md](module-gamedata.md): Tabellen und Texte der Spieldaten
- [module-gfx.md](module-gfx.md): Renderer (Direct3D 9, Software)
- [module-horses.md](module-horses.md): Pferde
- [module-hud.md](module-hud.md): Spieloberfläche, Inventar, Werte
  - [hud/questbuch-karten.md](hud/questbuch-karten.md): Questbuch, Weltkarte, Übersichtskarte
  - [hud/zusatzfunktionen.md](hud/zusatzfunktionen.md): Punkte verteilen, Vergleich, Lootfilter, Truhe, Cheats
  - [hud/inventar.md](hud/inventar.md): Inventar, Werte, Händlerfenster, Combos-Seite
  - [hud/layout.md](hud/layout.md): Layout, Töne, Minikarte, hohe Auflösungen
- [module-interact.md](module-interact.md): Anklicken, Behälter, Türen, Händler, Aufheben
- [module-model.md](module-model.md): Granny-Modelle und Animationen
- [module-mods.md](module-mods.md): Technik des Mod-Supports
- [module-net.md](module-net.md): Mehrspieler, Spielsuche, Einstellungen
  - [net/protokoll.md](net/protokoll.md): Pakete von Spiel und Master
  - [net/koop-regeln.md](net/koop-regeln.md): Kreaturen, Beute, Erfahrung, was nur der Host tut
  - [net/master-server.md](net/master-server.md): Master-Server betreiben, Container, Sicherheit
- [module-rules.md](module-rules.md): Spielregeln als Rechnung (Werte, Treffer, Beute)
- [module-savegame.md](module-savegame.md): eigener Spielstand, Auto-Save, gemeinsame Truhe
  - [savegame/original.md](savegame/original.md): Spielstände des Originals lesen und schreiben
- [module-script.md](module-script.md): NetScript-Formate, Interpreter, Zeitgeber
  - [script/opcodes.md](script/opcodes.md): Typen (Opcodes)
  - [script/funktionen.md](script/funktionen.md): Funktionen der Kreaturen, Gegenstände, Szenen, Pools, Regionen
- [module-smith.md](module-smith.md): Schmied
- [module-ui.md](module-ui.md): Schriften, Bausteine, Menüs, internes Menü
  - [ui/menues-vor-dem-spiel.md](ui/menues-vor-dem-spiel.md): Hauptmenü, Heldenwahl, Ladebildschirm
- [module-video.md](module-video.md): Filme
- [module-world.md](module-world.md): Weltsektoren, Gelände, Objekte

## Für Spieler und Modder

- [installer.md](installer.md): Setup
- [launcher.md](launcher.md): Launcher und Mod-Manager
- [mods.md](mods.md): Mods bauen

## Quellen

- [exe.md](exe.md): Exe-Varianten, Referenz ist GOG 2.28
- [quellen.md](quellen.md): fremde Projekte und Vorbilder
- [ideen-mod-manager.md](ideen-mod-manager.md): Ideen aus dem Sacred Mod Manager (Recherche)
