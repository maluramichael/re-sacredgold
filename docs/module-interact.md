# Paket interact: Interaktion mit der Welt

Stand 05.12.2026, GOG 2.28. Der Mauszeiger erkennt Kreaturen, Behälter, Türen und liegende Gegenstände, der Held läuft hin und handelt: Kisten, Truhen und Fässer öffnen sich mit ihrer Bewegung und werfen ihren Inhalt aus der Take:-Funktion der Skripte vor die Füße des Helden, ein Klick hebt ihn auf; Kreaturen mit Dialog sprechen über ihre Dialogfunktion mit Text aus `global.res` und Antwortknöpfen, deren Funktionen Quests annehmen und beenden; Türen sind Skript-Auslöser und sperren den Weg, bis man sie anklickt; Höhlen- und Verlieseingänge laufen über die Auslöseflächen der Skripte und ihre Teleports. Begrüßung und Hilfefenster jeder Klasse erscheinen wie im Original.

"Belegt" heißt: an den Spieldaten oder im laufenden Programm nachgeprüft (`tests/test_interact.cpp`, Fall in Klammern, oder Bild). "Übernommen" heißt: aus OpenSacred `docs/re/*.md` (dort am Code der GOG-Exe gelesen und teils im laufenden Original gesehen), hier nicht selbst in Ghidra geprüft, kein Code übernommen. "Vermutet" heißt: eigene Festlegung oder Ableitung ohne Beleg. Quellen: OpenSacred `docs/re/netscript.md` ("Dialogues", "Base triggers", "Order traps"), `containers.md`, `movement.md` ("Which cells may be walked on", "The cursor's point", "A closed door on the way"), `fight.md` ("Doors in the way"), `ai.md` ("Houses and doors"), `docs/02-data-formats.md` (treppe.bin). Bauweise (Logik ohne Fenster, die Darstellung liest den Zustand und schickt Befehle) wie re-silver `engine/game/dialog_runner`.

## Warum die Höhle nicht begehbar war

Belegt (`interact_cave`): Der Eingang der Höhle bei den Elfenstarts ist ein Bild auf der Felswand; hinter der Zelle (3431, 2697) liegt Masse, die Höhle selbst liegt ganz woanders in der Welt (um 5859, 3851). Das Startskript beider Elfenbäume setzt dort die Auslösefläche `tprein2HQ_HE_3_3_1` (SetBaseTrigger 4) und bindet die Funktion `OMO-1tprein2HQ_HE_3_3_1` an sie (TriggerId 39); diese Funktion teleportiert den Helden (Teleport 46 ohne Namen) an die DefPos-Stelle in der Höhle. Die Engine kannte weder Auslöseflächen noch ihre Funktionen, und der Host teleportierte nur bei dem Namen "hero"; der Held stand also auf der Eingangszelle, und nichts geschah. Dazu lenkt `bin/treppe.bin` einen Klick auf die Zelle daneben (3432, 2697) auf die Auslöserzelle um (übernommen, docs/re/movement.md "The cursor's point", dort für die Höhle der Dunkelelfe gesehen). Jetzt: Klick auf den Eingang, der Held läuft auf die Zelle, die Fläche löst aus, der Held steht in der Höhle auf begehbarem Boden und läuft dort weiter (Bild unten).

## Dateien

| Ort | Inhalt |
|---|---|
| `engine/interact/interaction.h/.cpp` | `Interaction`: Klickbefehle, Hingehen und Handeln, Dialogfenster (Zustand), Popups, Behälter, Türen, liegende Gegenstände, Gegenstandsablage `ItemSink`/`ItemBag`, Meldungszeilen; als `game::ScriptHooks` am Skript-Host |
| `engine/interact/triggers.h/.cpp` | `TriggerSet`: Skript-Auslöser (CreateTrigger, TriggerPatch, SetTriggerState, SetObjState), Auslöseflächen je Sektor, Funktionen je Fläche; als `game::DoorQuery` am Gelände |
| `engine/interact/chest_fill.h/.cpp` | Inhalt aus FillChest mit eigenem Zufall, Gegenstände über `rules::make_item` |
| `engine/interact/quests.h/.cpp` | `QuestJournal`: angenommene Quests, Titel und Logbuchzeilen, Ende, Kompassziel |
| `engine/game/script_hooks.h` | Erweiterungspunkt des Skript-Hosts (leere Vorgaben) |
| `engine/interact/portals.h/.cpp` | Wegpunkte: Ziele, Befehl 130, Auswahlfenster, Reisen, Klick auf ein Tor |
| `app/portal_view.h/.cpp` | Tore und Auswahlliste |
| `app/interact_view.h/.cpp` | Treffertest, Namen unter dem Zeiger, Dialogsymbol, Schilder liegender Gegenstände, Dialogfenster mit Knöpfen, Meldungszeilen, Zeile mit Gold, Gegenständen und offenen Quests |
| `tests/test_interact.cpp` | 4 Fälle: `interact_chest`, `interact_dialog`, `interact_cave`, `interact_door` |
| `tests/test_waypoint.cpp` | `waypoint_travel`, `waypoint_resurrection` |

`engine/interact` hängt nur an `game`, `script`, `gamedata`, `rules`; ohne Windows-Header, alle Fälle laufen ohne Fenster.

## Klick auf Objekte

