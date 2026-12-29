# Paket net: Mehrspieler, Master-Server und Spielsuche (Meilenstein 17, erste Stufe)

Stand 05.12.2026. Zwei oder mehr Engines spielen zusammen: einer erstellt eine Sitzung und ist Host, die anderen finden sie in der Spielsuche (Liste vom Master-Server) oder verbinden sich direkt mit IP und Port. Alle starten am Startpunkt des Host-Feldzugs, sehen die anderen Helden als animierte Modelle mit Namen darüber, die Lagen werden übertragen und geglättet, und es gibt einen Chat. Feindliche Kreaturen, Kämpfe, Beute und Erfahrung gehören dem Host und gelten für alle (Abschnitte "Gemeinsame Kreaturen" bis "Was der Host dem Spieler glaubt"); friedliche Figuren, Dialoge und Quests erzeugt jede Engine selbst aus den Skripten.

Kein Ziel ist die Verträglichkeit mit dem Original (`tincat2.dll`, Lobby und Protokoll von Ascaron): das Protokoll gilt nur zwischen Engines von re-sacredgold.

"Belegt" heißt: in einem Test oder Lauf nachgeprüft (Fall in Klammern). "Übernommen" heißt: aus einer Quelle gelesen, nicht selbst geprüft. "Eigene Festlegung" heißt: hier entschieden, ohne Vorbild im Original.

Weitere Abschnitte in eigenen Dateien:

- [net/protokoll.md](net/protokoll.md): "Protokoll"
- [net/koop-regeln.md](net/koop-regeln.md): "Gemeinsame Kreaturen (eigene Festlegung)", "Kreaturen greifen Spieler an (eigene Festlegung)", "Beute (eigene Festlegung)", "Erfahrung in der Gruppe", "Sektoren um jeden Helden", "Kampfkünste: Rückstoß, Verwirrung, Bekehrung", "Was nur beim Host läuft", "Was der Host dem Spieler glaubt"
- [net/master-server.md](net/master-server.md): "Master-Server `re-sacredgold-master`"

## Quellen

| Quelle | Wofür | Art |
|---|---|---|
| OpenSacred `docs/re/fight.md` (Teambonus der Erfahrung, "the players 1 to 16 of that team") | das Original kennt bis zu 16 Spieler | übernommen |
| OpenSacred `docs/re/menus.md` (Untermenü Mehrspieler: LAN, geschlossenes und offenes Internet; Fenster `cUI_NetLobby` und Verwandte nicht verfolgt) | Lage des Eintrags "Mehrspieler" im Hauptmenü | übernommen |
| SacredBild `docs/UDP_PROTOCOL.md` (GPL-3.0) | nur Wissen, keine Zeile übernommen: Kennung am Paketanfang, Antworten an ungeprüfte Absender nicht größer als die Anfrage, Vermittlung mit "Introduce" und "Punch" | Ideen |
| Koop-Plan eines eigenen Spielprojekts (Stufe 1) | Host ist Server und Spieler, vier Spieler, 20 Lagen je Sekunde, der Gast spielt seinen Helden selbst und schickt die Lage, unsinnige Lagen verwerfen, belegter Port und unerreichbarer Host als Fehlerfälle | Ideen aus dem eigenen Projekt |

Die Netzschicht des Originals (`tincat2.dll`, TCP-Strom zum `gameserver.exe`) ist hier nicht gelesen und nicht nachgebaut.

## Dateien

