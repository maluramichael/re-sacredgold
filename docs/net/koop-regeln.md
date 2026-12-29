# net: Regeln im Koop

Teil von [module-net.md](../module-net.md).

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
- Ausprobieren allein: `uv run --no-project python -I tools/try.py koop` (Host und Gast in zwei Fenstern, nur 127.0.0.1). In `sacred.exe` selbst noch nicht gelaufen, die neuen Teile (Angriffe auf Spieler, Beute, Sektoren) laufen bisher nur in den Tests mit zwei Sitzungen in einem Prozess.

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
