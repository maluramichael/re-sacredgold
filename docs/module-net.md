# Paket net: Mehrspieler, Master-Server und Spielsuche (Meilenstein 17, erste Stufe)

Stand 05.12.2026. Zwei oder mehr Engines spielen zusammen: einer erstellt eine Sitzung und ist Host, die anderen finden sie in der Spielsuche (Liste vom Master-Server) oder verbinden sich direkt mit IP und Port. Alle starten am Startpunkt des Host-Feldzugs, sehen die anderen Helden als animierte Modelle mit Namen darüber, die Lagen werden übertragen und geglättet, und es gibt einen Chat. Feindliche Kreaturen, Kämpfe, Beute und Erfahrung gehören dem Host und gelten für alle (Abschnitte "Gemeinsame Kreaturen" bis "Was der Host dem Spieler glaubt"); friedliche Figuren, Dialoge und Quests erzeugt jede Engine selbst aus den Skripten.

Kein Ziel ist die Verträglichkeit mit dem Original (`tincat2.dll`, Lobby und Protokoll von Ascaron): das Protokoll gilt nur zwischen Engines von re-sacredgold.

"Belegt" heißt: in einem Test oder Lauf nachgeprüft (Fall in Klammern). "Übernommen" heißt: aus einer Quelle gelesen, nicht selbst geprüft. "Eigene Festlegung" heißt: hier entschieden, ohne Vorbild im Original.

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
| `engine/net/browser.h/.cpp` | `SessionBrowser`: Liste vom Master holen, Ping zu jedem Host |
| `master_server/` | `re-sacredgold-master`: `main.cpp` (Schleife um einen Socket), `CMakeLists.txt` (im Projekt und allein unter Linux), `Makefile` |
| `engine/ui/net_screens.cpp` | Spielsuche im Frontend: Liste, Sitzung erstellen, Direkt verbinden |
| `engine/scene/player_figures.h/.cpp` | `PlayerFigures`: fremde Helden als Modelle in der Welt, Kopfpunkt für Namen |
| `app/net_play.h/.cpp` | `NetPlay`: verbindet das Netz mit der Sitzung von `sacred.exe` (Sockets, Spielsuche, Beitritt, Lagen, Figuren, Namen, Chat) |
| `tests/test_net.cpp`, `tests/test_net_ui.cpp` | 9 Fälle, siehe unten |

`engine/net` hat keinen Windows-Header außer in `udp_socket.cpp` und hängt von keinem anderen Modul ab; der Master-Server baut deshalb nur aus `engine/net/{wire,protocol,udp_socket,master}.cpp` und `master_server/main.cpp`.

## Protokoll

Zwei Protokolle teilen sich einen UDP-Port, unterschieden an den ersten vier Bytes: `RSGN` (Spiel) und `RSGM` (Master). Alle Zahlen little-endian, Datagramme höchstens 1.200 Byte, nur IPv4. Version 1 (`kProtocolVersion`); Pakete anderer Version werden verworfen. Dazu `kEngineNetVersion` (3): Stand der Spielregeln im Netz, muss bei Host und Spieler gleich sein.

### Spiel (`RSGN`)

Kopf, 16 Byte:

| Stelle | Feld |
|---|---|
| +0 | `"RSGN"` |
| +4 | u16 Version |
| +6 | u8 Typ |
| +7 | u8 Marken (Bit 0: zuverlässig) |
| +8 | u32 Sitzung (vom Host zufällig, 0 vor Welcome und bei Pings der Spielsuche) |
| +12 | u16 Nummer (zuverlässig: laufende Nummer der zuverlässigen Nachricht, sonst laufende Nummer der unzuverlässigen) |
| +14 | u16 Bestätigung: höchste lückenlos empfangene zuverlässige Nummer der Gegenseite |

| Typ | Name | Richtung | Art | Rumpf |
|---|---|---|---|---|
| 1 | Hello | Spieler → Host | wiederholt alle 0,25 s bis Antwort | u32 Nonce, u32 Engine-Stand, u32 Mod-Prüfsumme, u32 Wiederverbindungsschlüssel (0 beim ersten Mal), u8 Klasse, Text Name (24) |
| 2 | Welcome | Host → Spieler | auf jedes Hello | u32 Nonce, u8 Spielernummer, u32 Wiederverbindungsschlüssel, Sitzung: Text Name (32), u8 max. Spieler, u8 Feldzug, u8 Schwierigkeit, u8 Klasse des Hosts |
| 3 | Refuse | Host → Spieler | auf Hello | u32 Nonce, u8 Grund (1 voll, 2 Engine-Stand, 3 Mods, 4 geschlossen, 5 abgewiesen) |
| 4 | Ack | beide | unzuverlässig, leer | nur Bestätigung im Kopf |
| 5 | Ping | beide | unzuverlässig, jede Sekunde | u32 Uhr des Absenders in ms; ohne Sitzung beantwortet der Host jeden Ping (Spielsuche) |
| 6 | Pong | beide | unzuverlässig | u32 Uhr aus dem Ping |
| 7 | Disconnect | beide | dreimal | u8 Grund (1 verlassen, 2 Zeitüberschreitung, 3 entfernt, 4 Host beendet) |
| 8 | Punch | Host → Spieler | dreimal nach Introduce | leer, wird verworfen (öffnet die NAT-Zuordnung) |
| 16 | PlayerJoined | Host → Spieler | zuverlässig | u8 Nummer, u8 Klasse, Text Name |
| 17 | PlayerLeft | Host → Spieler | zuverlässig | u8 Nummer, u8 Grund |
| 18 | PlayerStates | Host → Spieler | unzuverlässig, 20 je Sekunde | u32 Uhr des Hosts in ms, u8 Anzahl, je Held: u8 Nummer, f32 x, f32 y, i8 Ebene, u8 Gangart, u16 Richtung |
| 19 | OwnState | Spieler → Host | unzuverlässig, 20 je Sekunde | u32 Uhr des Spielers in ms, ein Held wie oben |
| 20 | Chat | beide | zuverlässig | u8 Spielernummer (der Host setzt sie beim Weiterreichen), Text (120) |

Lagen in Welteinheiten (`game/coords.h`), Gangart wie `game::Gait` (0 Stehen, 2 Laufen), Richtung als Winkel 0 bis 65.535 für 0 bis 360 Grad im Raster. Belegt (`net_protocol`): die Lagen zweier Helden passen in 47 Byte.