| Ort | Inhalt |
|---|---|
| `engine/net/wire.h/.cpp` | `PacketWriter`, `PacketReader` (little-endian, Texte mit Längenbyte), `clean_text`, `utf8_truncate`, `fnv1a` |
| `engine/net/udp_socket.h/.cpp` | `NetAddress`, `parse_address`, `parse_ipv4`, `DatagramTransport`, `UdpSocket` (Winsock 2 unter Windows, BSD-Sockets unter Linux) |
| `engine/net/protocol.h/.cpp` | Kopf und Nachrichten beider Protokolle, Kodieren und Dekodieren, Ports, Grenzen |
| `engine/net/connection.h/.cpp` | `Connection`: zuverlässig in Reihenfolge, unzuverlässig, Bestätigung, Neusenden, Laufzeit, Zeitüberschreitung |
| `engine/net/interpolation.h/.cpp` | `StateBuffer`: Glättung der Lagen fremder Helden |
| `engine/net/peers.h/.cpp` | `NetHost`, `NetClient`, `RemotePlayer`, `NetEvent` |
| `engine/net/master.h/.cpp` | `MasterRegistry` (Logik des Master-Servers ohne Netz), `RateLimiter` |
| `engine/net/match_reporter.h/.cpp` | `MatchReporter`: what the host measures for the anonymous match report, and its sending |
| `engine/net/browser.h/.cpp` | `SessionBrowser`: Liste vom Master holen, Ping zu jedem Host |
| `master_server/` | `re-sacredgold-master`: `main.cpp` (Schleife um einen Socket), `CMakeLists.txt` (im Projekt und allein unter Linux), `Makefile` |
| `engine/ui/net_screens.cpp` | Spielsuche im Frontend: Liste, Sitzung erstellen, Direkt verbinden |
| `engine/scene/player_figures.h/.cpp` | `PlayerFigures`: fremde Helden als Modelle in der Welt, Kopfpunkt für Namen |
| `app/net_play.h/.cpp` | `NetPlay`: verbindet das Netz mit der Sitzung von `sacred.exe` (Sockets, Spielsuche, Beitritt, Lagen, Figuren, Namen, Chat) |
| `tests/test_net.cpp`, `tests/test_net_ui.cpp` | 9 Fälle, siehe unten |

`engine/net` hat keinen Windows-Header außer in `udp_socket.cpp` und hängt von keinem anderen Modul ab; der Master-Server baut deshalb nur aus `engine/net/{wire,protocol,udp_socket,master}.cpp` und `master_server/main.cpp`.

## Einstellungen

`sacred.ini` (neben der Exe, `ui/settings.h`), alle optional:

| Schlüssel | Vorgabe | Bedeutung |
|---|---|---|
| `master_server` | `games.devnetik.de:26181` (Test-Master) | Master-Server der Spielsuche als `host:port` (ohne Port 26181). Leer: die Spielsuche zeigt "Master-Server: noch nicht festgelegt", es gibt nur "Direkt verbinden" und "Sitzung erstellen" (die Sitzung läuft dann ohne Eintrag in einer Liste). |
| `player_name` | leer | Name im Mehrspieler (leer: "Held"); die Spielsuche zeigt und ändert ihn |
| `net_port` | 26180 | UDP-Port, auf dem ein Host Spieler annimmt |
| `match_report` | 0 | the host sends an anonymous report after a network game, see "Match report"; `-matchreport` for one start |

Optionen von `sacred.exe` (gehen vor): `-master host:port`, `-name NAME`, `-port N`, `-bind IP`. Im Hintergrundmodus (`SACRED_BACKGROUND=1`) binden alle Sockets ohne `-bind` an 127.0.0.1: Testläufe öffnen nichts nach außen und lösen keine Firewall-Abfrage aus. Sonst bindet die Engine an alle Schnittstellen; Windows fragt dann beim ersten Hosten nach der Firewall.

Der Optionsbildschirm schreibt die Datei ganz neu und behält die drei Schlüssel (sie stehen in `UiSettings`).

## Spielsuche

Hauptmenü "Mehrspieler" öffnet die Spielsuche (`Screen::Multiplayer`, eigene Gestaltung mit Rahmen, Titelleiste, Knöpfen und Klapplisten des Originals im Stil des Optionsfensters, mit `UiScale` auf jede Auflösung). Das Untermenü des Originals (LAN, geschlossenes und offenes Internet) entfällt.