- Treffertest (eigene Festlegung nach OpenSacred "under_cursor" mit Modellrahmen): `scene::ActorScene` merkt sich beim Zeichnen den Bildschirmrahmen jedes Modells (`ActorHit`); unter dem Zeiger gilt der zuletzt gezeichnete Rahmen, der ihn enthält, aber nur Kreaturen mit Dialog und benutzbare Objekte (Behälter, die nicht geleert sind, Türen mit Auslöser, liegende Gegenstände). Sonst zählt eine solche Kreatur oder ein solches Objekt in der Zelle unter dem Zeiger. Liegende Gegenstände tragen ein Schild mit ihrem Namen, das zugleich Trefferfläche ist (wie das Original mit gehaltener Alt-Taste; vermutet als Dauerzustand).
- Rangfolge bei mehreren Treffern (Karte 3613, selbst an der Exe gelesen): der Treffertest `0x626C50` sortiert die Rahmen unter dem Zeiger in vier Klassen (0 lebender Gegner, 2 Gegenstand, 3 der Rest) und nimmt die erste nicht leere in der Reihenfolge der Tabelle `0x95F934` (0, 1, 2, 3), bei gehaltener Alt-Taste (`GetAsyncKeyState(0x12)`, `0x626F1C`) der Tabelle `0x95F944` (2, 1, 0, 3). Ein Gegner geht also dem Gegenstand vor, außer mit Alt. Die Engine folgt dem für den Gegner (`InteractView::pick` mit dem gezeichneten Gegner unter dem Zeiger), auch für die Schilder, die den Rang ihres Gegenstands haben. Nicht umgesetzt: innerhalb einer Klasse nimmt die Exe den Rahmen mit der nächsten Mitte (unter 100 Pixel), die Engine den vordersten, und Gegenstände (Klasse 2) gehen friedlichen Figuren (Klasse 3) nur über ihr Schild sicher vor. Im Original greifen Schilder erst, wenn sonst nichts getroffen ist (`0x6270A0`, laut OpenSacred), und nur mit Alt; die Engine zeigt sie immer. Was Klasse 1 ist, ist nicht gelesen.
- Sprechen (übernommen, "The talk's start"): näher als die 1,5-fache Reichweite sofort, sonst hinlaufen, bis die Reichweite erreicht ist; Reichweite hier fest 100 Einheiten (im Original gesehen "about 2 cells", vermutet). Beide wenden sich einander zu. Das Gespräch endet, wenn die beiden weiter als 1.500 auseinander stehen.
- Behälter (übernommen, containers.md "The hero's order"): hinlaufen zum Punkt des Behälters auf seiner Ebene; seine Zelle ist zu, der Weg endet daneben; geöffnet wird, wenn der Weg endet und der Held innerhalb 300 steht. Abweichung: die gerade Linie zum Behälter wird nicht geprüft.
- Türen: hinlaufen zur begehbaren Nachbarzelle der Auslöserzelle, die dem Helden am nächsten liegt (vermutet; das Original hat je Türtyp einen inneren und äußeren Punkt, `0x43B290`), dann umschalten innerhalb 300.
- Ferne Ziele: die Wegsuche holt sie in Teilzielen heran (game/path.h); am Ende eines Teilziels läuft der Held weiter (höchstens 12 Teilziele).
- Solange ein Fenster offen ist, handelt der Held auf keinen Klick in die Welt (übernommen, im Original gesehen).

## Behälter

Übernommen (containers.md "The container", "The contents", "The throw"), belegt an zwei Behältern (`interact_chest`):

- Behälter sind Objekte der Kategorie 4 (Items.pak `+0x2E`). Öffnen: Bewegung 170 (MOTION_ACTIVATE), eigener Auslöser (29) offen, dann die Take:-Funktion (41), gleich wie sie heißt (`0x536B10`, Karte SAC-5728; die Wörter `Fill` und `Chest` in `0x4A71F0` entscheiden nur, ob der Eintrag in der Liste bleibt). Ein geöffneter Behälter ist für immer leer (geführt nach Typ und Zelle, weil Enter-Funktionen Behälter neu anlegen); ein neu angelegter geleerter Behälter steht offen.
- Inhalt aus den FillChest-Datensätzen (78) der Funktion: Regeln im Kopf von `chest_fill.h` (Wert 53, Lauf der Gegenstände mit BalanceSpawnItem 107, Gold nach GoldProLevel, Bücher 86, genannte Typen 02, Zufallsgegenstände 57), Zufall gesät mit Heldentyp, Heldenkennung, Erfahrung, Lage und Kennung des Behälters.
- Wurf: jeder Gegenstand landet beim Helden ±R(20, 50) je Achse, auf einer Zelle, die der Held nicht betreten darf, beim Helden selbst. Ohne Flugbahn (vermutet unkritisch).
- Belegt: die Truhe am Start der Waldelfe (3434, 2695) ist zu (TriggerPatch), ein Klick schickt die Heldin hin, die Truhe öffnet sich (Bewegung 170) und wirft genau die zwei Typen ihrer Funktion (5418 und 7907, wie das Original bei der Seraphim seine zwei Typen warf); beide aufgehoben landen in der Ablage. Das Fass 5207 der Seraphim (3225, 2522) mit Wert 350 gibt Gold.
- Vermutet: Kategorieprüfungen mit neuem Wurf je Stufe, Typwahl gleichverteilt unter den Beute-Kandidaten bis zur Stufe, Erzeugung auf der Heldenstufe über `rules::make_item` (Qualitätsschlüssel wie der Erzeuger der Behälter `0x5D57C0`, dessen Sektorgrenzen fehlen), keine Runenersetzung, Schreine und Gräber erwecken keine Kreatur.

### Gegenstände am Boden (06.12.2026, Karte 3416)

Herkunft: OpenSacred `docs/re/items.md` "On the ground" und `containers.md` "The throw", dort am Code und am laufenden Original gelesen.

