# Pferde

Pferdehändler, Kaufen und Verkaufen, Aufsitzen und Absteigen, Tempo im Sattel, Zuschläge des Reiters, Held und Pferd gemeinsam gezeichnet, Spielstand (#3710). Code: `engine/rules/horses.*` (Rechnung), `engine/game/horses.*` und `horses_save.cpp` (Pferde des Helden), `engine/interact/horse.*` (Klick und Fenster), `engine/hud/horse_window.*` (Fenster), `engine/scene/riding.*` (Darstellung), Test `tests/test_horses.cpp`.

Herkunft: **belegt** heißt an der GOG-Exe 2.28 selbst disassembliert (`.local/dis.py`) oder an den Spieldaten im Test geprüft. **Übernommen** heißt aus OpenSacred `docs/re/horses.md`, `trade.md`, `movement.md` (dort am Code gelesen), hier nicht nachgelesen. **Vermutet** ist eigene Festlegung ohne Beleg.

## Was ein Pferd ist

- Eine Kreatur der Creature.pak-Klasse 4 (`0x4266F0`, übernommen). In den Daten haben die Typen 550 bis 558 diese Klasse; die Skripte der Seraphim stellen 16 Pferdehändler und 59 feile Pferde (Test `horse_stables`).
- Pferdeklasse 1 bis 9: Byte `+0x400`, 0 heißt 1 (`0x55D260`, übernommen). Name der Klasse: Text `9069 + min(Klasse, 9)` (`0x4267A0`, belegt).
- Die Marke 64 (`HorseMerchant`) von `CreateNPC` und `SetNPCState` macht den Händler: Bit `0x4000000` in `+0x200` und die Gesprächsmarke 180.000 (`0x48439D` bis `0x4843B6`, `0x462481`, belegt). Die Engine führt das Bit als `kServiceHorseTrader`.
- `SetHorseClass:` (Marke `0x90`) schreibt die Klasse und hebt die Stufe auf dieselbe Zahl, die Stufenmarke `0x1F` setzt sie (übernommen). `SetOwner:` (Marke `0x63`) in `SetNPCState`: der Name `hero` gibt das Pferd dem Helden, ein anderer Name macht die Kreatur zum Händler und das Pferd feil mit der Marke 160.000, beim Händler im Wächtermodus (`+0x1F4` Bit `0x4000`) 170.000 (übernommen). Ein Pferd ist feil, solange es der Held nicht besitzt und die Marke mindestens 100.000 ist (`0x52BA16`, übernommen).
- Was nur Pferde haben, hält `game::Horses` in einer Tabelle nach der Kennung der Kreatur, nicht in `Creature`: Klasse, Marke, Besitz, Händler. Der Spielstand trägt sie im Abschnitt `HORS` (`horses_save.cpp`).

## Preise (belegt)

- Grundpreis (`0x426920`): Klasse 1 bis 9 `floor(a + x (b + c x))` mit `x = max(Stufe - 1, 1)` und den Werten `a`, `b`, `c` je Klasse ab Abbild `+0x830` (`0xAD4CC0`); im Spiel `a = 1000 Klasse`, `b = 100`, `c = 2` (Test `horse_balance_data`). Sonst `(5 L + 50) 20`. Klasse 1 kostet auf Stufe 1 und 2 1.102 und auf Stufe 10 2.062.
- Verlangter Preis (Fenster `0x6BEB90`, Aufruf von `0x426920` bei `0x6BEC1D`): `P - floor(s P 0,005)` mit der Handelsfertigkeit `s` (unteres Byte, Fertigkeit 21), mindestens `P / 2`. Der Vergleich ist vorzeichenlos (`0x6BEC6D`): ab `s` 201 läuft die Subtraktion über und der Preis wird riesig. Das ist ein Fehler des Originals, hier umgesetzt. Die Rundung von `0,005` (float) lässt bei `s` 100 `P / 2 + 1` stehen.
- Kaufen (`0x6BE666` bis `0x6BE6B2`): Ton `(9, 0x23)`, das Pferd gehört dem Helden (`0x55C640`), Marke 0 (`0x5498F0`, das löscht auch das Bit `0x80000`), Gold minus der verlangte Preis.
- Verkaufen (`0x6BE51F` bis `0x6BE5FC`): Ton `(9, 0x22)`, der Held lässt das Pferd los, ein lebendes gehört dem Händler (Marke 160.000, Bit `0x80000`), der Held bekommt `floor(0,66 Preis)` (Konstante `0x891118`, ein double); ein totes Pferd geht unbezahlt.
- Heilen (`0x6BEC93` bis `0x6BED0A`, Knopf `0x6BE45E`): `floor(floor(P / most) (most - Leben) 0,25)`, höchstens `P 0,25`; das Pferd bekommt sein höchstes Leben, der Preis geht vom Gold; ohne genug Gold passiert nichts.
- Reitprobe (`0x4267D0`): der Zwerg (Typ 8) nie, sonst genügt Fertigkeit 22 `>= w6` der Klasse aus HorseData (Klasse 8 braucht 10, Klasse 9 braucht 25); eine Klasse ohne Zeile braucht 0.

## Der Händler und der Stall (Klick, Fenster)

- Klick auf einen Pferdehändler oder ein Pferd: der Held läuft hin (wie beim Gespräch), danach öffnet ein feiles Pferd das Fenster zum Kaufen, jedes andere lebende Pferd wird bestiegen, der Händler zeigt sein Fenster. Das Fenster verweigert, wer reitet (`0x529930`, übernommen). Die Reihenfolge Fenster oder Aufsitzen am Pferd richtet sich nach der Marke 100.000 (übernommen, nicht gegen das Original gesehen).
- Zustände (`0x6BE6E0`, übernommen): 16 der Held ist der Zwerg, 3 auf dem Händler und kein Pferd, 4 auf dem Händler und das Pferd liegt jenseits von 1.000, 1 auf dem Händler und das Pferd liegt nah (Heilen, Verkaufen, Verlassen), 5 auf einem Pferd, das der Held nicht reiten darf, 2 auf einem Pferd ohne Besitzer (Kaufen, nur mit genug Gold). Nicht gebaut: 6 und 7 (fremde Pferde stehlen, das einzige fremde Pferd gehört einem Ritter der Quest 602).
- Fenster: 512 x 360 bei (256, 204), Blatt mit Klasse, Stufe, Tempo, nötiger und eigener Reitfertigkeit (rot, wenn sie nicht reicht), Preis (rot, wenn das Gold nicht reicht), auf dem Händler dazu die Heilkosten; die Knöpfe sind Wörter in Schrift 3, gelb unter dem Zeiger (Lage und Texte `9050`, `9051`, `9053`, `9066` bis `9069`, `9421`, `1070`, `1098` übernommen, im Test `horse_window_flow` als vorhanden geprüft). Ohne Blatt zeigt das Fenster den Text `9063`, `9061` oder `UI_DWARF_CANTRIDE`.
- Bildnis der Händler nach dem Typ (`0x4345C0`, Sprungtabelle `0x435288` ausgewertet, belegt): 279 `921`, 288 `917`, 652 `843`, 653 `848`, 654 `850`, 655 und 656 `849`. Die Bilder liegen in `GUI_portraitXnn` je vier in einem Bild; Nummer 839 + 4 (nn - 3) + Viertel (aus den bekannten Nummern der Schmiede abgeleitet, vermutet), im Test sind alle Bilder geladen.
- Der Stall bleibt nie leer (`0x5375C0`, übernommen, vereinfacht): ist das Pferd eines Stalls fort, tot oder nicht mehr feil und 500 oder mehr vom Platz entfernt, steht dort ein neues derselben Art und Klasse. Seine Stufe ist die des Helden; das Original nimmt die Stufen des Sektors (`0x537270`), das ist hier nicht gelesen.

## Aufsitzen und Absteigen

- Aufsitzen (übernommen: `0x53A170`): das Pferd lebt, liegt innerhalb von 1.879, ist nicht feil und gehört keinem Händler oder Fremden, die Reitprobe gelingt. Das Pferd gehört danach dem Helden, ein früheres lässt er los. Der Held nimmt die Stelle des Pferdes ein.
- Absteigen: Umschalt und Klick auf das eigene, stehende Pferd (`0x6172C0`) oder die Taste `H` (im Stehen; in der Belegung des Originals frei, `module-ui.md` "Keys"). Das Pferd steht danach neben dem Held auf einer begehbaren Zelle.
- Die Taste `H` (eigene Festlegung, im Original der Knopf des Pferdes in der Bildnisspalte, `0x6D6C70`): im Sattel absteigen, sonst das eigene Pferd besteigen, wenn es näher als 250 steht, sonst rufen (`0x530D68`, vereinfacht: das Pferd läuft zum Held, jenseits von 1.200 steht es neben ihm).
- Ohne Bewegung: das Original spielt beim Aufsitzen 165 und beim Absteigen 167, sofern `PICKUPANIM` an ist (`0x53A170`, übernommen); die Engine wechselt den Zustand sofort (offen).
- Absteigen zwingen: stirbt das Pferd oder der Held, steigt er ab; ein tödlicher Schlag auf den Reiter lässt ihm 1 Leben und tötet das Pferd (`0x56F8DB`, übernommen, Test `horse_ride`). Der Sturz bei einem Schlag von einem Gegner weit über dem Helden (`0x56E3B9`) fehlt.

## Tempo und Werte im Sattel

- Tempo (`0x4F75F0`, übernommen; die Formel steht in der Exe für Helden und Pferde gleich): Creature.pak Gehen oder Laufen des Pferdetyps mal `GameSpeed` mal `w0` der Klasse mal `0,01` (float), abgeschnitten. Typ 555 (Klasse 1): 349 laufen und 122 gehen, der Held zu Fuß 296 und 115. Der Takt der Bewegung ist `GameSpeed w0 / 100`. Die Cheat-Zahl `-cheat-speed` gilt auch im Sattel. Der Held steuert, das Pferd folgt jedes Bild seiner Stelle und Richtung (eigene Festlegung; im Original steuert das Pferd und der Reiter sitzt auf seinem Knochen, `0x4F4770`).
- Angriff (`0x57C549` bis `0x57C634`, belegt): `A` und sein Faktor mal `(c(s + 1) + 0,5) 0,01` mit `c(x) = 67 + 2 (100 - 67) (1 - 1 / ((x - 1) / 30 + 1))` (Balance `ReitenSkOff` 67, `ReitenSKLev` 30, `ReitenSKMW` 100) und `s` der Reitfertigkeit (höchstens 255): 0,675 ohne Fertigkeit, 1,005 bei 30. Die Kurve ist die der Funktion `0x565D70`.
- Leben (`0x565D05`, `0x5527F0`, `0x5526C0`, belegt): das höchste Leben des Reiters mal `1 + 0,01 c(w3, Stufe des Pferdes, 100, w4) min(1, (Lh + 9) / (Lr + 9))`, gerundet; das Leben bleibt, gehalten am neuen Höchstwert. Beispiel: Seraphim Stufe 1 auf Klasse 1 Stufe 1: 125 statt 119 (Test `horse_ride`).
- Künste im Sattel (`0x4D1BE0` für Waffenkünste, `0x4D25A0` für Zauber, belegt): das Flagbyte der Kunst verbietet sie mit Bit 1 ganz, mit Bit 2 ohne Bogen oder Armbrust in der Hand; `HeroArts::make` lehnt sie dann ab.
- Zellen (`0x4F7E10`, Sprungtabelle `0x4F83F0` ausgewertet, belegt): ein Reiter betritt keine Zelle der Halbbytes 3 (Teleport) und 5 bis 8 (Treppen); Eingänge (9) lässt das Pferd draußen (`0x5FCCB0`, übernommen), hier gleich gesperrt (eigene Festlegung). Die Wegsuche plant weiter über sie, der Reiter bleibt davor stehen.

## Darstellung

- Das Pferd zeichnet der Held-Block von `ActorScene` mit seinem Modell und seinen Bewegungen (Stehen, Gehen, Laufen des Pferdemodells), der Reiter danach auf dem Knochen `horse_bone` des Pferdes (das Original hängt `Bip01` des Reiters mit `0x555300` und Platz 18 an ihn, übernommen): Pose des Reiters für sich, Wurzel mit dem Knochen des Pferdes multipliziert (ohne Maßstab). Die Bewegung des Reiters ist 169, sonst 166 (übernommen); im Angriff 194, mit Bogen 195, mit Armbrust 234 (übernommen; die Modelle haben 194, 195 und 234, 193 und 196 fehlen in allen, Test `horse_rider_motions`). Das Bild `horse-ride` im Test (`SACRED_TEST_SHOTS`) zeigt den Sitz: Beine zu beiden Seiten des Sattels, Waffe und Rüstung am Reiter.
- Die Modelle der Klassen haben alle 169, außer dem Zwerg, der gar keine Reitbewegung hat, passend zu `0x4267D0` (belegt am Datensatz).
- Rüstung und Waffen hängen am Reiter, nicht am Pferd; die Trefferfläche für den Mauszeiger umfasst beide.

## Spielstand

- Eigener Spielstand: Abschnitt `HORS` mit Klasse, Marke, Besitz und Händler je Pferd, den Ställen, dem eigenen und dem gerittenen Pferd. Das Pferd selbst steht als Kreatur im Abschnitt der Sitzung. Beim Laden sitzt der Held wieder im Sattel, Tempo und Zuschläge stimmen. Ein Stand ohne den Abschnitt hat keine Pferde (Test `horse_save`).
- Spielstand des Originals: beritten steuert das Original das Pferd, der Held steht in einem anderen Objekt (`0x13C`). Die Engine liest den Typ des Pferdes (an der Stelle des Typs, wie beim Helden) und legt unter dem Helden ein neues Pferd der Klasse 1 und Stufe 1 an; Klasse (`+0x400`), Stufe und Leben liegen an keiner gelesenen Stelle. An keinem Stand mit einem Reiter geprüft (vermutet, es gibt keinen).

## Offen

- Klänge: Kaufen, Verkaufen, Heilen, Aufsitzen (`(9, 0x20)` bis `(9, 0x26)`); das Fenster spielt nur die Münze (7100).
- Auf- und Absteigen mit Bewegung, Sturz bei einem Schlag von weit oben, Fliehen des Pferdes ohne Reiter.
- Trampeln (`HorseOverrideTime`), Erfahrung des Pferdes aus den Kämpfen des Reiters, Gebiss (Platz 0 des Pferdes), die Zeilen für Lebensanteil und Trampel im Blatt, Stehlen (Zustände 6 und 7).
- Der Knopf des Pferdes in der Bildnisspalte mit dem Balken seines Lebens.
- Schwarze Reiter (Typ 261 mit Reiter 256), Reiter anderer Kreaturen, Pferde im Mehrspieler.
- Die Stufe eines nachgestellten Pferdes nach den Sektorstufen.
- Das Bild des Fensters ist nicht gegen das Original verglichen (Lage und Texte aus OpenSacred).

## Ausprobieren

`tools/try.py`, Eintrag `pferd`: Start neben dem Stall östlich der Kapelle (Zelle 3358,2516) mit 5.000 Gold (`-gold`, nicht im Original-Modus). Das Pferd (Klasse 1, Stufe 1, 1.102 Gold) anklicken, Kaufen; dann noch einmal anklicken zum Aufsteigen, laufen. Absteigen: Umschalt und Klick auf das Pferd oder `H`. Den Händler (der Mann bei 3360,2513) anklicken zeigt Verkaufen und Heilen.