- Liste: Sitzung, Spieler (belegt/max.), Feldzug, Schwierigkeit, Ping; 12 Zeilen sichtbar, Pfeile wählen, Doppelklick oder Eingabe tritt bei. Sitzungen mit anderem Engine-Stand oder anderen Mods stehen grau und lassen sich nicht wählen.
- Darunter der Master-Server (oder "noch nicht festgelegt"), der Zustand (Liste, Fehler beim Beitritt) und das Feld "Dein Name".
- Knöpfe: Aktualisieren, Direkt verbinden (Kasten mit Feld `IP:Port`), Sitzung erstellen (Kasten mit Name, max. Spieler 2 bis 16, Feldzug Ancaria/Unterwelt, Schwierigkeit Bronze/Silber), Zurück, Beitreten.
- Danach die Heldenwahl mit den acht Figuren; im Mehrspieler zeigt sie den Namen aus der Spielsuche, die Schwierigkeit legt der Host fest. Zurück führt in die Spielsuche.
- Beim Beitreten zeigt das Frontend den Ladebildschirm, bis das Welcome kommt; Esc bricht ab, Abweisung oder Zeitüberschreitung führen mit Meldung zurück in die Spielsuche.

Eingabefelder brauchten getippte Zeichen: `Window::take_typed` (WM_CHAR im ANSI-Fenster, über die Codepage nach UTF-8) und `UiInput::typed`, `UiInput::key_backspace`.

## Im Spiel

- Der Spieler lädt die Welt mit dem Skriptbaum der Klasse des Hosts (`HeroChoice::world_class`): gleicher Startpunkt, gleiche Kreaturen und Objekte aus Startskript und Sektorfunktionen; Modell und Tempo bleiben die der eigenen Klasse. Nach dem Laden geht Spieler n zur Zelle (Start + 2n, Start + 2), der Host steht auf dem Startpunkt.
- Eigene Lage 20-mal je Sekunde an den Host, der reicht alle Lagen 20-mal je Sekunde an jeden Spieler weiter (jeder bekommt alle anderen). Der Host verwirft unsinnige Lagen (NaN, außerhalb der Welt, Ebene über 15).
- Fremde Helden: Modell der Klasse (Vampirin: ihrer Gestalt, [combat/nachtform.md](combat/nachtform.md)) aus `ActorModels` mit ihrer Ausrüstung (`HeroLook`), Bewegungen nach ihrer Waffe, Laufen bei Gangart 2 oder mehr als 40 Einheiten je Sekunde zwischen zwei Proben, Standhöhe ihrer Zelle auf ihrer Ebene, Richtung aus dem Winkel, in Liste 3 ihrer Zelle wie Kreaturen; im Stockwerk eines Gebäudes nur, wenn der eigene Held die Ebene sieht.
- Namen über allen Helden (auch dem eigenen), die letzte Chatzeile 7 s über dem Kopf des Sprechers, unten links der Verlauf (20 s, mit Meldungen der Engine), oben links der Zustand (Sitzung, Spieler, Ping).
- Chat: Enter öffnet die Eingabe ("Sagen:"), Enter sendet, Esc schließt; solange sie offen ist, gehören Tasten ihr (Esc öffnet dann nicht das Esc-Menü). Der Host reicht Chat weiter und begrenzt ihn auf eine Zeile je Sekunde (fünf auf einmal).
- Feindliche Kreaturen gehören dem Host (nächster Abschnitt), die Beute der Kämpfe liegt für alle da. Friedliche Figuren, Skriptgegenstände, Dialoge und Quests erzeugt jede Engine weiter selbst.

## Testläufe ohne Maus

Alle Prozesse im Hintergrundmodus und nur auf 127.0.0.1; je Prozess eine eigene Kopie von `sacred.exe` in einem eigenen Ordner (sonst teilen sie `sacred.log` und `sacred.ini`).

```
SACRED_BACKGROUND=1 re-sacredgold-master -bind 127.0.0.1 -port 26181
SACRED_BACKGROUND=1 host/sacred.exe -host -session Abendrunde -class 3 -name Gastgeber -master 127.0.0.1:26181 -port 26180 -no-logos -no-intro
SACRED_BACKGROUND=1 client/sacred.exe -join 127.0.0.1:26180 -class 2 -name Gast -no-logos -no-intro -realtime
    -script "await game; +3000:say Hallo Kampfmagier!; +2200:shot two.bmp; quit"
SACRED_BACKGROUND=1 browse/sacred.exe -master 127.0.0.1:26181 -no-logos -script "await menu; +800:click multiplayer; +2500:shot lobby.bmp; quit"
```