- Ein liegender Gegenstand ist ein 3D-Objekt mit dem Modell seines Typs (`Items.pak +0x37`) und dessen Textur (`+0x08`, ersetzt die Texturnamen im Modell: gleiche Tränkeform in verschiedenen Farben), kein Sprite. Waffen und Münzen liegen in der Ruhelage des Modells flach (am Modell gemessen: das Bastardschwert 11 x 49 Einheiten, 2 hoch).
- Er blickt in den Winkel seines Typs (`+0x57`, `drawing.md` "The models' turn").
- Die Beute eines Todes wird geworfen und behält die Drehung des Flugs (`0x44DED0`, `0x44DFE0`): um jede Achse `R(-6, 6)` mal Flugdauer. Auf Boden der Höhe 0 sind das 1,31 s, das Teil liegt dann in einer beliebigen Schräglage und nicht flach. Liegt der Boden höher als der erste Flugschritt (rund 3 Einheiten), liegt es sofort und fast flach. Goldhaufen (5120 bis 5135) und Runen (5375 bis 5631) bleiben aufrecht.
- Von 3.688 Beutetypen sind 34 in Tragehöhe modelliert (Netz mehr als 10 Einheiten über dem Ursprung, meist Magierstäbe, `STAFF_MAGE.GRN` bei z 33 bis 42). Ein schwebendes Teil wird auf den Boden gesetzt (vermutet, das Verhalten des Originals ist nicht gelesen).
- Der Wurf eines Behälters ist ein Bogen zum Helden; ungedreht (vermutet, die Quelle nennt dort keine Drehung).
- Vermutet: die Winkel sind Bogenmaß je Sekunde, Reihenfolge der Achsen x, y, z. Nicht gebaut: der Flug selbst und das Funkeln (`0x408B70`).
- Umsetzung: `interact/ground_pose` rechnet die Winkel, sie stehen am `game::WorldObject` (`lying`, `tilt`), `scene::ActorScene` zeichnet die Ruhelage gedreht. Das Schild steht über dem Modell. Test `sacred_test <spiel> ground`. Der Boden der Kapelle hat die Höhe 0, die Beute dort liegt also schräg.

### Schnittstelle zum Inventar

`interact::ItemSink` mit `take_item(const LootItem&)` (false: kein Platz, der Gegenstand bleibt liegen) und `take_gold(int64_t)`. Bis das Paket hud `game::HeroInventory` liefert, nimmt `ItemBag` alles auf. Einbau: ein kleiner Adapter, der `take_item` an `HeroInventory::add_item` (Typ und `ItemValues`) und `take_gold` an das Gold des Helden gibt, gesetzt mit `Interaction::set_sink`. Gold der Skripte (AddGold 18, Summe im Host) geht ebenfalls an die Ablage.

### Gegenstände, die ein Skript dem Helden gibt

`CreateObj` mit der Marke 61 oder 62, ohne 8E und mit Typ legt kein Objekt an (Karten 3602, 3614, 3689). Der Zweig (`0x4866D0`) sendet ein `cEvent_engine` der Art 6 (`0x486849` bis `0x4868B4`), trägt Typ und Namensschlüssel in die Liste der Hauptquest-Gegenstände ein (`0x4868F6`, `cInventoryEntry::addMainQuestItem` `0x5D8280`), führt die Funktion 41 aus (`0x48691E`, `0x46BA90`) und endet bei `0x486932`. Eine Stelle im Rucksack sucht er nicht, und er prüft keinen Ort. Der Gegenstand steht damit nur im Questbuch (Kapitel der Hauptquest-Gegenstände), etwa Romatas Brief an Treville (Typ 6100, `QIS_OnEnter22`). Läuft der Datensatz in der Funktion 41 selbst (`0x48680B`), entsteht stattdessen das Objekt in der Welt.

Die Engine macht es so (`Interaction::receive`): kein Gegenstand, Typ und Name gehen in die Liste des Questbuchs, der Name bleibt außerdem für die Bedingung 3A, die Funktion läuft im nächsten Schritt statt mitten im gebenden Skript (eigene Festlegung). Tests `interact_given_item`, `interact_given_function`.

#### Liste der Hauptquest-Gegenstände

Selbst an der Exe gelesen (08.12.2026, Karte 3681):

- `0x5D8280` nimmt Typ und Schlüssel und hängt das Paar an die Liste, wenn kein Eintrag denselben Typ hat und keiner den Schlüssel 0 trägt (`0x5D8402` bis `0x5D840F`, `ebx` ist seit `0x5D82A4` null). Sonst schreibt es nur eine Zeile ins Log.
- Der Schlüssel eines `CreateObj` ist die Zahl, die der Parser aus dem Namen 01 macht (`0x485ED8`; bei `res:` die Textnummer, `0x472D83`); ohne sie entsteht eine vorläufige Ressource (`0x465070`), und 0 oder -1 wird 0 (`0x4868DB`).
- Auch das Aufheben trägt ein (`0x558267`), wenn das Bit `0x4000` des Objekts frei ist und `0x4AAAE0` für den Typ nicht 0 liefert (`0x558170`; diese Funktion ist nicht gelesen), mit dem Namensschlüssel des Objekts oder seines Typs (`0x44A1C0`).

Die Engine (`QuestJournal::add_item`) merkt Typ und den Namen 01 als Textschlüssel, je Typ einmal. Die Sperre durch den Schlüssel 0 baut sie nicht nach (eigene Festlegung). Beim Aufheben trägt sie die Gegenstände mit 8E ein; dass `0x4AAAE0` dieselben meint, ist vermutet. Im eigenen Spielstand steht die Liste im vierten Anhang des Abschnitts `INTR` (Kapitel je Quest, Anzahl, je Eintrag Typ und Schlüssel); ältere Stände laden mit leerer Liste. The list of an original save is read and replaces the session's (`interact/original_quest_items.h`, [savegame/original.md](savegame/original.md)). Tests `interact_given_item`, `interact_quest_chapter`.

Condition 3A in the original (`0x49881F`): true when an entry of the list has the key of the name (`0x5D8490`) or the type of the world object with that name; else the 256 cells of the backpack are searched for an item with that key (`0x4988C1`). The engine asks the names it has noted. A nameless gift, `fillchest_chestQJ_03` of quest 10260, puts key 0 into the original's list and blocks it from then on.

Offen: ein Datensatz nennt seine Stelle nur mit der Marke 3C (`fillchest_chestQJ_03`), die die Engine nicht liest.

### Gegenstände, die ein Skript in die Welt legt