### Zuverlässigkeit (eigene Festlegung)

- Jede zuverlässige Nachricht bleibt im Sendepuffer, bis eine Bestätigung im Kopf eines beliebigen Pakets der Gegenseite sie abdeckt (kumulativ). Neusenden nach 1,5 x Laufzeit + 30 ms, zwischen 0,1 und 1 s, nach dem vierten Versuch doppelt so lange.
- Der Empfänger liefert genau einmal und in Reihenfolge, puffert bis 256 Nummern voraus, verwirft Doppeltes und bestätigt dann erneut.
- Unzuverlässiges trägt eine eigene laufende Nummer; Älteres als das Neueste wird verworfen (Lagen springen nie zurück).
- Laufzeit aus Bestätigungen einmal gesendeter Nachrichten und aus Ping/Pong; nach oben langsam geglättet (1/8), nach unten schnell (1/2), damit ein langes Bild beim Laden die Anzeige nicht lange verfälscht.
- Belegt (`net_reliability`): über eine Verbindung im Speicher mit 30 % Verlust, 5 % Verdopplung und 20 bis 50 ms Laufzeit (vertauscht die Reihenfolge) kommen 300 zuverlässige Nachrichten je Richtung in 1,4 s genau einmal und in Reihenfolge an (2.640 Pakete, 791 verloren, 958 neu gesendet, 556 doppelt, 291 vorausgeeilt); unzuverlässige Lagen kommen 20 von 29 an, keine rückwärts.

### Zeitüberschreitung, Trennen, Wiederverbinden

- 10 s ohne Paket: die Verbindung gilt als verloren (`net_reliability`: zwischen 9,5 und 11 s).
- Der Host meldet den Spieler allen als gegangen und hält seine Nummer 60 s frei. Der Spieler versucht 30 s lang mit neuem Hello und dem Wiederverbindungsschlüssel aus Welcome wieder hineinzukommen und bekommt dieselbe Nummer (`net_host_client_memory`). Kommt ein Hello mit bekanntem Schlüssel von einer neuen Adresse (NAT hat umgeschaltet), ersetzt es die alte Verbindung.
- Disconnect beim Verlassen; beendet der Host, sind alle Spieler sofort getrennt und spielen allein weiter.
- Host nicht erreichbar: nach 10 s ein Fehler mit Meldung, zurück in die Spielsuche.

### Glättung (eigene Festlegung)

`StateBuffer` zeigt die Lage von "jetzt minus 100 ms" in der Uhr des Absenders, linear zwischen den beiden umgebenden Proben. Die Uhr des Absenders wird über den kleinsten beobachteten Abstand zwischen Empfangszeit und Absenderzeit an die eigene gebunden (die schnellste Probe hatte die kürzeste Laufzeit); wächst die Laufzeit, folgt der Abstand um 2 ms je Probe. Keine Vorausschätzung (lieber kurz stehen als zurückspringen); Sprünge über 800 Einheiten oder ein Ebenenwechsel werden nicht durchlaufen (Teleport, Treppe). Belegt (`net_interpolation`): bei 50-ms-Proben mit 40 bis 90 ms schwankender Laufzeit läuft die Lage ohne Rücksprung auf der wahren Bahn.

### Master (`RSGM`)

Kopf, 12 Byte: `"RSGM"`, u16 Version, u8 Typ, u8 0, u32 Anfragenummer (kommt in der Antwort zurück).

| Typ | Name | Richtung | Rumpf |
|---|---|---|---|
| 1 | Register | Host → Master, alle 10 s und bei geänderter Spielerzahl | u64 Schlüssel (zufällig je Sitzung), u8 Spieler, u8 max., u8 Feldzug, u8 Schwierigkeit, u8 Klasse des Hosts, u8 0, u32 Engine-Stand, u32 Mod-Prüfsumme, Text Name (32) |
| 2 | Registered | Master → Host | u32 Kennung, u16 Takt in s, u32 IP und u16 Port des Hosts, wie der Master sie sieht |
| 3 | Unregister | Host → Master | u64 Schlüssel |
| 4 | List | Spieler → Master | u16 Seite, aufgefüllt auf 128 Byte |
| 5 | Listing | Master → Spieler | u16 Seite, u16 Seiten, u16 Sitzungen, u8 Anzahl (höchstens 8), je Sitzung: u32 Kennung, u32 IP, u16 Port, u8 Spieler, u8 max., u8 Feldzug, u8 Schwierigkeit, u8 Klasse, u8 0, u32 Engine-Stand, u32 Mod-Prüfsumme, u16 Alter in s, Text Name |
| 6 | Join | Spieler → Master | u32 Kennung (aufgefüllt auf 32 Byte) |
| 7 | JoinInfo | Master → Spieler | u32 Kennung, u32 IP, u16 Port des Hosts (0: unbekannt) |
| 8 | Introduce | Master → Host | u32 Kennung, u32 IP, u16 Port des Spielers |
| 9 | Refused | Master → Absender | u8 Grund (1 Rate, 2 voll, 3 zu viele je Adresse, 4 Version, 5 fehlerhaft) |

Der Host meldet sich über seinen Spielsocket an: der Master sieht so den Port, auf dem der Host Spieler annimmt, hinter NAT den öffentlichen. Die Spielsuche fragt über den Socket, mit dem der Spieler danach beitritt, und pingt jeden Host direkt (Ping ohne Sitzung, gleich große Antwort).

**Lochstanzen:** Tritt ein Spieler aus der Liste bei, schickt er Join an den Master (jede Sekunde, solange er verbindet) und zugleich Hello an den Host. Der Master schickt dem Host Introduce mit der Adresse des Spielers, der Host antwortet mit drei Punch-Paketen; damit öffnet sich seine NAT-Zuordnung, und das nächste Hello kommt durch. Das hilft bei den üblichen Heimroutern (Zuordnung je Ziel, aber gleicher äußerer Port); hinter symmetrischem NAT (Mobilfunk, manche Firmennetze) bleibt nur die Portfreigabe. Belegt (`net_loopback`): der Beitritt aus der Liste geht über den Master (Join gezählt), die Punch-Pakete verwirft der Spieler.

