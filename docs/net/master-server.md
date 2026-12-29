# net: Master-Server

Teil von [module-net.md](../module-net.md).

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

- Windows: mit dem Projekt (`uv run --no-project python -I tools/build.py`), liegt dann als `.local/bin/re-sacredgold-master.exe` neben `sacred.exe`; XP-tauglich (Subsystem 5.01, statische Runtime, Importe nur `WS2_32.dll` und `KERNEL32.dll`, Winsock-Funktionen per Ordinal: socket, bind, sendto, recvfrom, select, ioctlsocket, getsockname, gethostbyname, WSAStartup, WSACleanup, WSAGetLastError, htons/htonl/ntohs/ntohl; belegt mit `dumpbin /imports`).
- Linux, mit CMake: `cmake -S master_server -B build-master -DCMAKE_BUILD_TYPE=Release && cmake --build build-master`
- Linux, ohne CMake: `make -C master_server`

Belegt (05.12.2026, WSL Ubuntu 24.04, g++ 13.3): beide Wege bauen mit `-Wall -Wextra -Werror` ohne Warnung; der Linux-Server hörte auf 127.0.0.1, nahm ein Register an und lieferte die Liste mit der Sitzung (Probe mit einem kleinen Python-Skript).

Ausgerollt als Test-Master (05.12.2026): Docker auf malura.de (der Aufbau mit statischem Binary und Gesundheitsprüfung steht unten unter "Als Container"), `master_server/Dockerfile` und eine eigene `compose.yaml` (inzwischen entfernt, siehe "Als Container"; Baukontext Wurzel des Repos, Debian bookworm, läuft als Benutzer 65534, nur UDP 26181 offen, Protokoll auf 3 x 1 MB begrenzt). Aufspielen: `master_server/` und `engine/net/` nach `/opt/re-sacredgold-master` kopieren, dort `docker compose -f master_server/compose.yaml up -d --build`. Belegt von außen mit `tools/master-probe.py games.devnetik.de:26181 --register`: Liste leer, Anmeldung bekommt Kennung 1 und Takt 10 s, Liste zeigt 1 Sitzung, nach der Abmeldung 0; das Protokoll des Containers zeigt Anmeldung und Abmeldung mit unkenntlich gemachter Adresse. Ein echtes Spiel im Hintergrundmodus meldet sich nicht an, weil es dort nur an 127.0.0.1 bindet (`-bind` nötig). Seit dem 09.12.2026 läuft der Master als Container auf dem Game-Master-Server (Abschnitt "Als Container"), die Vorgabe im Spiel ist `games.devnetik.de:26181`; der Name löst auf und der Master antwortet darüber (tools/master-probe.py, 10.12.2026).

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

**Lobby-Kern (#3812):** Registry, Sitzungstabelle, Eimer je Adresse, Höchstzahlen, Serverschleife, Optionen, Umgebung, `-health` und `-help` liegen im gemeinsamen Kern aus anvil (`re/lobby.h`, `re/lobby_server.h`, `src/lobby_server.cpp`, Playbook-Abschnitt 40; die CMake-Fassung linkt `anvil::lobby`, das Makefile und das Dockerfile nehmen den Checkout aus `ANVIL=` bzw. klonen den Tag). Dieses Spiel liefert nur sein Protokoll: `MasterProtocol` in `engine/net/master.{h,cpp}` (Pakete unverändert, Protokoll- und Netzversion unverändert). `MasterRegistry`, `MasterConfig`, `MasterStats`, `MasterSession` und `RateLimiter` sind Aliase auf den Kern, `master_server/main.cpp` ruft `re::lobby::serve<MasterProtocol>`; Optionen und Umgebungsvariablen (Präfix `SACRED_MASTER`) sind dieselben wie vorher. Das Image enthält dafür `common/` im Baukontext (`.dockerignore`, Dockerfile), auf dem Server muss `common` in `CONTEXT_PATHS` von `games/re-sacredgold/game.env` stehen.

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