Karte 3607. Ein `CreateObj` ohne 61 und 62 oder mit 8E, dessen Typ ein Gegenstand ist (Kategorie in `Items.pak`), liegt als Bodengegenstand (`Interaction::adopt_item`); Wegweiser mit Bit 22 im ersten Wort des Typs hebt niemand auf (übernommen, `0x43F650`). Er behält den Namen (01) und die Funktion 41, die beim Aufheben läuft (übernommen, `0x558080`, `Take:`). Mit 8E ist er ein Questgegenstand und geht nicht in den Rucksack. Die Bedingung 3A (`hero`, Name) gilt, sobald ein Gegenstand dieses Namens aufgehoben oder erhalten wurde, bis ein `DelNPC` den Namen nimmt. Beleg an den Daten: die Rune `res:17531` nach Quest 44 trägt weder 8E noch 61 und öffnet mit `TeleporterRune43` und 3A die Tore zwischen Lager und Festung. Ein Goldhaufen (5132 bis 5135) bringt beim Aufheben den Preis seines Datensatzes, in den Spieldaten 600 (Wertfunktion der Exe ab `0x5D3BDF`, die nur bei Preis 0 würfelt). Tests `interact_script_item`, `interact_script_gold`. Ältere Spielstände bekommen ihre schon gelegten Gegenstände beim Laden als liegend.

Offen: ein weggelegter oder verkaufter Gegenstand zählt für 3A weiter, und `DelNPC` nimmt ihn nicht aus dem Rucksack; die Funktion 83 (`Use:`) läuft nicht; die Sammelzählung `SetOnCollect` fehlt. Beim Laden eines Stands des Originals geht ein dort schon aufgehobener Skriptgegenstand auch in der Sitzung (`module-savegame.md` "Die Welt").

## Dialoge

Übernommen ("The talk's start", "The dialogue's run", "The window and its buttons", "Other records"), belegt an der Waldelfe, der Dunkelelfe und der Begrüßung (`interact_dialog`):

- Dialog einer Kreatur: 09 von CreateNPC und SetNPCState (neu `Creature::dialog_name`), NPC_TalkTo (71); ohne eigenen der Dialog ihres Typs aus SetRgnDialog (106) für Bürger der Klassen 3, 7, 8, 12, 14, 15 mit einem Bit von `0x1006DCF8` (nur Einträge ohne Region).
- Funktion: `Dialog:<name>`, sonst `<name>`, sonst der Funktionsindex des Dialogeintrags (Typ 40). Sie läuft mit der Kreatur als Sprecher; Text (26) ersetzt die Liste, mit Marke 7C fügt er an; SetButton (60) bis fünf Knöpfe, gezeigt die ersten vier, Beschriftung unter zwei Zeichen fällt weg; PlaySound (104) merkt die Sprachaufnahme; DelDlg (44) nimmt der Kreatur den Dialog. Ohne Text kein Fenster.
- Knopf: schließt das Fenster und führt seine Funktion aus; deren Texte öffnen kein Fenster. Abweichung (vermutet): die Funktion läuft mit dem Sprecher als Kreatur des Zusammenhangs (im Original ohne Kreatur, der Sprecher bleibt aber der des Dialogs), damit DelDlg in Knopffunktionen den Sprecher trifft. Fenster ohne Knöpfe schließt ein Klick oder Enter; Enter wählt sonst den ersten Knopf (vermutet).
- Popup (95): eigenes Gespräch des Helden, Fenster ohne Namen, sobald kein Fenster offen ist. Das Startskript jeder Klasse endet mit dem Popup der Begrüßung; dessen Funktion verlangt den Film des ersten Akts (InfoPlayer 100) und blendet ein (7), dann Text und zwei Knöpfe. Der erste startet die Hilfe (Popup), die über GameActive 0 die Spielzeit anhält (belegt), ihre Knöpfe lassen sie weiterlaufen.
- Bedingung 52 nennt den Skriptbaum der Heldenklasse (belegt an der Begrüßung aller Bäume), 40 fragt das Gefolge (`docs/module-game.md` "Gefolge").
- Die Auslöseflächen der Hilfe (`TT_Kiste` und andere) öffnen ihre Hilfefenster beim Betreten (belegt: die Kistenhilfe neben der Truhe der Waldelfe).
- Fenster (übernommen, "The window's layout", Bild unten): 640 breit, Text in der Breite 624 im Blocksatz, Zeilen zu 25, Texte weiß, Knöpfe grün, unter dem Zeiger gelb, gleichmäßig verteilt, mittig auf (512, 384). Grund schwarz mit Alpha `0x9F` und Farbmarken am Orakel belegt (06.12.2026, `s6-gog` `p06-traum`: gleiche Helligkeit des Grunds; die Überschrift weiß, alles nach `<color=FFFFFF80>` gelb). Texte aus `global.res`: `res:<zahl>` über die Zahl, sonst der Hash des Schlüssels; `<n>` bricht die Zeile, `<colorw=...>` färbt ein Wort, `<color=...>` alles Folgende. Rahmen wie die Tooltips (Stücke 21, 34, 55), kein Bildnis. Offen: die Tipp-Fenster des Tutorials haben im Original ein anderes Layout (Text weiter rechts, links Platz für Bilder).
- Zeichen über Kreaturen mit Dialog (`0x4090D0`, gerufen von `cCreature_render` bei `0x599FC9`; an der Exe gelesen 07.12.2026): Das Symbol des Eintrags (SetIcon 86 oder `+0x48`) wählt Bild und Färbung (Bytetabelle `0x409C7C`, Sprungtabelle `0x409BC8`): 0, 1, 4, 5 sind `NPC_DIALOG_01` ("?!"), `02` ("!"), `05`, `07` in `0xFFFFFF00`, 10, 11, 14, 15 dieselben in `0xFF3F3F3F`, `0x20` bis `0x23` die Händlerbilder, 8 und 13 nichts, übrige `NPC_DIALOG_02` rot. Gezeichnet wird ein Quadrat von -10 bis 10 quer und 20 bis 40 über dem Knochen `Bip01 Head` in Modelleinheiten (`0x40989C` ff.), danach dasselbe Bild addiert mit dem Grauwert `(sin(ms * 0,005) + 1) * 127` (`0x409B34`), je Kreatur um 100 ms mal Kennung versetzt (`0x599FB2`). Gegen `p09-kapelle` sitzt das "?!" der Novizin im selben Abstand über dem Kopf. Nicht gebaut: die Händlersymbole nach den Flags der Kreatur, die Zeichen der Stadtleute mit gehaltener Alt-Taste, und die Bilder `sim_*` auch dort, wo sie das Symbol eines Dialogs sind (`0x40` bis `0x83`: die Engine zeichnet dann nichts). Dass das Quadrat in der Bildebene liegt (1,92 Pixel je Modelleinheit in beiden Richtungen), ist vermutet und passt zu `p09`.
- Die Elfe mit Bogen am Start: im Baum der Waldelfe setzt `QIS_OnEnter1` (Quest 1, beim Start betreten) den Dunkelelfen `res:17442` (Typ 319, Ausrüstung 2111) mit Dialog `auftrag1` an die Stelle `meister10`; `Dialog:auftrag1` zeigt Text, Sprachaufnahme und einen Knopf, dessen Funktion `exit01` ihm den Dialog `auftrag10` gibt, Quest 1 beendet und Quest 10 einrichtet und betritt (belegt). Im Baum der Dunkelelfe steht dort die Elfe `res:17459` (Typ 134) mit demselben Ablauf (belegt).
- Sprachausgabe: offen. Die Namen der Sprachaufnahmen (`SOUND_FX_<Schlüssel>`) stehen nur in der Namenstabelle der Exe (`0x964870`, docs/module-audio.md); ohne diese Zuordnung spielt die Engine nichts. Das Fenster merkt sich die Namen (`DialogWindow::sounds`).
- Sprechblasen: kein Datensatz zeigt Text über einem Kopf (übernommen: InfoPlayer 0 bis 3 gehen an die Meldungszeilen, "The info lines"); über den Köpfen stehen im Original nur die Dialogsymbole. Die Meldungen stehen als Zeilen oben im Bild (8 s, eigene Festlegung).