**Ohne Master oder wenn das Lochstanzen nicht reicht:** Wer hostet, gibt UDP-Port 26180 (sacred.ini `net_port`, Option `-port`) im Router an seinen Rechner weiter und erlaubt `sacred.exe` in der Windows-Firewall; die anderen wählen "Direkt verbinden" mit `IP:26180`. Im LAN genügt die lokale Adresse.

## Master-Server `re-sacredgold-master`

### Betrieb

```
re-sacredgold-master [-bind <ip>] [-port <n>] [-expiry <s>] [-max-sessions <n>] [-max-per-address <n>]
                     [-rate <je s>] [-burst <n>] [-status <s>] [-quit <s>] [-log-addresses]
```

| Wert | Vorgabe |
|---|---|
| Schnittstelle | alle (`0.0.0.0`); für Tests `-bind 127.0.0.1` |
| Port | UDP 26181 (Spiel: UDP 26180) |
| Ablauf | 30 s ohne Lebenszeichen (Hosts frischen alle 10 s auf; der Master nennt den Takt in Registered) |
| Grenzen | 512 Sitzungen, 4 je IPv4-Adresse, 10 Anfragen je Sekunde und Adresse (30 auf einmal) |
| Protokoll | eine Zeile je Ereignis und alle 60 s ein Stand auf stdout; Adressen nur mit `-log-addresses`, sonst mit unkenntlich gemachtem letztem Teil |

Der Server hält keinen Zustand auf der Platte; nach einem Neustart melden sich die Hosts mit dem nächsten Lebenszeichen wieder an. Beenden mit Strg+C oder SIGTERM.

### Bauen

- Windows: mit dem Projekt (`pwsh -File tools/build.ps1`), liegt dann als `.local/bin/re-sacredgold-master.exe` neben `sacred.exe`; XP-tauglich (Subsystem 5.01, statische Runtime, Importe nur `WS2_32.dll` und `KERNEL32.dll`, Winsock-Funktionen per Ordinal: socket, bind, sendto, recvfrom, select, ioctlsocket, getsockname, gethostbyname, WSAStartup, WSACleanup, WSAGetLastError, htons/htonl/ntohs/ntohl; belegt mit `dumpbin /imports`).
- Linux, mit CMake: `cmake -S master_server -B build-master -DCMAKE_BUILD_TYPE=Release && cmake --build build-master`
- Linux, ohne CMake: `make -C master_server`

Belegt (05.12.2026, WSL Ubuntu 24.04, g++ 13.3): beide Wege bauen mit `-Wall -Wextra -Werror` ohne Warnung; der Linux-Server hörte auf 127.0.0.1, nahm ein Register an und lieferte die Liste mit der Sitzung (Probe mit einem kleinen Python-Skript).

Ausgerollt als Test-Master (05.12.2026): Docker auf malura.de (der Aufbau mit statischem Binary und Gesundheitsprüfung steht unten unter "Als Container"), `master_server/Dockerfile` und eine eigene `compose.yaml` (inzwischen entfernt, siehe "Als Container"; Baukontext Wurzel des Repos, Debian bookworm, läuft als Benutzer 65534, nur UDP 26181 offen, Protokoll auf 3 x 1 MB begrenzt). Aufspielen: `master_server/` und `engine/net/` nach `/opt/re-sacredgold-master` kopieren, dort `docker compose -f master_server/compose.yaml up -d --build`. Belegt von außen mit `tools/master-probe.py games.devnetik.de:26181 --register`: Liste leer, Anmeldung bekommt Kennung 1 und Takt 10 s, Liste zeigt 1 Sitzung, nach der Abmeldung 0; das Protokoll des Containers zeigt Anmeldung und Abmeldung mit unkenntlich gemachter Adresse. Ein echtes Spiel im Hintergrundmodus meldet sich nicht an, weil es dort nur an 127.0.0.1 bindet (`-bind` nötig). Seit dem 09.12.2026 läuft der Master als Container auf dem Game-Master-Server (Abschnitt "Als Container"), die Vorgabe im Spiel ist `games.devnetik.de:26181`; der DNS-Eintrag fehlt noch (Stand 09.12.2026), bis dahin hilft die Angabe der Adresse in `master_server`.

### Als Container

Der Server vermittelt nur: Hosts melden Sitzungen an und frischen sie auf, Spieler holen die Liste, beim Beitritt nennt der Master dem Host die öffentliche Adresse des Spielers (Lochstanzen, `Introduce`). Das Spiel selbst läuft immer direkt zwischen den Spielern per IP, nie über den Server: kein Relay, kein Tunnel. Der Master liest nur `RSGM`-Pakete (`engine/net/master.cpp`, `read_master_header`), alles andere zählt als kaputt und wird verworfen; er hat keinen Weg, Spielpakete weiterzugeben. Er hält keinen Zustand auf der Platte, das Container-Dateisystem ist schreibgeschützt.

`master_server/Dockerfile` (Baukontext Wurzel des Repos, `.dockerignore` lässt nur `master_server/` und `engine/net/` hinein):

- Baustufe `alpine:3.21` mit `g++` und `make`, Link vollständig statisch (`-static`, musl, `-Os`, `--gc-sections`, gestrippt); ein Probelauf `-help` bricht den Bau ab, wenn die Datei nicht läuft.
- Laufstufe: nur diese eine Datei, Benutzer 65534, `EXPOSE 26181/udp`. Die Laufstufe ist `ARG BASE=game-master-base:1` (Vertrag aus dem Playbook, Abschnitt 40: `FROM scratch` mit Benutzer 65534, 59 Byte). Das Image baut der Game-Master-Server selbst aus den Quellen (`/srv/game-master/build.sh`, per Push auf `master` über den Hook oder `deploy.sh`); Dienst, Port und Grenzen stehen in dessen `compose.yaml`, das Spiel-Repo liefert nur das Dockerfile (`master_server/`, `engine/net/`).
- Größe (Docker 29 in WSL, belegt 09.12.2026): vorher (`debian:bookworm-slim`, dynamisch gelinkt) 114 MB auf der Platte, 28 MB komprimiert; jetzt 337 kB auf der Platte, 110 kB komprimiert (eine Datei von etwa 340 kB).

**Einstellung per Umgebung** (alles optional; Optionen der Kommandozeile gehen vor; ein ungültiger Wert beendet den Start mit Meldung):

