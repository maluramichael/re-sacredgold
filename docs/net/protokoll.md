# net: Protokoll

Teil von [module-net.md](../module-net.md).

## Protokoll

Zwei Protokolle teilen sich einen UDP-Port, unterschieden an den ersten vier Bytes: `RSGN` (Spiel) und `RSGM` (Master). Alle Zahlen little-endian, Datagramme höchstens 1.200 Byte, nur IPv4. Version 1 (`kProtocolVersion`); Pakete anderer Version werden verworfen. Dazu `kEngineNetVersion` (4): Stand der Spielregeln im Netz, muss bei Host und Spieler gleich sein.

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
| 18 | PlayerStates | Host → Spieler | unzuverlässig, 20 je Sekunde | u32 Uhr des Hosts in ms, u8 Anzahl, je Held: u8 Nummer, f32 x, f32 y, i8 Ebene, u8 Gangart, u16 Richtung, u8 Gestalt (Kreaturtyp, 0: Klasse), u8 Wechsel (0 keiner, 1 in die Nachtform, 2 zurück, 3 Zeit abgelaufen), u16 ms seit seinem Beginn, u16 ms Länge seiner Bewegung |
| 19 | OwnState | Spieler → Host | unzuverlässig, 20 je Sekunde | u32 Uhr des Spielers in ms, ein Held wie oben |
| 20 | Chat | beide | zuverlässig | u8 Spielernummer (der Host setzt sie beim Weiterreichen), Text (120) |
| 21 | HeroLook | beide | zuverlässig, bei jeder Änderung, höchstens alle 0,25 s; vom Host auch an jeden Neuen | u8 Spielernummer (der Host setzt sie), 19 x u32 Item-Typ je Ausrüstungsplatz (0 leer) |

Lagen in Welteinheiten (`game/coords.h`), Gangart wie `game::Gait` (0 Stehen, 2 Laufen), Richtung als Winkel 0 bis 65.535 für 0 bis 360 Grad im Raster. Belegt (`net_protocol`): die Lagen zweier Helden passen in 59 Byte.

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