## Händler

`engine/interact/trade.cpp`. Eine friedliche Kreatur mit der Händlermarke (`Creature::services`, Bit `0x2000`) und ohne Dialog (`talk_of` leer) ist ein Händler (`is_trader`). Klick: hingehen wie beim Gespräch, dann Handel statt Dialogfenster. Das Sortiment (`TradeState`) bekommt als Händlerstufe die Kampfstufe der Kreatur; als Merkmal des Händlers dienen Typ und Zelle seines Zuhauses, damit er auch nach dem Neuanlegen seines Sektors derselbe bleibt (eigene Festlegung). Regeln in docs/module-rules.md, Fenster in docs/module-hud.md.

## Auslöser, Türen, Höhlen

Übernommen (netscript.md "Base triggers", "Order traps"; movement.md "Which cells may be walked on"), Regeln im Kopf von `triggers.h`:

- Türzellen: TriggerPatch (50) bindet Zellen an einen Auslöser; eine solche Zelle ist begehbar, solange der Auslöser offen ist (Bit 0), wenn die Regel der Zelle sie überhaupt zulässt. Das gilt auch für Zellen ohne Türflag (Truhen). Vermutet: Boden und Stockwerk 1 zählen gleich (die Haustür in 50,40 sah das Original auf beiden als zu, das Skript patcht nur Ebene 0).
- Tür öffnen: Objekte der Kategorie 10 mit Auslöser (29); ein Klick schaltet den Auslöser um (gesperrt: nichts), alle Objekte dieses Auslösers spielen Bewegung 170 oder 171. Belegt (`interact_door`): Sector50040Init legt den Auslöser 740 geschlossen an, die Türzelle (3256, 2578) ist zu, der Weg ins Haus endet davor; nach dem Klick auf die Tür 5672 läuft die Seraphim vom Start aus hin, die Tür öffnet sich, die Zelle wird begehbar, der Weg ins Haus (Stockwerk 1) führt hindurch; ein zweiter Klick schließt.
- `SetTriggerState` (49) sets a building state by cell or a trigger state by name.
- `SetObjState` (2, `0x48AE90`) addresses an object by name. If it is absent, the first request for that name (1 to 63 bytes) keeps both the lock and motion settings (`0x48B966` to `0x48BA7C`). `CreateObj` applies the specified settings to the object's own trigger and removes the entry (`0x486BAB` to `0x486CB2`). In quest 2411 the door named `R24NQ11_Tür` uses trigger `519`. The test `interact_deferred_unlock` saves before entering its sector and opens it after loading.
- Auslöseflächen: SetBaseTrigger und DelBaseTrigger je Sektor, TriggerId je Name; beim Betreten jeder Zelle im Laufen (neu `Game::take_entered_cells`) läuft die Fläche der Zelle; ein Teleport löst nichts aus. Teleport (46) ohne Namen trifft den Helden.
- treppe.bin: ein Klick auf eine gespeicherte Zelle schickt den Helden auf ihre Zielzelle (Höhleneingänge, Treppen).
- Teleporter (130): siehe "Wegpunkte".

## Wegpunkte

Karte 3606, an der GOG-Exe gelesen und an den Skripten geprüft (`waypoint_travel`).

- Ein Tor ist eine Auslösefläche (`SetBaseTrigger` `Wegpunkte_*` im Startskript, an Schönblick und Kernland aus genau einer Zelle) mit einer Funktion `OMO-1Wegpunkte_*`: `Teleporter n`, beim ersten Mal dazu `CreateObj` des Tors (Typ 802, im Addon auch 1180).
- Der Befehl `Teleporter` (130, `0x4AE040`) setzt je Zahl das Bit n im Wort des Helden (die Exe liest es bei `+0x578`), hält den Helden an (`0x4AE0F8`) und öffnet selbst das Auswahlfenster: Betriebsart 5, bei einer letzten Zahl über 13 die Betriebsart 6 (Unterwelt). Das Fenster geht also beim Betreten des Tors auf, nicht erst auf einen Klick.
- Das Fenster ist eine Textliste im Fenster `DEFAULT_BUSYDLG` (`0x7208F0` Betriebsart, `0x721ECE` Zeichnen, `0x7218DD` Klick), keine Karte: Titel `UI_PORTAL_TITLE`, dreizehn Zeilen `UI_PORTAL_*` (im Netzwerkspiel eine vierzehnte, die Insel), in der Unterwelt sieben Zeilen `UI_PORTAL_UW_01` bis `07`. Freigeschaltet weiß, unter dem Zeiger `0xFFFFFF80`, sonst `0xFF3F3F3F` und ohne Wirkung.
- Ein Klick auf eine Zeile schickt das Ereignis 22 mit der Kennung (`0x720E3B`), die Exe setzt den Helden dann auf die Zelle am Boden (`EE_USEPORTAL`, `0x6195D1`, Sprungtabelle `0x619B0C`):