| Variable | Option | Vorgabe im Image |
|---|---|---|
| `SACRED_MASTER_PORT` | `-port` | 26181 |
| `SACRED_MASTER_BIND` | `-bind` | alle Schnittstellen |
| `SACRED_MASTER_EXPIRY` | `-expiry` | 30 (s) |
| `SACRED_MASTER_MAX_SESSIONS` | `-max-sessions` | 512 |
| `SACRED_MASTER_MAX_PER_ADDRESS` | `-max-per-address` | 4 |
| `SACRED_MASTER_RATE`, `SACRED_MASTER_BURST` | `-rate`, `-burst` | 10 je s, 30 auf einmal |
| `SACRED_MASTER_STATUS` | `-status` | 300 (s, Standzeile) |
| `SACRED_MASTER_LOG_ADDRESSES` | `-log-addresses` | 0 (Adressen unkenntlich) |

**Lobby-Kern (#3812):** Registry, Sitzungstabelle, Eimer je Adresse, Höchstzahlen, Serverschleife, Optionen, Umgebung, `-health` und `-help` liegen im gemeinsamen Kern `common/` (`re/lobby.h`, `re/lobby_server.h`, `src/lobby_server.cpp`, Playbook-Abschnitt 40). Dieses Spiel liefert nur sein Protokoll: `MasterProtocol` in `engine/net/master.{h,cpp}` (Pakete unverändert, Protokoll- und Netzversion unverändert). `MasterRegistry`, `MasterConfig`, `MasterStats`, `MasterSession` und `RateLimiter` sind Aliase auf den Kern, `master_server/main.cpp` ruft `re::lobby::serve<MasterProtocol>`; Optionen und Umgebungsvariablen (Präfix `SACRED_MASTER`) sind dieselben wie vorher. Das Image enthält dafür `common/` im Baukontext (`.dockerignore`, Dockerfile), auf dem Server muss `common` in `CONTEXT_PATHS` von `games/re-sacredgold/game.env` stehen.

**HTTP-Port (#3821):** Mit `-http <[ip:]port>` oder `SACRED_MASTER_HTTP` antwortet der Master zusätzlich auf `GET /health` (Zustand, Programm, Version `net-<Netzversion>`, Zahl der Sitzungen, Laufzeit), `GET /metrics` (Prometheus, `gm_lobby_*`) und `GET /hosts` (je Host Name, Kampagne, Schwierigkeit, Spieler und Höchstzahl, nie Adressen; `MasterProtocol::describe`, Test `net_master_describe`). Standard aus. Der Port wird nicht veröffentlicht, im Compose-Netz des Game-Master-Servers liest ihn dessen Abruf. Die Gesundheitsprüfung des Containers bleibt `-health` über UDP. Die Statuszeile ändert sich nicht.

**Gesundheitsprüfung:** das Image hat keine Shell und kein `curl`, deshalb prüft sich der Master selbst: `re-sacredgold-master -health` schickt eine Listenanfrage (Seite 0) an 127.0.0.1 und beendet sich mit 0, wenn das passende `Listing` binnen 2 s kommt, sonst mit 1. Eingetragen als `HEALTHCHECK` (alle 30 s). **Protokoll:** eine Zeile je Ereignis auf stdout (`docker logs`), in der `compose.yaml` des Servers auf 3 x 1 MB begrenzt.

**Aufspielen auf dem Server** (Game-Master-Server, keine Zugangsdaten im Repo): Der Server baut das Image selbst, es gibt keine Registry. Ein Push auf `master` schickt per Hook die Pfade `master_server/` und `engine/net/` an den Server, `/srv/game-master/build.sh re-sacredgold` baut Basis und Image, startet den Dienst `re-sacredgold-master` aus der gemeinsamen `compose.yaml` (`read_only`, `cap_drop: [ALL]`, `no-new-privileges`, 64 MB, 0,25 CPU, 32 Prozesse, UDP 26181) und wartet auf "healthy". Abweichungen von den Vorgaben stehen als Umgebungsvariablen in einer unversionierten `.env` neben der `compose.yaml` des Servers. Von außen prüfen:

```
uv run --no-project python -I tools/master-probe.py games.devnetik.de:26181 --register
```

**Belegt (09.12.2026, Docker 29 in WSL):** `docker compose up -d --build` baut und startet das Image, der Zustand wird nach wenigen Sekunden `healthy`; `tools/master-probe.py 127.0.0.1:<Port> --register` über den veröffentlichten Port: Liste leer, Anmeldung bekommt Kennung 1 und Takt 10 s, Liste zeigt 1 Sitzung, nach der Abmeldung 0; das Protokoll zeigt Anmeldung und Abmeldung mit unkenntlich gemachter Adresse; `docker stop` beendet den Master sauber (SIGTERM, "beendet"); `SACRED_MASTER_STATUS=5` ändert die Taktung der Standzeile, `SACRED_MASTER_PORT=abc` bricht mit Meldung ab. Offen: das gemeinsame Basisimage, ein eigener DNS-Name für den neuen Server und ein Lauf auf dem echten Server.

### Dienst unter systemd

Beispiel für einen Dienst unter systemd (nicht ausgerollt):

```
[Unit]
Description=re-sacredgold master server
After=network-online.target

[Service]
ExecStart=/opt/re-sacredgold/re-sacredgold-master -port 26181
DynamicUser=yes
Restart=on-failure
NoNewPrivileges=yes

[Install]
WantedBy=multi-user.target
```

Auf dem Server nur UDP 26181 eingehend öffnen.

### Sicherheit

- Datagramme über 1.200 Byte, mit falscher Kennung, falscher Version oder kaputtem Inhalt werden verworfen (`net_master_logic`). Auf eine andere Version antwortet der Master mit einem 13 Byte kleinen Refused.
- Rate-Limit je IPv4-Adresse mit Eimer-Verfahren (10 je Sekunde, 30 auf einmal); darüber still verworfen, also keine Antwort an womöglich gefälschte Absender (belegt: 10 von 40 Anfragen auf einmal, nach 1 s wieder 5). Die Tabelle der Adressen ist auf 16.384 begrenzt, volle Eimer werden vergessen.
- Verstärkung: List muss 128 Byte groß sein, eine volle Antwortseite hat 491 Byte (unter dem Vierfachen); Join ist auf 32 Byte aufgefüllt, JoinInfo hat 22 Byte. Pings an den Host werden gleich groß beantwortet.
- Höchstens 512 Sitzungen und 4 je Adresse; Namen ohne Steuerzeichen und kaputtes UTF-8, auf 32 Byte gekürzt.
- Eine Sitzung ändern oder abmelden kann nur, wer ihren 64-Bit-Schlüssel kennt und von derselben IP kommt.
- Offen: Schutz vor gefälschten Register-Absendern ohne Rückfrage (ein Cookie wie bei SacredBild wäre der nächste Schritt), IPv6.

### Wo der Master-Server laufen könnte (Empfehlung, nicht ausgerollt)

Er braucht kaum etwas: ein Prozess, ein UDP-Port, wenige MB Speicher, Verkehr im Bereich weniger kB je Sitzung und Minute. Empfehlung: ein kleiner vorhandener Linux-Server mit fester öffentlicher IPv4-Adresse und eigenem DNS-Namen (etwa `master.<eigene Domain>`), als systemd-Dienst wie oben, nur UDP 26181 offen. Ein Rechner im Heimnetz hinter NAT oder ohne feste Adresse eignet sich nicht, weil alle Engines ihn über den Namen in `sacred.ini` erreichen müssen. Der Name gehört dann als Vorgabe in den Launcher und in die Doku; bis dahin bleibt `master_server` leer.

## Einstellungen

`sacred.ini` (neben der Exe, `ui/settings.h`), alle optional:

| Schlüssel | Vorgabe | Bedeutung |
|---|---|---|
| `master_server` | `games.devnetik.de:26181` (Test-Master) | Master-Server der Spielsuche als `host:port` (ohne Port 26181). Leer: die Spielsuche zeigt "Master-Server: noch nicht festgelegt", es gibt nur "Direkt verbinden" und "Sitzung erstellen" (die Sitzung läuft dann ohne Eintrag in einer Liste). |
| `player_name` | leer | Name im Mehrspieler (leer: "Held"); die Spielsuche zeigt und ändert ihn |
| `net_port` | 26180 | UDP-Port, auf dem ein Host Spieler annimmt |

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
- Fremde Helden: Modell der Klasse aus `ActorModels`, Laufen bei Gangart 2 oder mehr als 40 Einheiten je Sekunde zwischen zwei Proben, Standhöhe ihrer Zelle auf ihrer Ebene, Richtung aus dem Winkel, in Liste 3 ihrer Zelle wie Kreaturen; im Stockwerk eines Gebäudes nur, wenn der eigene Held die Ebene sieht.
- Namen über allen Helden (auch dem eigenen), die letzte Chatzeile 7 s über dem Kopf des Sprechers, unten links der Verlauf (20 s, mit Meldungen der Engine), oben links der Zustand (Sitzung, Spieler, Ping).
- Chat: Enter öffnet die Eingabe ("Sagen:"), Enter sendet, Esc schließt; solange sie offen ist, gehören Tasten ihr (Esc öffnet dann nicht das Esc-Menü). Der Host reicht Chat weiter und begrenzt ihn auf eine Zeile je Sekunde (fünf auf einmal).
- Feindliche Kreaturen gehören dem Host (nächster Abschnitt), die Beute der Kämpfe liegt für alle da. Friedliche Figuren, Skriptgegenstände, Dialoge und Quests erzeugt jede Engine weiter selbst.

## Gemeinsame Kreaturen (eigene Festlegung)

`engine/coop/net_world.h/.cpp` (`HostWorld`, `ClientWorld`), `engine/game/combat_remote.cpp`. Die Netzschicht reicht dafür nur Bytes durch (Typ 32 `App`, `NetHost::send_app`, `NetClient::send_app`); `kEngineNetVersion` ist 3 (seit Kreaturen Spieler angreifen, Beute geteilt wird und der Host Schläge, Wirkungen und Ansprüche prüft).

| Erstes Byte | Richtung | Art | Inhalt |
|---|---|---|---|
| 1 Reset | Host → Spieler | zuverlässig | alle Abbilder und Beute des Hosts weg, der ganze Stand folgt |
| 2 Spawn | Host → Spieler | zuverlässig | je Kreatur: Kennung beim Host, Typ, Ausrüstung, Name |
| 3 Remove | Host → Spieler | zuverlässig | Kennungen |
| 4 States | Host → Spieler | unzuverlässig, 10 je Sekunde | je Kreatur: Lage, Gang, Kampfphase, Stufe, Leben, Zeiten, Todesbewegung |
| 5 Hit | Host → Spieler | zuverlässig | eine Kreatur hat seinen Helden getroffen: Kennung der Kreatur, Schaden, Stufe, Waffenklasse, Tonprofil |
| 6 Experience | Host → Spieler | zuverlässig | sein Anteil der Erfahrung einer Tötung, Kennung der Kreatur |
| 7 LootSpawn | Host → Spieler | zuverlässig, 5 je Sekunde nach Änderung | je Gegenstand: Kennung beim Host, Ort, Ebene, Typ, Menge, Werte (130 Byte) |
| 8 LootRemove | Host → Spieler | zuverlässig | Kennungen |
| 9 ClaimResult | Host → Spieler | zuverlässig | Antwort auf einen Anspruch: 0 weg, 1 gewährt (mit dem Gegenstand), 2 abgelehnt (liegt noch) |
| 16 Ready | Spieler → Host | unzuverlässig, 2 je Sekunde | Epoche, Ort des Helden |
| 17 Strike | Spieler → Host | zuverlässig | Kennung, Kampfwerte des Helden, Schlag (auch Kampfkünste und Zauber) |
| 18 Block | Spieler → Host | zuverlässig, bei Änderung und alle 3 s | Kampfwerte des Helden mit Verteidigung, Glück, Erfahrungsboni (unter 600 Byte, `net_world_block_wire_and_limits`) |
| 19 Vitals | Spieler → Host | unzuverlässig, 4 je Sekunde | Leben, höchstes Leben, gefallen |
| 20 Effect | Spieler → Host | zuverlässig | Wirkung einer Kampfkunst auf ein Abbild: Kennung, Art (1 Rückstoß, 2 Verwirrung, 3 Bekehrung), Maß, Richtung |
| 21 Pickup | Spieler → Host | zuverlässig | Anspruch auf einen liegenden Gegenstand |

- Der Host schickt die feindlichen Kreaturen bis 3.500 Einheiten um den Helden des Spielers (weg ab 4.200), in Stapeln bis 1.100 Byte.
- Der Spieler entfernt seine eigenen feindlichen Kreaturen (nicht das Gefolge) und führt Abbilder (`Creature::remote`), die weder KI noch Kampf-KI bewegen.
- Treffer, Schaden und Tod rechnet der Host mit den mitgeschickten Kampfwerten (`Combat::remote_strike`); er prüft sie vorher (Abschnitt "Was der Host dem Spieler glaubt"). Wer eine Kreatur schlägt, wird ihr Gegner (wie beim eigenen Helden), wenn der Host seine Kampfwerte kennt.
- Beim Tod bekommt der Host Beute (gewürfelt mit Stufe, Klasse und Glück des Schlägers) und Erfahrung, geteilt wie unten.
- Eine neue Epoche (Beitritt mitten im Spiel, Wiederverbinden, Spielstand geladen) bringt Reset und den ganzen Stand.
- Belegt (`net_world_shared_kill`, zwei Spielsitzungen in einem Prozess): Abbild mit gleicher Art am gleichen Ort, keine eigenen Feinde beim Spieler, ein schon Gefallener liegt auch beim Neuen, Angriff des Spielers tötet beim Host und bei ihm, Erfahrung, Entfernen.
- Ausprobieren allein: `pwsh -File tools/try.ps1 koop` (Host und Gast in zwei Fenstern, nur 127.0.0.1). In `sacred.exe` selbst noch nicht gelaufen, die neuen Teile (Angriffe auf Spieler, Beute, Sektoren) laufen bisher nur in den Tests mit zwei Sitzungen in einem Prozess.

## Kreaturen greifen Spieler an (eigene Festlegung)

`Combat::RemoteHero`, `combat_remote.cpp`. Der Host kennt den Helden jedes Spielers: Lage und Ebene aus den Lagen des Netzes (20 je Sekunde, sonst `Ready`), Kampfwerte aus `Block`, Leben und "gefallen" aus `Vitals`. Im Kampfzustand einer Kreatur steht als Gegner `kRemoteHeroBase + Spielernummer` (ab `0x80000000`, Kreaturen haben kleinere Kennungen).

- **Wecken und Wahl des Gegners:** beim Umsehen (alle 0,3 s) weckt ein Spieler eine feindliche Kreatur unter denselben Bedingungen wie der eigene Held (bis 800 Einheiten, laufend 400, Sichtlinie, Kampfwurf `creature_engages` mit der Stufe des Spielers; `Combat::wake_for_remote`). Wer mehrere Helden um sich hat, hält sich an den nächsten und wechselt erst, wenn ein anderer mehr als 150 Einheiten näher ist (`pick_player_target`, auf dem Takt der Welt, nicht mitten im Schlag; die 150 sind eigene Festlegung). Fällt der Gegner, lässt die Kreatur ab (`stand_down`). Wer eine Kreatur schlägt, wird ihr Gegner.
- **Wach:** `CreatureBrain::set_extra_awake` macht Kreaturen nah (1.500 x 1.000) bei einem Spieler wach, auch wenn der Held des Hosts weit weg steht.
- **Treffer:** die Kreatur schlägt zu den Zeitpunkten ihrer Bewegung zu wie gegen den Host-Helden (Reichweite 3 R, `strike_remote_hero`); der Host würfelt mit `rules::resolve_strike` gegen die Kampfwerte des Spielers und schickt Schaden, Stufe, Waffenklasse und Tonprofil (`Hit`). Das Leben des Spielers führt er nicht: der Spieler wendet den Treffer an (`Combat::apply_remote_hit`): Sprung (`spares_hero`) und Lichtschild (`turns_arrow`) wirken bei ihm, dann Niederschlag, Leben, Schadenszahl, Ton, Tod und Rückkehr wie bei einem Treffer des eigenen Kampfs (`hero_takes_damage`, aus `creature_land_hit` herausgelöst). Der Spieler sieht sein Leben sinken, ohne dass der Host es setzt.
- **Belegt** (`net_world_creature_attacks_guest`): der Spieler steht 1.340 Einheiten vom Host-Helden weg, nur er kann das Ziel sein; die Kreatur greift ihn an, sein Leben sinkt, der Held des Hosts bleibt unberührt, der Treffer kommt als Ereignis an, fällt der Spieler, lässt die Kreatur ab.
- **Grenzen:** Fertigkeiten, Runen und getragene Teile des Spielers kennt der Host nicht (sie gehen nicht in die Beute ein); Flucht bei wenig Leben gibt es nur vor dem Host-Helden; Kreaturen im Gefolge des Spielers sind weiter je Rechner eigen.

## Beute (eigene Festlegung)

`Interaction` (`interaction_remote.cpp`, `GroundItem::remote`), `HostWorld::send_loot`, `ClientWorld`. Der Host legt Beute wie bisher auf den Boden (`Interaction::drop_loot`). Alle Gegenstände, die kein Skript gelegt hat und die keine Questgegenstände sind, schickt er jedem Spieler in 3.500 Einheiten Umkreis (`LootSpawn`, weg ab 4.200 oder wenn jemand sie nimmt, `LootRemove`); beim Spieler liegen sie als Abbilder mit der Kennung des Hosts, ungedreht. Ein Klick auf ein Abbild geht wie ein Aufheben, aber als Anspruch an den Host (`Pickup`); er entscheidet:

- Wer zuerst kommt: nur wenn der Gegenstand noch liegt, dem Spieler bekannt ist und höchstens 400 Einheiten von seinem Helden entfernt liegt, gewährt der Host (`ClaimResult` 1, mit den Werten) und nimmt ihn vom Boden; sonst 0 (weg, nur wenn er beim Host wirklich nicht mehr liegt) oder 2 (liegt noch: zu weit weg, zu schnell geklickt; beim Spieler bleibt er liegen und ist wieder anklickbar).
- Gold und Gegenstände gehören dem, der sie aufhebt: sie gehen in dessen Ablage (Gold, Rucksack), nicht in die des Hosts. Hat der Spieler keinen Platz, bleibt der Gegenstand als eigener liegen.
- Endet die Sitzung oder beginnt eine neue Epoche, verschwinden die Abbilder der Beute des Hosts beim Spieler (sie gehören ihm erst nach dem Anspruch). Ein Spielstand des Spielers mitten in der Sitzung schreibt die Abbilder als eigene Gegenstände mit (nicht herausgefiltert): ein Spieler kann sich so Kopien machen, kann aber ohnehin sein Inventar ändern, weil sein Held bei ihm liegt (Abschnitt "Was der Host dem Spieler glaubt"). Ein Rest davon ist offen.
- Skriptgegenstände, Questgegenstände und Truhen bleiben je Rechner eigen (der Host legt sie, der Spieler sieht sie nicht; öffnet der Spieler eine eigene Truhe, liegt ihr Inhalt nur bei ihm).
- Belegt (`net_world_shared_loot`, `net_world_loot_from_guest_kill`): drei Gegenstände des Hosts liegen auch beim Spieler, Gold des Spielers geht in seine Ablage und fehlt dem Host, ein Schwert beim Host verschwindet beim Spieler, ein zu weit entfernter Anspruch wird abgelehnt; zwölf Tötungen durch den Spieler lassen Beute fallen, die bei beiden liegt.

## Erfahrung in der Gruppe

`Combat::share_experience`, `rules/party.h`. Jede Tötung rechnet der Host einmal (Stufe, Boni und Erfahrungsfaktor des Schlägers; beim Schlag eines Spielers aus dessen Kampfwerten) und teilt sie (OpenSacred `fight.md`: "In a party the kill is shared by Teambonus^min(n - 1, 3) and each member's (L + 9)² over their sum", Zeile zu `0x57D860`, übernommen):

- Mitglieder: der Schläger und jeder lebende Held bis 2.000 Einheiten von der Leiche (eigene Festlegung: alle Spieler einer Sitzung sind eine Gruppe).
- Topf = Erfahrung des Schlägers mal Teambonus^min(n - 1, 3), `Teambonus` aus Balance.bin `0x1118` (belegt: 1,33), Anteil je Mitglied `Topf (L + 9)² / Σ (L + 9)²`, abgeschnitten, mindestens 1 (eigene Festlegung). Ob der Teambonus den Topf vergrößert (so gebaut) oder verkleinert, steht in der Quelle nicht (Annahme).
- Der Host bekommt seinen Anteil sofort, jeder Spieler seinen als `Experience` (zuverlässig); der Spieler rechnet nichts mehr selbst (vorher bekam er die volle Erfahrung nach seiner Stufe).
- Belegt (`net_world_party_split`, `net_world_party_experience`): Topf und Anteile, gleiche Stufe gleicher Anteil (29 und 29 für einen Goblinkrieger), Schlag des Hosts gibt auch dem Spieler etwas, wer über 2.000 Einheiten weg steht, geht leer aus.

## Sektoren um jeden Helden

`SectorRunner::set_extra_centers`, `HostWorld::update_heroes`. Der Host betritt die 3 x 3 Sektoren um jeden Spieler zusätzlich zu denen um seinen Helden (ihre Init- und Enter-Funktionen laufen, Kreaturen und Objekte entstehen); ein Sektor gilt als verlassen, wenn er in keinem der Blöcke mehr liegt. Weil die Darstellung nur um die Kamera des Hosts lädt, lädt der Host die Sektoren um ferne Spieler selbst (höchstens drei je Bild, ein Zugriff je Bild hält sie als zuletzt benutzt). Die Region und ihre Enter-Funktion folgen weiter nur dem Helden des Hosts. Belegt (`net_world_far_player_sectors`, mit `sync_sectors` aus wie im Spiel): der Spieler steht drei Sektoren weit weg, der Host hat dort Sektoren betreten, geladen und Kreaturen erzeugt, der Spieler sieht 7 von 7 Feinden im Umkreis, geht er zurück, gelten sie als verlassen.

## Kampfkünste: Rückstoß, Verwirrung, Bekehrung

Schläge und Zauber eines Spielers gegen Abbilder gehen schon über `Strike`. Rückstoß, Verwirrung (Wirkung 13) und Bekehrung (Wirkung 14) setzen bei der Kreatur des Hosts an: `HeroArts` meldet sie statt sie lokal zu setzen (`Combat::report_art_effect`, `Effect`), der Host prüft und führt sie mit `HeroArts::apply_remote_effect` aus (die Kreatur steht still, rutscht, kämpft für alle Helden gegen andere Kreaturen). Die Würfe (Chance des Rückstoßes, Dauer) macht der Spieler, der Host prüft nur Maße. Bekehrung bindet die Kreatur an keinen Helden (eigene Festlegung); Bosse und Champions lassen sich nicht verwirren oder bekehren. Belegt: `net_world_art_effects`.

## Was nur beim Host läuft

Todesfunktionen der Kreaturen, Sichtfunktionen, SetOnKill-Zähler und Questzustand (`script_host`, `Interaction`, Questbuch): sie laufen nur beim Host, wenn dessen Kampf eine Kreatur tötet oder sieht. Der Spieler hat von seinen eigenen Skripten nur das, was seine Engine selbst erzeugt (friedliche Figuren, Dialoge, Truhen, Questgegenstände seiner Welt). Eine Quest des Spielers, die an einem Tod hängt, den der Host zählt, rückt nicht vor (offen: Ereignisse an den betroffenen Spieler schicken). Teleporter, Filme und Musik der Skripte des Hosts erreichen den Spieler nicht.

## Was der Host dem Spieler glaubt

Der Held des Spielers lebt bei ihm (Inventar, Leben, Erfahrung), also kennt der Host dessen Werte nur aus seinen Meldungen. Geprüft wird (`coop::plausible_block`, `plausible_strike`, Zähler in `HostWorld::stats`; die Grenzen sind eigene, großzügige Annahmen, nicht aus den Daten abgeleitet):

- **Kampfwerte** (`Block` und im `Strike`): endliche Zahlen, Stufe 1 bis 255, Attribute 0 bis 20.000, Schaden 0 bis 200.000 je Art (kleinster nicht über dem größten), Faktoren 0 bis 100, Widerstände -1.000 bis 1.000, A und D bis 1.000.000, Leben bis 5.000.000, höchstens 64 Fertigkeiten bis Stufe 400, Erfahrungsfaktor bis 10; sonst verworfen und gezählt, der Host behält die letzten gültigen.
- **Schlag:** feste Schäden (Zauber) je Art höchstens 65.535 (mehr rechnet kein Zauber, `HeroArts::spell_damage`), Faktoren 0 bis 10, die Kreatur muss höchstens 1.500 Einheiten vom Helden des Spielers stehen, und der Takt je Kreatur (höchstens 5 Schläge je Sekunde auf dasselbe Ziel, 8 auf einmal) und je Spieler (30 je Sekunde, 40 auf einmal). Je Kreatur gezählt, damit ein Flächenzauber über ein Rudel nicht gedrosselt wird, ein einzelnes Ziel aber nicht mehr bekommt, als ein ehrlicher Spieler schafft. Belegt (`net_world_validation`): gefälschte Werte, Zauber über dem Maß und fremde Kennungen treffen nicht, ein Flächenzauber über acht Ziele (24 Schläge in einem Zug) kommt ganz durch, von 200 Schlägen auf ein Ziel kommen 8.
- **Wirkung einer Kunst:** Art 1 bis 3, Rückstoß bis 2.000 Einheiten (der Tritt 1072 gibt 1.000, im Test der echten Kunst `net_world_arts_reach_host` aufgefallen), Verwirrung und Bekehrung bis 120 s, Richtung endlich, Kreatur in 1.500 Einheiten, höchstens 2 je Sekunde auf dieselbe Kreatur (4 auf einmal), 15 je Sekunde je Spieler (20 auf einmal); belegt: `net_world_art_effects`, `net_world_arts_reach_host` (Tritt, Verwirrung und Bekehrung der Seraphim).
- **Anspruch auf Beute:** nur auf Gegenstände, die der Host dem Spieler gezeigt hat, bis 400 Einheiten Abstand, 4 je Sekunde (16 auf einmal); was der Host nicht gewährt, bleibt liegen (`net_world_shared_loot`: 30 Ansprüche auf einmal, nichts verschwindet beim Spieler).
- **Skripte fremder Sektoren:** die Init- und Enter-Funktionen der Sektoren um einen fernen Spieler öffnen beim Host kein Fenster, spielen keinen Film, setzen keine Kamerafahrt und rühren seinen Helden nicht an (`net_world_far_player_sectors`, im Test mit `Interaction` auf beiden Seiten).

Nicht geprüft, also geglaubt: ob die Werte zur Ausrüstung und Stufe des Helden passen (der Host kennt weder Inventar noch Erfahrungskurve des Spielers), die Würfe der Künste, das Leben des Spielers (er kann sich Treffer ersparen), seine Lage über das hinaus, was `hero_state_sane` und die Sprungregel der Glättung prüfen. Ein Spieler mit gefälschtem Block innerhalb der Grenzen richtet mehr Schaden an als ein ehrlicher; ein ehrlicher Weg wäre, den Held beim Host zu führen (Inventar und Erfahrung dort speichern, Meilenstein 13), das ist nicht gebaut.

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
| `net_world_strike_wire`, `net_world_block_wire_and_limits` | Schlag und Kampfwerte auf der Leitung, Grenzen für gemeldete Werte |
| `net_world_shared_kill` | Abbilder, Tod beim Host, Erfahrung beim Spieler, Entfernen |
| `net_world_creature_attacks_guest` | Kreatur greift den fernen Spieler an, Leben sinkt beim Spieler, Gefallener wird verlassen |
| `net_world_far_player_sectors` | Sektoren um einen fernen Spieler betreten, geladen, Feinde dort sichtbar, wieder verlassen |
| `net_world_party_split`, `net_world_party_experience` | Topf und Anteile der Gruppe, Erfahrung für Spieler und Host, Entfernung |
| `net_world_shared_loot`, `net_world_loot_from_guest_kill` | Beute liegt bei allen, Anspruch beim Host, Gold je Spieler, zu weit, Beute einer Tötung durch den Spieler |
| `net_world_art_effects` | Rückstoß und Verwirrung beim Host, Unsinn und Takt abgelehnt |
| `net_world_arts_reach_host` | die echten Künste (Tritt, Verwirrung, Bekehrung) gehen vom Spieler an den Host, beim Spieler bleibt nichts hängen |
| `net_world_validation` | gefälschte Kampfwerte, Schläge und Zauber, Schlagtakt, gefälschter Block |

## Bilder

Unter `docs/images/`, aufgenommen mit den Testläufen oben (Hintergrundmodus, Direct3D 9, 1920 x 1080, BMP mit ffmpeg nach PNG):

| Bild | Zu sehen |
|---|---|
| `multiplayer-session-browser.png` | Spielsuche mit der Sitzung "Abendrunde" (2 von 4 Spielern, Ancaria, Bronze, Ping 5 ms) vom lokalen Master-Server |
| `multiplayer-create-session.png` | Kasten "Sitzung erstellen" über der Spielsuche |
| `multiplayer-two-heroes.png` | Bild des Spielers: sein Gladiator "Gast" und der laufende Kampfmagier "Gastgeber" des Hosts am Startpunkt des Kampfmagiers, Namen über den Köpfen, Chatzeile über dem Gladiator und im Verlauf |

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

Neue Dateien: `engine/net/*`, `engine/ui/net_screens.cpp`, `engine/scene/player_figures.*`, `app/net_play.*`, `master_server/*`, `tests/test_net.cpp`, `tests/test_net_ui.cpp`, diese Datei, drei Bilder `docs/images/multiplayer-*.png`. Keine Fremdbibliothek, keine Windows-API über XP SP3 hinaus.

Für den Integrations-Agenten:

- `docs/xp-build.md`, Tabelle "Aufbau": Zeile `engine/net/` (UDP, Protokoll, Host und Spieler, Master-Logik, Spielsuche, `docs/module-net.md`) und `master_server/` (`re-sacredgold-master`, auch unter Linux); bei `app/` die Optionen `-host`, `-join`, `-master`; Testliste um `test_net`, `test_net_ui`. Stand Meilenstein 17: erste Stufe (zwei Engines laufen zusammen, Spielsuche, Chat), Kampf und Beute offen.
- `docs/module-ui.md`: "Gesperrt: die drei Mehrspielereinträge" gilt nicht mehr (Spielsuche).
- Paket launcher: den Schlüssel `master_server` in `sacred.ini` als Eingabefeld anbieten (Vorgabe leer = "noch festzulegen"), dazu `player_name` und `net_port`; `re-sacredgold-master.exe` muss nicht ins Spielpaket.