`-host` und `-join` starten ohne Menü (Held mit `-class`, Vorgabe Seraphim, `-uw`, `-difficulty`, `-max-players`). Neue Befehle des Testskripts: `type TEXT` (tippen), `say TEXT` (Chat), Ziele `multiplayer`, `refresh`, `join`, `create`, `direct`, `ok`, `cancel`. Mit `-realtime` läuft die Spielzeit in echter Zeit (das Netz läuft immer in echter Zeit).

Belegt im Lauf vom 05.12.2026 (Entwicklungsrechner, 1920 x 1080, Direct3D 9): Host angemeldet nach dem Laden, Spieler verbunden als Spieler 1, beide Helden sichtbar, Chat beim Host angekommen, Ping 5 bis 7 ms, 130 bis 144 Bilder je Sekunde bei beiden Prozessen; die Spielsuche zeigte die Sitzung mit 2 von 4 Spielern.

## Match report

One small record after a network game, from the host to the master server, only with the consent of the player and only to find problems (SAC-7185). Record, packet, sender and the example in the launcher come from anvil (`re/match_report.h`, `re/match_sender.h`, `docs/match-report.md` there); the [manual](manual.md#anonymous-match-report) shows a whole record. The master server names the game `sacred` in its `ServerSpec` and only counts.

- **When:** `NetPlay::leave`, before the host closes the session, once per session. Without `match_report = 1` or `-matchreport`, without a master server or when nobody ever joined, nothing is sent. A guest never sends. Hidden runs only reach a master server on 127.x.x.x, so test runs cannot send anything out.
- **Version:** the release number of `tools/build.py --version`, `dev` in a local build. **Mode:** `ancaria` or `underworld`. **Players:** the most at once with the host, because players come and go. **Duration:** the time with at least one other player.
- **Ping:** the smoothed round trip of every player, every five seconds. **Lost packets:** gaps in the numbers of the unreliable packets the players sent (`Connection::count_loss`), so it is the way to the host only.
- **Ended:** `host left` when players were still connected. Otherwise the last one to leave decides: a time-out is `connection lost`, leaving by oneself is `finished`. After the end of the campaign it is always `finished`. A crash of the host sends nothing.

## Tests

| Fall | Prüft |
|---|---|
| `net_wire` | Schreiben und Lesen, little-endian, Texte gekürzt und gesäubert, Adressen mit und ohne Port, kaputte Adressen, Prüfsumme der Mod-Liste |
| `net_protocol` | Kopf, andere Version, Nummern mit Überlauf, Hello, Welcome, Lagen, Chat, unsinnige Lagen, Richtung, Register, Liste-Anfrage 128 Byte, Antwortseite unter dem Vierfachen |
| `net_reliability` | 300 zuverlässige Nachrichten je Richtung bei 30 % Verlust, Verdopplung und Vertauschung; unzuverlässig nie rückwärts; Laufzeit; Zeitüberschreitung nach 10 s |
| `net_interpolation` | Glättung bei schwankender Laufzeit, Teleport, verspätete Probe |
| `net_master_logic` | Anmelden, Auffrischen, fremder Schlüssel, Grenzen je Adresse und gesamt, Namen, Liste, zu kleine Anfrage, Vermittlung, Abmelden, Ablauf, Rate-Limit, Unsinn, Speicher |
| `net_host_client_memory` | Host und vier Spieler im Speicher mit 10 % Verlust: annehmen, voll, andere Mods, Nummern, Sitzung, Lagen in beide Richtungen, Chat über den Host, Zeitüberschreitung und Wiederverbinden mit derselben Nummer, Trennen, Host beendet, Host nicht erreichbar |
| `net_loopback` | echte Sockets auf 127.0.0.1, Master, Host und Spieler im selben Prozess: Sitzung in der Liste mit Ping, Beitritt über die Liste (vermittelt), Lage und Klasse in beide Richtungen, Chat, Abmelden beim Beenden. Gemessen: in der Liste nach 25 ms, beigetreten nach 40 ms, Lage nach 55 ms |
| `net_session_browser_ui` | Spielsuche im Frontend ohne Renderer: Liste anfordern, gesperrte Sitzung, Auswahl beim Auffrischen, Beitreten mit Name, Heldenwahl, StartGame mit Adresse und Kennung; Sitzung erstellen mit getipptem Namen und drei Klapplisten; Direkt verbinden; Zurück und Esc |
| `net_settings` | `master_server`, `player_name`, `net_port` in `sacred.ini`, kaputte Werte, leerer Master |
| `net_match_report_consent` | a socket as master server: no packet without the tick or in an unattended run, exactly one with it, a new session starts from nothing |
| `net_match_report` | what the host measures: nobody joined, host left, last player quit or timed out, campaign over, players, duration, ping, 20 % lost packets, the record through the packet of anvil |
| `net_world_strike_wire`, `net_world_block_wire_and_limits` | Schlag und Kampfwerte auf der Leitung, Grenzen für gemeldete Werte |
| `net_world_shared_kill` | Abbilder, Tod beim Host, Erfahrung beim Spieler, Entfernen |
| `net_world_creature_attacks_guest` | Kreatur greift den fernen Spieler an, Leben sinkt beim Spieler, Gefallener wird verlassen |
| `net_world_far_player_sectors` | Sektoren um einen fernen Spieler betreten, geladen, Feinde dort sichtbar, wieder verlassen |
| `net_world_party_split`, `net_world_party_experience` | Topf und Anteile der Gruppe, Erfahrung für Spieler und Host, Entfernung |
| `net_world_shared_loot`, `net_world_loot_from_guest_kill` | Beute liegt bei allen, Anspruch beim Host, Gold je Spieler, zu weit, Beute einer Tötung durch den Spieler |
| `net_world_art_effects` | Rückstoß und Verwirrung beim Host, Unsinn und Takt abgelehnt |
| `net_world_arts_reach_host` | die echten Künste (Tritt, Verwirrung, Bekehrung) gehen vom Spieler an den Host, beim Spieler bleibt nichts hängen |
| `net_night_form` | Nachtform der Vampirin beim Host und bei einem später Beigetretenen: Typ, Teile, Bewegungen, Wirkung und Ton des Wechsels, zurück durch 1023 und durch die Zeit |
| `net_form_wire`, `net_shown_type` | Gestalt, Uhr des Wechsels und Ausrüstung auf der Leitung, Unsinn abgelehnt |
| `net_world_validation` | gefälschte Kampfwerte, Schläge und Zauber, Schlagtakt, gefälschter Block |

## Bilder

Unter `docs/images/`, aufgenommen mit den Testläufen oben (Hintergrundmodus, Direct3D 9, 1920 x 1080, BMP mit ffmpeg nach PNG):

| Bild | Zu sehen |
|---|---|
| `multiplayer-session-browser.jpg` | Spielsuche mit der Sitzung "Abendrunde" (2 von 4 Spielern, Ancaria, Bronze, Ping 5 ms) vom lokalen Master-Server |
| `multiplayer-create-session.jpg` | Kasten "Sitzung erstellen" über der Spielsuche |
| `multiplayer-two-heroes.jpg` | Bild des Spielers: sein Gladiator "Gast" und der laufende Kampfmagier "Gastgeber" des Hosts am Startpunkt des Kampfmagiers, Namen über den Köpfen, Chatzeile über dem Gladiator und im Verlauf |

## Entscheidungen

- UDP mit eigener kleiner Zuverlässigkeit statt TCP: Lagen sollen nicht hinter verlorenen Paketen warten, und ein Port für alles erlaubt das Lochstanzen.
- Eine Nachricht je Datagramm: einfacher Code, die Mengen sind klein (vier Spieler, 20 Lagen je Sekunde, rund 1 bis 2 kB/s je Spieler und Richtung am Host).
- Der Spieler bewegt seinen Helden selbst und meldet die Lage (wie im Koop-Plan Stufe 1); der Host prüft nur auf Unsinn. Für Kampf und Beute muss der Host Autorität bekommen (unten).
- Nur IPv4; nur XP-taugliche Winsock-Funktionen, Namen über `gethostbyname` (unter Linux `getaddrinfo`).
- Spielsuche ersetzt das Untermenü des Originals; Wörter sind eigene.
- Bis zu 16 Spieler einstellbar (wie das Original), Vorgabe 4.
- Der Hintergrundmodus bindet an 127.0.0.1 (Tests ohne Firewall-Abfrage, nichts nach außen).

## Vermutet

- Höhe der Namen über dem Kopf (92 Modelleinheiten) nach dem Bild geschätzt.
- Das Lochstanzen hilft bei gängigen Heimroutern; an echten Routern ist es nicht geprüft (nur 127.0.0.1).

## Offen

Gemeinsame Kreaturen, Tötungen, Angriffe auf Spieler, Beute, Erfahrung in der Gruppe, Sektoren um jeden Helden und die Wirkungen der Kampfkünste stehen (oben, belegt in den Tests mit zwei Sitzungen in einem Prozess; im laufenden `sacred.exe` noch nicht gesehen). Es fehlt:

- **Quest- und Todesfunktionen** laufen nur beim Host (Abschnitt "Was nur beim Host läuft"): Ereignisse an die betroffenen Spieler schicken, Filme und Musik.
- **Der Held des Spielers lebt bei ihm**, der Host glaubt seinen Werten innerhalb von Grenzen (Abschnitt "Was der Host dem Spieler glaubt"); ein Host, der Inventar und Erfahrung führt, wäre fälschungssicher.
- **Beute:** Truhen und Skriptgegenstände je Rechner, Gegenstände, die der Spieler fallen lässt, sieht der Host nicht; die Lage der Gegenstände geht ungedreht über die Leitung.
- **Gefolge** (Begleiter, Reittiere) und Kreaturen, die dem Spieler gehören, sind je Rechner eigen.

Ziel für den Rest (der erste Teil ist mit den Abschnitten oben erreicht, der Rest bleibt):

- **Skripte:** Filme, Musik und Questereignisse des Hosts an die betroffenen Spieler schicken. Das Original hat für den Mehrspieler eigene Skriptbäume (`bin/NetScript`, 48 Startpunkte in `MultiStart.bin`); diese Stufe nimmt den Baum der Host-Klasse.
- **Held beim Host:** Lebenspunkte, Inventar und Erfahrung der Helden beim Host führen oder signiert speichern, dann ist nichts mehr zu fälschen (heute Grenzen und Takt, siehe oben).
- **Mehrspielerbonus** der Erfahrung (in `fight.md` genannt, ohne Wert) und die Frage, ob Gruppen im Original Teams mit Namen sind (hier: alle Spieler einer Sitzung).
- **Mehr Bandbreite:** mehrere Nachrichten je Datagramm, Lagen als Ganzzahlen (Zelle plus Bruchteil), Kompression; Sichtbarkeitsbereiche.
- **Sicherheit:** Cookie beim Master gegen gefälschte Absender, Passwort für private Sitzungen, Bann je Adresse, IPv6.
- **Spielstände:** wessen Held in die Sitzung geht (eigener Spielstand des Spielers, Meilenstein 13), Speichern beim Verlassen.
- Gesperrte Sitzungen (voll, laufend), LAN-Suche per Broadcast ohne Master, Anzeige im Launcher.

## Integration

Geänderte bestehende Dateien (nur erweitert, keine Schnittstelle gebrochen; alle Tests bestehen):

- `CMakeLists.txt`: `add_subdirectory(master_server)`.
- `engine/CMakeLists.txt`: `ws2_32` an `sacred_engine` (Winsock 2, auf jedem XP vorhanden).
- `tools/build.ps1`: eine Zeile, `re-sacredgold-master.exe` in die Kopierliste nach `.local/bin` (Paket launcher arbeitet parallel an derselben Datei; nur diese Liste ist berührt).
- `engine/platform/window.h/.cpp`: `take_typed()` (WM_CHAR nach UTF-8).
- `engine/ui/ui.h`: `UiInput::typed`, `UiInput::key_backspace`.
- `engine/ui/settings.h/.cpp`: Schlüssel `master_server`, `player_name`, `net_port` (in `operator==` und in der geschriebenen Datei mit Kommentar).
- `engine/ui/frontend.h/.cpp`: `SessionRow`, `MultiplayerChoice`, `FrontendEvent::multiplayer`, `Kind::RefreshSessions`; `Screen::Multiplayer` ist jetzt die Spielsuche (das Untermenü mit den drei gesperrten Einträgen entfällt, `menu_entries(Screen::Multiplayer)` ist leer); Heldenwahl im Mehrspieler (Name, keine Schwierigkeit, Zurück in die Spielsuche). Die Bildschirme selbst liegen in der neuen Datei `engine/ui/net_screens.cpp`.
- `engine/flow/script.h/.cpp`: Befehle `type`, `say`, Ziele der Spielsuche.
- `engine/game/session.h/.cpp`: `HeroChoice::world_class` (Skriptbaum einer anderen Klasse; Vorgabe 0 wie bisher).
- `app/game_shell.h/.cpp`: `NetPlay` eingebunden (Spielsuche füllen, Beitritt abwarten, `-host`, `-join`, Lagen, Figuren, Namen, Chat, Testskript-Ziele); `-class` gilt weiter, wenn weder `-host` noch `-join` gesetzt ist.
- `progress/features.txt`: Bereich "Multiplayer" mit sieben Funktionen statt "Extras | Multiplayer | -"; `docs/progress.md`, `docs/progress.svg`, `progress/verlauf.csv` und der Statusblock im README neu gemessen.
- `README.md`: Abschnitt "Multiplayer", Bilder, Aufbau.

Erweiterungen für Kämpfe, Beute und Erfahrung der Spieler (#3715, alle additiv): `Combat` (`RemoteHero`, `HeroHit`, `ArtEffect` und ihre Haken, `hero_takes_damage` aus `creature_land_hit` herausgelöst, kleine Stellen in `update` und `update_creature`; Rest in `combat_remote.cpp`), `HeroArts::apply_remote_effect` und drei Meldestellen in `arts.cpp` (Rückstoß, Verwirrung, Bekehrung), `SectorRunner::set_extra_centers` und `is_active`, `CreatureBrain::set_extra_awake`, `Interaction` (`GroundItem::remote`, Ort im Eintrag, Anspruchs-Haken; Rest in `interaction_remote.cpp`), `engine/rules/party.*`, `kEngineNetVersion` 3, `NetPlay::world_frame` bekommt die `Interaction`.

Neue Dateien: `engine/net/*`, `engine/ui/net_screens.cpp`, `engine/scene/player_figures.*`, `app/net_play.*`, `master_server/*`, `tests/test_net.cpp`, `tests/test_net_ui.cpp`, diese Datei, drei Bilder `docs/images/multiplayer-*.jpg`. Keine Fremdbibliothek, keine Windows-API über XP SP3 hinaus.

Für den Integrations-Agenten:

- `docs/xp-build.md`, Tabelle "Aufbau": Zeile `engine/net/` (UDP, Protokoll, Host und Spieler, Master-Logik, Spielsuche, `docs/module-net.md`) und `master_server/` (`re-sacredgold-master`, auch unter Linux); bei `app/` die Optionen `-host`, `-join`, `-master`; Testliste um `test_net`, `test_net_ui`. Stand Meilenstein 17: erste Stufe (zwei Engines laufen zusammen, Spielsuche, Chat), Kampf und Beute offen.
- `docs/module-ui.md`: "Gesperrt: die drei Mehrspielereinträge" gilt nicht mehr (Spielsuche).
- Paket launcher: den Schlüssel `master_server` in `sacred.ini` als Eingabefeld anbieten (Vorgabe leer = "noch festzulegen"), dazu `player_name` und `net_port`; `re-sacredgold-master.exe` muss nicht ins Spielpaket.