| Kennung | Zelle | Kennung | Zelle |
|---|---|---|---|
| 0 Schönblick | 3357, 2459 | 10 östliche Moore | 3291, 1397 |
| 1 Kernland | 2642, 3057 | 11 Magierenklave | 4062, 2508 |
| 2 nördliche Grenzen | 1343, 2239 | 12 Shaddar-Nur | 4625, 2489 |
| 3 Lindwurmpass | 2383, 4160 | 14 | 1778, 1463 |
| 4 westliche Wälder | 1393, 2832 | 15 | 1027, 996 |
| 5 westliches Kernland | 1860, 3496 | 16 | 578, 904 |
| 6 Orkhauptstadt | 3500, 3590 | 17 | 3188, 4537 |
| 7 Königsstadt | 2455, 2010 | 18 | 2098, 552 |
| 8 Kloster der Seraphim | 1395, 1508 | 19 | 1234, 263 |
| 9 östliches Kernland | 3132, 2220 | 20 | 142, 2257 |

Die Kennungen 13 und 27 (Insel, 3251, 2857) gibt es nur im Netzwerkspiel, 21 bis 26 sind leer.

Umsetzung: `interact/portals` hält Ziele und Fenster, `app/portal_view` zeichnet. Die freigeschalteten Kennungen stehen wie bisher im Abschnitt `INTR` des Spielstands. Esc, die Zeile `UI_CANCEL`, ein Klick in die Welt und jede Bewegung des Helden schließen die Liste. Ein Klick auf ein Tor schickt den Helden auf seine Zelle; steht er schon darauf, öffnet er die Liste. Eigene Festlegungen stehen in `abweichungen.md`.

### Stand und Reise-Karte (#3748, 09.12.2026)

Selbst geprüft an der Engine (`waypoint_travel`): Steine werden beim ersten Betreten freigeschaltet (`teleporters()`), stehen im Abschnitt `INTR` des Spielstands, die Liste zeigt immer alle freigeschalteten Ziele der Hauptwelt (die der Unterwelt in der Unterwelt), und von jedem Stein aus geht die Reise zu jedem anderen freigeschalteten. Das heißt: "alle freigeschalteten Steine von jedem Stein aus" gab es schon, auch wie im Original (das Fenster öffnet sich beim Betreten des Tors, `0x4AE040`, siehe oben). Neu ist nur die Wahl auf der Weltkarte.

Einstellung `waypoint_map` (`sacred.ini`, Launcher Reiter Controls "Choose the destination on the world map instead of the list", Vorgabe aus). Mit ihr öffnet das Betreten eines Tors statt der Liste die Weltkarte (`hud::MapScreens::open_stones`, `WorldMapWindow::open_travel`): die freigeschalteten Steine der Hauptwelt stehen mit ihrem Namen (`UI_PORTAL_*`) und dem Zeichen der Weltkarte (Bild 125, größer, unter dem Zeiger gelb) darauf, noch gesperrte blass ohne Namen, oben der Titel `UI_PORTAL_TITLE`. Ein Klick auf einen freigeschalteten Stein reist wie die Zeile der Liste (`Interaction::use_portal`) und schließt die Karte; Esc, das Kreuz und M schließen Karte und Liste ohne Reise. Die Karte lässt sich wie sonst verschieben, die Lupe der linken Taste gibt es weiter, solange der Klick keinen Stein trifft. Die Welt steht, solange die Karte offen ist (wie bei M). Im Original-Modus ist die Einstellung ohne Wirkung, es bleibt bei der Liste des Originals. In der Unterwelt bleibt es bei der Liste: die Zellen der sieben Ziele 14 bis 20 sind Zellen der Unterwelt, die die Abbildung der Weltkarte (`world_map_pixel`) zum Teil in die Bildzeilen der Hauptwelt setzt (gerechnet, nicht am Bild geprüft: Kennung 14 bei Pixel y 973, Kennung 17 bei 2578, die Unterweltzeilen enden bei 768), die Unterweltkarte ist nicht geprüft; offen. Die Steine auf der Karte stehen an der Ankunftszelle der Liste (Tabelle oben), nicht an der Zelle des Tors (wenige Zellen daneben).

Test `waypoint_map_list` (zwei Steine frei: Klick auf einen gesperrten tut nichts, Klick auf Schönblick meldet 0 und reist, Esc schließt ohne Reise, die gewöhnliche Karte wählt nichts), Bild `docs/images/hud-weltkarte-steine.jpg` (`hud_world_map_window` mit `SACRED_HUD_DUMP`). Zum Ausprobieren `tools/try.txt` "wegsteine" (die Skriptzeiten, Laufen, Esc, Teleport, Laufen, sind nicht in einem Fenster ausprobiert, nur das Lesen der Zeile ist geprüft). Die Karte wurde nur im Test mit dem Software-Rasterer gezeichnet, nicht im Spielfenster.

Offen: was die Exe bei einem Klick auf das Tor selbst tut und ob ihr Fenster die Welt sperrt; der Effekt des Tors; die Reise-Karte der Unterwelt; Schnellreise ohne Tor (die Exe kennt sie nicht, die Engine bietet sie nicht an).

## Quests

`QuestJournal` (belegt `interact_dialog`): QuestBook (53) Art 0 Titel, Art 1 Zeile; Questereignisse des Interpreters (betreten, erledigt, verloren, zurückgenommen); QuestKompassPos (63) und QuestKompassObj (64) als Ziel der genannten Quest, ohne Nummer der laufenden (unten). `accepted()` liefert die betretenen Quests in der Reihenfolge ihres Betretens: Waldelfe nach dem ersten Gespräch Quest 1 (erledigt, Titel und vier Zeilen, Kompass auf den Dunkelelfen) und Quest 10 (offen). Das Questbuch-Fenster steht im Paket hud (`module-hud.md` "Questbuch").

Regeln des Eintrags, an der GOG-Exe gelesen (22.12.2026, Karte SAC-3869, Tests `quest_log_entry_rules` und `quest_log_shaddar_nur_goal`):

- Einen Eintrag (`0x174` Byte, Liste bei `+0x424` des Skriptmanagers) legt erst das Betreten an (`0x46C160`, angehängt ab `0x46C2F2`). QuestBook und die Kompassbefehle suchen ihn über die Questnummer (`+0x08`); ohne Eintrag geht der Befehl verloren (`0x4961C1`, `0x49A801`).
- QuestBook (`0x496080`): Art durch zehn teilbar ist der Titel (`+0x24`, `0x4961C6`), sonst kommt die Zeile in den ersten freien von zehn Plätzen ab `+0x28`; sind alle belegt, fällt sie weg (`0x496215`). Wiederholungen belegen einen Platz.
- QuestKompassPos (`0x49A4B0`): der Ort ist ein DefPos-Name (`01`) oder die ersten zwei `0B`. Das `0B` danach ist die Quest, ein zweites `01` nennt eine Variable mit ihrer Nummer. Ohne beides gilt die laufende Quest. Ein unbekannter Name ändert nichts. Der Halbmesser (`+0x20`) ist 1200, außer ein Name beginnt mit `rad:` (kommt in den Skripten nicht vor).
- QuestKompassObj (`0x49AC80`): `01` Kreatur, das letzte `0B` die Quest.
- Bis zum 22.12.2026 las die Engine das dritte `0B` als Halbmesser und überging jeden benannten Ort. Im Baum der Seraphim sind das 1.253 der 2.058 Datensätze von QuestKompassPos, dazu 313 Kompassbefehle in Funktionen ohne eigene Quest: der Kompass blieb dort auf dem alten Ziel.
- Nicht gebaut: ein DefPos mit 0, 0 meint die Stelle bei `+0x76AC` (`0x49A686`, vermutlich der Held). Das kommt nur bei den dynamischen Quests vor, die es ohne Questpool nicht gibt.

Kapitel (selbst gelesen): `SetQuestInfo` (87, `0x4A6EA0`) schreibt sein letztes 0B in `+0x16C` des Eintrags der laufenden Quest (`0x4A6F83`); der Aufbau des Buchs legt Kapitel c + 1 ins Kapitel c und 0 ins erste (`0x6B089C` bis `0x6B08BE`). Dass ein neuer Eintrag das Kapitel der neuesten Hauptquest bekommt (`0x46C160`), ist aus OpenSacred `docs/re/netscript.md` übernommen. Aus Ständen des Originals kommt das Kapitel mit: es steht im Eintrag bei `+0x168` (an den Testständen: Quest 1 Kapitel 0, Quest 9 Kapitel 1).

## Umgesetzte Skriptbefehle (ergänzt die Tabelle in docs/module-flow.md)

Belegt (`progress_script_host`, Seraphim-Sitzung mit angehängtem `Interaction`): 44 von 113 Befehlsarten mit Wirkung, 1.535.092 von 2.203.278 Datensätzen (70 %, vorher 33 Arten und 58 %).

| Typ | Befehl | Umsetzung | Herkunft |
|---|---|---|---|
| 2 | `SetObjState` | 06/07 sperren/entsperren, 0F/10 öffnen/schließen mit Bewegung | übernommen |
| 4, 5 | `SetBaseTrigger`, `DelBaseTrigger` | Auslöseflächen je Sektor | übernommen, belegt (Höhle) |
| 26 | `Text` | Text des Fensters, 7C fügt an | übernommen, belegt |
| 39 | `TriggerId` | Funktion je Flächenname | übernommen, belegt |
| 44 | `DelDlg` | Kreatur verliert den Dialog | übernommen, belegt |
| 46 | `Teleport` | ohne Namen der Held | übernommen, belegt (Höhle) |
| 48, 49, 50 | `CreateTrigger`, `SetTriggerState`, `TriggerPatch` | Auslöser und Türzellen, Gebäudezustand | übernommen, belegt (Tür) |
| 53 | `QuestBook` | Questzustand | belegt |
| 87 | `SetQuestInfo` | Kapitel der laufenden Quest im Questbuch | selbst gelesen |
| 60 | `SetButton` | Knöpfe | übernommen, belegt |
| 63, 64 | `QuestKompassPos`, `QuestKompassObj` | Questziel | übernommen, belegt |
| 71 | `NPC_TalkTo` | Dialog, mit HERO spricht der Held hin | übernommen |
| 78, 107 | `FillChest`, `BalanceSpawnItem` | Inhalt der Behälter | übernommen, belegt |
| 86 | `SetIcon` | Bild des Dialogeintrags | übernommen |
| 93 | `ActObj` | der Host schickt es als `SetObjState` hierher (`module-script.md`) | übernommen |
| 95 | `Popup` | Gespräch des Helden | übernommen, belegt |
| 104 | `PlaySound` | im Fenster gemerkt; den Ton spielt die Anwendung (`module-script.md`) | übernommen |
| 106 | `SetRgnDialog` | Dialog nach Typ (Region 0) | übernommen |
| 130 | `Teleporter` | freischalten und Auswahlfenster | belegt (`waypoint_travel`) |
| 131 | `GameActive` | Spielzeit an und aus | übernommen, belegt |
| 132 | `InfoPlayer` 0 bis 3 | Meldungszeile | übernommen |

## Bilder

Unter `docs/images/`, aufgenommen im Hintergrundmodus über Direct3D 9 in 1920 x 1080 mit dem Testskript, mit ffmpeg auf 1280 Breite verkleinert:

```
sacred.exe -res 1920x1080 -vsync 0 -mute -class 5 -no-logos -no-intro -script "await movie; +500:skip; await game;
  +1000:key enter; +500:key enter; +500:key enter; +300:cell 3442 2698; +3000:shot talk.bmp; +200:key enter;
  +500:cell 3434 2695; +3000:key enter; +500:key enter; +300:walk 3437 2700; +2500:zoom 1.5; +500:shot chest.bmp;
  +100:zoom 1; +200:cell 3432 2697; +2500:key enter; +300:key enter; +300:cell 3432 2697; +4000:key enter;
  +500:shot cave.bmp; quit"
```

| Bild | Zu sehen |
|---|---|
| `interact-dialog-elf.jpg` | Waldelfe am Start: Klick auf den Dunkelelfen, sein Dialog aus dem Skript mit Name, Text und Knopf |
| `interact-chest-loot.jpg` | die Truhe am Start offen (Bewegung 170), ihre zwei Gegenstände mit Schildern am Boden, darüber die Meldungszeile des Akttitels |
| `interact-cave.jpg` | nach dem Klick auf den Höhleneingang: die Heldin in der Höhle (5859, 3851) |

## Vermutet

- Reichweite zum Sprechen 100 Einheiten; Punkt vor der Tür als nächste begehbare Nachbarzelle der Türzelle.
- Boden und Stockwerk 1 teilen sich die Türzellen.
- Knopffunktionen mit dem Sprecher als Kreatur; Enter wählt den ersten Knopf.
- Kategorie- und Typwahl, Stufe und Erzeugung der Behältergegenstände (siehe Behälter); kein Flug der Gegenstände; Achsenfolge der Ruhelage (siehe "Gegenstände am Boden").
- Ein Auslöser ohne CreateTrigger beginnt geschlossen; CreateTrigger ohne Zustandsmarke beginnt geschlossen.
- Schilder liegender Gegenstände ständig sichtbar.

## Offen

- Sprachausgabe der Dialoge (Namenstabelle der Exe), Bildnis im Fenster, Randbilder 21, 34, 55, Bilder der Dialogsymbole.
- Flugbahn des Wurfs und Funkeln liegender Gegenstände; "alles aufheben".
- Zeiger und Blinken der Klickflächen und Verstecke (docs/module-script.md), Zeitgeber (56), Animationsmodus und Warteschlangen (88 bis 91), Dialoge zwischen zwei Kreaturen, Questbits der Kreaturen für Blockwähler 41, Regionen bei SetRgnDialog.
- Speichern der Auslöser, geleerten Behälter, liegenden Gegenstände und des Questzustands (Meilenstein 13).
- Im Mehrspieler öffnet Enter zuerst den Chat (Paket net); ein Dialogfenster schließt dort nur die Maus.
- Türen werden von Kreaturen nicht geöffnet (docs/re/fight.md "Doors in the way": nur Türen, die ein Held bedient hat).

## Integration

Geänderte bestehende Dateien (nur ergänzt, keine Schnittstelle gebrochen; ohne angehängtes `Interaction` verhält sich alles wie bisher):

- `engine/script/interpreter.h/.cpp`: `ScriptHost::dialog_text_append(key, append, ctx)` mit Vorgabe (ruft `dialog_text`); der Interpreter reicht für Text (26) die Marke 7C damit weiter.
- `engine/game/script_host.h/.cpp`: `set_hooks`/`hooks` (neu `engine/game/script_hooks.h`); Dialog-, Quest- und Tonbefehle sowie nicht umgesetzte Weltdatensätze gehen an den Empfänger und zählen dann in `HostStats::handled_ops`; Teleport ohne Namen trifft den Helden (zählt als 46); `remove_dialog` leert den Dialog der Kreatur; `Creature::dialog_name` aus 09; Bedingungen über den Empfänger.
- `engine/game/actors.h`: `Creature::dialog_name`, `WorldObject::pose` und `pose_time`.
- `engine/game/game.h/.cpp`: `take_entered_cells()` (betretene Zellen beim Laufen, höchstens 64 gepuffert), `set_building_state`.
- `engine/game/terrain.h/.cpp`: `DoorQuery` und `set_door_query`; `walkable` fragt sie nach der Zellregel.
- `engine/game/session.h/.cpp`: `set_hooks`/`hooks`.
- `engine/scene/actor_models.h/.cpp`: Bewegungen `activate` (170) und `deactivate` (171).
- `engine/scene/actor_scene.h/.cpp`: Objekte spielen `pose` (am Ende gehalten), `ActorHit` und `hits()` (Bildschirmrahmen je Modell).
- `app/game_shell.cpp`: `Interaction` je Sitzung (vor dem Laden angelegt, vor der Sitzung freigegeben), Klicks über `InteractView` (`app/world_control.cpp`), Enter im Fenster, Pause bei GameActive 0, Überlagerung nach der Welt.
- `tests/test_progress.cpp`: hängt `Interaction` an die Sitzung, damit Auslöser und Dialogtabellen des Startskripts zählen.
- `progress/features.txt`: "NPC dialogs", "Doors, chests and triggers", "Quest state (accepted quests, log, compass goal)" (statt "Quests and quest book"; das Questbuch-Fenster steht unter Interface), "Teleports into caves and dungeons" und neu "Teleporter stones (travel between them)" (statt "Teleporters").
- `README.md`: Stand, Bilder.

Für die Pakete hud und combat: Inventar über `ItemSink` (oben); Beute von Kreaturen kann `Interaction::drop_items` nicht direkt nutzen (privat), ein öffentliches `drop_loot(items, x, y)` wäre der Weg; Klicks auf feindliche Kreaturen ohne Dialog gibt `click_creature` mit false zurück, dann greift der Kampf. `docs/xp-build.md`, Tabelle "Aufbau": Zeile `engine/interact/` (Interaktion, `docs/module-interact.md`), Testliste um `test_interact`.
