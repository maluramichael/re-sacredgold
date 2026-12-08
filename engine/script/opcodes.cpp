#include "script/opcodes.h"

#include <cstdio>

namespace sacred::script {
namespace {

using NS = NameSource;
using H = Handling;

// Kürzel der Herkunft in den Texten: [OS] OpenSacred docs/re/netscript.md (am Code der GOG-Exe gelesen),
// [OH] openheilig formats/generated/script-opcodes-behaviour.md (aus den Daten erschlossen), [D] an den Daten
// geprüft (tests/test_script.cpp oder Probeauswertung), [E] an der GOG-Exe nachgelesen (docs/module-script.md),
// [V] vermutet.
const OpcodeInfo kOps[141] = {
    /*   0 */ {"Ende", NS::Own, H::Flow, "beendet die Funktion, teilt den Fall mit 43 [OS][E]"},
    /*   1 */
    {"CreateNPC", NS::Keyword, H::Host,
     "erzeugt eine Kreatur: 02 Typ, weitere 02 Ausrüstung, 04 Zelle oder DefPos-Name, 03 Richtung, 01 Name, 11 Gruppe "
     "[OS]"},
    /*   2 */ {"SetObjState", NS::Keyword, H::Host, "Zustand eines Objekts (lock, unlock, open, close ...) [OH]"},
    /*   3 */
    {"SetNPCState", NS::Keyword, H::Host, "Zustand einer Kreatur: Dialog (09), Modus-Marken, Gruppe, Besitzer [OS]"},
    /*   4 */ {"SetBaseTrigger", NS::Keyword, H::Host, "Auslösefläche: 01 Name, 0C und 0D Ecken [OS]"},
    /*   5 */ {"DelBaseTrigger", NS::Keyword, H::Host, "entfernt eine Auslösefläche nach Namen [OH]"},
    /*   6 */ {"TalkTo", NS::Keyword, H::NoCase, "kein Fall im Original [E]"},
    /*   7 */ {"EquipNPC", NS::Keyword, H::Host, "rüstet eine Kreatur aus: 01 Name, 02 Gegenstand [OS]"},
    /*   8 */
    {"CreateObj", NS::Keyword, H::Host,
     "erzeugt ein Objekt: 02 Typ, 04 Zelle, 20 Weltpunkt, 03 Richtung, 29 Auslöser, 41 Inhalt; mit 61/62 ohne 8E "
     "Gegenstand an den Helden [OS]"},
    /*   9 */ {"StartScript", NS::Keyword, H::NoCase, "kein Fall im Original [E]"},
    /*  10 */
    {"QuestDone", NS::Keyword, H::Quest,
     "Wächter: beendet die Funktion, wenn die Quest nicht erledigt ist; kommt nicht vor [OS][V]"},
    /*  11 */ {"QuestNotDone", NS::Keyword, H::Quest, "Wächter, Gegenteil von 10; kommt nicht vor [OS][V]"},
    /*  12 */ {"QuestInProgress", NS::Keyword, H::Quest, "Wächter: Quest läuft; kommt nicht vor [OS][V]"},
    /*  13 */ {"QuestNotInProgress", NS::Keyword, H::Quest, "Wächter: Quest läuft nicht; kommt nicht vor [OS][V]"},
    /*  14 */
    {"DeleteFunktionBlock", NS::Keyword, H::Flow,
     "markiert benannte Funktionen als erledigt (dann Ende) oder ohne Operand die laufende [OS]"},
    /*  15 */
    {"ExitQuest", NS::Keyword, H::Quest,
     "beendet eine laufende Quest erfolgreich (OnExit), ohne Operand die der Funktion [OS]"},
    /*  16 */ {"MoveOver", NS::Keyword, H::NoCase, "kein Fall im Original [E]"},
    /*  17 */ {"AddExp", NS::Keyword, H::Host, "Erfahrung für den Helden: 0B Menge [OS][OH]"},
    /*  18 */ {"AddGold", NS::Keyword, H::Host, "Gold für den Helden: 0B Menge, auch negativ [OS][OH]"},
    /*  19 */ {"AddGems", NS::Keyword, H::Host, "kommt nicht vor [OH]"},
    /*  20 */
    {"TriggerQuest", NS::Keyword, H::Quest, "betritt eine eingerichtete Quest: Trigger, dann Logbuch und OnEnter [OS]"},
    /*  21 */ {"SetUpQuest", NS::Keyword, H::Quest, "richtet eine Quest einmal ein: OnSetUp und Trigger [OS]"},
    /*  22 */
    {"CallFunktion", NS::Keyword, H::Call, "ruft eine Funktion nach Namen auf (01, mit +Var()-Ersetzung) [OS]"},
    /*  23 */
    {"DefPos", NS::Keyword, H::Table,
     "benannte Position: 01 Name, bis zu vier 0B (x, y, Radius, Stufe); gleicher Name ersetzt [OS]"},
    /*  24 */
    {"GroupIsDead", NS::Keyword, H::Flow,
     "Wächter: beendet die Funktion, solange ein Mitglied der Gruppe 0B lebt [OS]"},
    /*  25 */
    {"CheckForQuestPool", NS::Keyword, H::Host, "dynamische Quests: ohne Vorlagen wirkungslos (0x490A30) [OS][E]"},
    /*  26 */ {"Text", NS::Keyword, H::Host, "Dialogtext (1E Textschlüssel), zugleich Questabschnitt 'Text:' [OS][OH]"},
    /*  27 */ {"MaxOffen", NS::KeywordOS, H::NoCase, "Questdirektive, kein Fall im Original [OS][E]"},
    /*  28 */ {"Delay", NS::KeywordOS, H::NoCase, "Questdirektive, kein Fall im Original [OS][E]"},
    /*  29 */ {"Rettungsmission", NS::KeywordOS, H::NoCase, "Questdirektive, kein Fall im Original [OS][E]"},
    /*  30 */ {"ToDoBloecke", NS::KeywordOS, H::NoCase, "Questdirektive, kein Fall im Original [OS][E]"},
    /*  31 */ {"Dialog", NS::KeywordOS, H::Template, "Questvorlage, Abschnitt 'Dialog:' (1C, 16 Angebot) [OS]"},
    /*  32 */ {"Belohnungen", NS::KeywordOS, H::Template, "Questvorlage, Abschnitt 'Belohnungen:' (1C 0B 0B) [OS]"},
    /*  33 */ {"HideTmpToDo", NS::KeywordOS, H::Template, "Questvorlage, Abschnitt 'HideTmpToDo:' [OS]"},
    /*  34 */ {"Schatzsuche", NS::KeywordOS, H::NoCase, "Questdirektive, kein Fall im Original [OS][E]"},
    /*  35 */ {"FillRegion", NS::Keyword, H::Host, "füllt das Rechteck 0C-0D, Fall gemeinsam mit 51 [OS][E]"},
    /*  36 */ {"AddHandel", NS::Keyword, H::Host, "ohne Wirkung im Original (0x48E4D0) [E]"},
    /*  37 */ {"SetRG", NS::Keyword, H::Host, "benanntes Rechteck (vier 0B, 01) [E]"},
    /*  38 */ {"UnsetRG", NS::Keyword, H::Host, "nimmt das Rechteck zurück, Funktion wie 37 (0x48F330) [E]"},
    /*  39 */ {"TriggerId", NS::Own, H::Host, "bindet eine Zahl 0B an einen Auslösernamen 01 [OS][OH]"},
    /*  40 */
    {"DialogEintrag", NS::Own, H::Table,
     "80-Byte-Eintrag der Dialogtabelle {-1, Name[64], Funktionsindex, Bild, 0} [OS][D]"},
    /*  41 */
    {"BlockWahl", NS::Own, H::Flow,
     "Blockwähler 1..5 (u16): überspringt bis 42, wenn das Questbit der Kreatur fehlt [OS]"},
    /*  42 */ {"BlockEnde", NS::Own, H::Flow, "Ende eines 41-Blocks, sonst kein Fall [OS][E]"},
    /*  43 */ {"ExitDlg", NS::KeywordOS, H::Flow, "Dialogbefehl: beendet die Funktion [OS]"},
    /*  44 */
    {"DelDlg", NS::KeywordOS, H::Flow, "Dialogbefehl: nimmt der Kreatur den Dialog und beendet die Funktion [OS]"},
    /*  45 */ {"StartPosition", NS::Keyword, H::Host, "Startzelle des Helden: 0B x, 0B y, optional 0B Ebene [OS][OH]"},
    /*  46 */ {"Teleport", NS::Keyword, H::Host, "setzt eine Kreatur sofort an eine Zelle (01, 04) [OS]"},
    /*  47 */ {"Op47", NS::Own, H::Host, "Fall vorhanden, kommt nicht vor [OH][E]"},
    /*  48 */
    {"CreateTrigger", NS::Keyword, H::Host, "Auslöser: 01 Name, 28 Art, Zustandsmarken; immer gefolgt von 50 [OH]"},
    /*  49 */ {"SetTriggerState", NS::Keyword, H::Host, "Zustand eines Auslösers (01 oder 0B, Marken, 04) [OH]"},
    /*  50 */ {"TriggerPatch", NS::Keyword, H::Host, "Zelle eines Auslösers: 01 Name, 2A (x, y, Ebene) [OS][OH]"},
    /*  51 */
    {"FillSector", NS::Keyword, H::Host,
     "Zufallsspawn eines Sektors: 36, 34, 35, 33, bis zu 100 Einträge 19 (Typ, Gewicht, feindlich) [OS]"},
    /*  52 */ {"SetHP", NS::Keyword, H::Host, "Lebenspunkte (01 Kreatur, 0B) [OS]"},
    /*  53 */
    {"QuestBook", NS::Keyword, H::Host, "Logbuchzeile: 0B Quest, 0B Art (0 Titel, 1 Zeile), 01 Textschlüssel [OH]"},
    /*  54 */
    {"LoseQuest", NS::Keyword, H::Quest,
     "beendet eine laufende Quest als verloren (OnLose), ohne Operand die der Funktion [OS]"},
    /*  55 */ {"DelNPC", NS::Keyword, H::Host, "entfernt Kreatur oder Objekt nach Namen (auch DelOBJ) [OS]"},
    /*  56 */ {"SetTimer", NS::Keyword, H::Host, "Zeitgeber: 0B Kennung, 38 Minuten, 01 Funktion [OS]"},
    /*  57 */ {"DelTimer", NS::Keyword, H::Host, "löscht einen Zeitgeber (0B Kennung) [OH]"},
    /*  58 */
    {"IF", NS::Keyword, H::Flow,
     "Bedingung, alle Tags müssen gelten; falsch: weiter bis zum ersten wahren ELSEIF oder ELSE [OS]"},
    /*  59 */ {"ELSE", NS::Keyword, H::Flow, "im Fluss erreicht: überspringt genau einen Datensatz [OS]"},
    /*  60 */ {"SetButton", NS::Keyword, H::Host, "Dialogknopf: 01 Text, 01 Funktion [OS][OH]"},
    /*  61 */ {"ChDlgText", NS::Keyword, H::Host, "kommt nicht vor [OH]"},
    /*  62 */ {"NOP", NS::Keyword, H::NoCase, "ohne Wirkung, kein Fall im Original [OS][E]"},
    /*  63 */ {"QuestKompassPos", NS::Keyword, H::Host, "Questkompass auf eine Zelle [OS]"},
    /*  64 */ {"QuestKompassObj", NS::Keyword, H::Host, "Questkompass auf ein Objekt [OS]"},
    /*  65 */ {"DefNum", NS::Keyword, H::Variable, "wie SetVar, gleicher Fall [E]"},
    /*  66 */
    {"ELSEIF", NS::Keyword, H::Flow, "im Fluss erreicht: weiter hinter den Datensatz nach dem nächsten ELSE [OS]"},
    /*  67 */
    {"SetVar", NS::Keyword, H::Variable,
     "Variable setzen: 01 Name, 0B Wert oder zweites 01 (Wert dieser Variable) [E]"},
    /*  68 */ {"SetVarBit", NS::Keyword, H::Variable, "ODER 1 << (n mod 32) je 0B, legt fehlende Variable an [OS]"},
    /*  69 */
    {"UnsetVarBit", NS::Keyword, H::Variable, "löscht das Bit des letzten 0B, fehlende Variable bleibt fehlend [OS]"},
    /*  70 */ {"SetFocus", NS::Keyword, H::Host, "Blickpunkt (01 Name, hero) [OH]"},
    /*  71 */ {"NPC_TalkTo", NS::Keyword, H::Host, "Kreatur spricht (01, 09) [OH]"},
    /*  72 */ {"NPC_Goto", NS::Keyword, H::Host, "schickt eine Kreatur zu einer Zelle (01, 04 oder 20, 66) [OS]"},
    /*  73 */ {"SetGroupState", NS::Keyword, H::Host, "Zustand einer Gruppe [OS]"},
    /*  74 */ {"GroupGoto", NS::Keyword, H::Host, "schickt eine Gruppe zu einer Zelle (11, 04) [OH]"},
    /*  75 */
    {"IncVar", NS::Keyword, H::Variable,
     "addiert, behält den alten Wert, wenn die Summe kleiner wäre; fehlend: angelegt [OS]"},
    /*  76 */ {"DecVar", NS::Keyword, H::Variable, "subtrahiert, nicht unter 0; fehlend: mit dem Betrag angelegt [E]"},
    /*  77 */ {"UnTriggerQuest", NS::Keyword, H::Quest, "nimmt Bit 4 (betreten) und den Logeintrag zurück [OS]"},
    /*  78 */ {"FillChest", NS::Keyword, H::Host, "Inhalt eines Behälters (53, 02 ...) [OS]"},
    /*  79 */ {"Morph", NS::Keyword, H::Host, "(01 Text, 02 Zahl) [OH]"},
    /*  80 */ {"SetST", NS::Keyword, H::NoCase, "kein Fall im Original [E]"},
    /*  81 */ {"SetGS", NS::Keyword, H::NoCase, "kein Fall im Original [E]"},
    /*  82 */ {"SetWI", NS::Keyword, H::NoCase, "kein Fall im Original [E]"},
    /*  83 */ {"SetRP", NS::Keyword, H::NoCase, "kein Fall im Original [E]"},
    /*  84 */ {"SetRM", NS::Keyword, H::NoCase, "kein Fall im Original [E]"},
    /*  85 */ {"SetCH", NS::Keyword, H::NoCase, "kein Fall im Original [E]"},
    /*  86 */ {"SetIcon", NS::Keyword, H::Host, "Symbol über einer Kreatur (01 Name, 0B Art) [OS]"},
    /*  87 */ {"SetQuestInfo", NS::Keyword, H::Host, "Questart (0B) [OH]"},
    /*  88 */
    {"SetAnimMode", NS::Keyword, H::Host, "Animationsmodus an, Kreaturen sammeln Befehle in Warteschlangen [OS]"},
    /*  89 */ {"SetPlayMode", NS::Keyword, H::Host, "Animationsmodus aus [OS]"},
    /*  90 */ {"Wait", NS::Keyword, H::Host, "Warten in der Warteschlange einer Kreatur (58-5F Bedingung) [OS]"},
    /*  91 */ {"PlayAnim", NS::Keyword, H::Host, "Animation einer Kreatur (01, 0B) [OH]"},
    /*  92 */ {"Attack", NS::Keyword, H::Host, "Angriff zwischen Gruppen oder Kreaturen (11/01) [OS]"},
    /*  93 */ {"ActObj", NS::Keyword, H::Host, "Objekt betätigen (01, 01) [OH]"},
    /*  94 */ {"MouseEvent", NS::Keyword, H::Host, "Klickfläche: 1E Text, 04 Zelle, 41 Funktion [OS]"},
    /*  95 */ {"Popup", NS::Keyword, H::Host, "öffnet einen Dialog nach Namen (01) [OS]"},
    /*  96 */ {"ReplaceSpawn", NS::Keyword, H::Host, "ersetzt Typen späterer Füllungen eines Gebiets (69, 02 02) [OS]"},
    /*  97 */ {"SetMapIcon", NS::Keyword, H::Host, "Kartensymbol (0B 0B 0B) [OH]"},
    /*  98 */ {"SecInfo", NS::Keyword, H::Host, "kommt nicht vor [OH]"},
    /*  99 */ {"Partikel", NS::Keyword, H::Host, "Partikeleffekt oder Bildschirmtext mit Farbe [OH]"},
    /* 100 */ {"SpawnValues", NS::Keyword, H::Host, "Dichte und Stufen eines Sektors: drei 0B [OS]"},
    /* 101 */ {"Toete_NPC", NS::KeywordOS, H::NoCase, "Questdirektive, kein Fall im Original [OS][E]"},
    /* 102 */ {"Begleite", NS::KeywordOS, H::NoCase, "Questdirektive, kein Fall im Original [OS][E]"},
    /* 103 */ {"SetCV", NS::Keyword, H::Host, "Grundwert einer Kreatur (01 Name, 0B Nummer, 0B Wert) [OS]"},
    /* 104 */ {"PlaySound", NS::Keyword, H::Host, "Ton nach Namen (01) [OS]"},
    /* 105 */ {"RndVar", NS::Keyword, H::Variable, "Variable = rand() % (hoch - tief + 1) + tief [OS]"},
    /* 106 */ {"SetRgnDialog", NS::Keyword, H::Host, "Tabelle Dialognummer zu Name (02, 09) [OH]"},
    /* 107 */ {"BalanceSpawnItem", NS::Keyword, H::Host, "acht 0B [OH]"},
    /* 108 */ {"AddPoolPos", NS::Keyword, H::Host, "Zelle in einen benannten Pool (01, 0B, 0B) [OS][E]"},
    /* 109 */ {"GetPoolPos", NS::Keyword, H::Host, "Zelle aus einem Pool als DefPos (01 Pool, 01 Ziel) [E]"},
    /* 110 */ {"RenPos", NS::Keyword, H::Host, "kommt nicht vor [OH]"},
    /* 111 */ {"ToBegin", NS::KeywordOS, H::Flow, "Dialogbefehl: startet die Funktion von vorn [OS]"},
    /* 112 */ {"AddPoolRgn", NS::Keyword, H::Host, "Fläche in einen Pool (01, sechs 0B) [E]"},
    /* 113 */ {"GetPoolRgn", NS::Keyword, H::Host, "Fläche aus einem Pool (01 Pool, bis zu drei Ziele) [E]"},
    /* 114 */ {"Waffenpool", NS::Keyword, H::Host, "Gegenstand in einen Waffenpool (0B Pool, 02 Gegenstand) [OS]"},
    /* 115 */ {"MakeGroup", NS::Keyword, H::Host, "Ausrüstungsregel für FillSector-Kreaturen [OS]"},
    /* 116 */ {"RegionChange", NS::Keyword, H::Host, "Kreaturen und Objekte eines Gebiets tauschen den Typ [OS]"},
    /* 117 */ {"ActivateQuest", NS::Keyword, H::Host, "aktive Quest für den Kompass (0B) [E]"},
    /* 118 */ {"SetClientVars", NS::Keyword, H::Template, "Questvorlage, Beginn der Kette [OS][OH]"},
    /* 119 */ {"GetClientVars", NS::Keyword, H::Host, "Werte einer dynamischen Quest, wirkungslos (01 ...) [OS][E]"},
    /* 120 */ {"GameEnd", NS::Keyword, H::Host, "Spielende, Film (0B) [OH]"},
    /* 121 */ {"AutoSave", NS::Keyword, H::Host, "automatisches Speichern (1D) [OH]"},
    /* 122 */
    {"SolveTime", NS::KeywordOS, H::Template, "Questvorlage, Abschnitt 'SolveTime:' (1C, 38 Minuten) [OS][D]"},
    /* 123 */ {"Strafen", NS::KeywordOS, H::Template, "Questvorlage, Abschnitt 'Strafen:' (1C 0B 0B) [OS][D]"},
    /* 124 */ {"RegionFrei", NS::Keyword, H::Host, "Gebiet 0B ist befriedet [OS][E]"},
    /* 125 */ {"Gewinn", NS::Keyword, H::Host, "Belohnung (drei 0B) [OS]"},
    /* 126 */ {"RejectQuest", NS::Keyword, H::Host, "Spruch des Helden beim Ablehnen [OS][E]"},
    /* 127 */ {"PlayMusic", NS::Keyword, H::Host, "Musik (01, 0B) [OS]"},
    /* 128 */ {"PlayJingle", NS::Keyword, H::Host, "kurze Musik (01) [OH]"},
    /* 129 */ {"SetScriptSoundControle", NS::Keyword, H::Host, "Tonsteuerung (0B) [OH]"},
    /* 130 */ {"Teleporter", NS::Keyword, H::Host, "Teleporter freischalten (0B) [OH]"},
    /* 131 */ {"GameActive", NS::Keyword, H::Host, "Simulation anhalten (0) oder fortsetzen (1) [OH]"},
    /* 132 */ {"InfoPlayer", NS::Keyword, H::Host, "Meldung an den Spieler (0B Art, 01 Text) [OH]"},
    /* 133 */ {"GetPoolPosition", NS::Keyword, H::Host, "Orte aus Pools je Richtung (01, 04, 92) [E]"},
    /* 134 */ {"SetCinemaMode", NS::Keyword, H::Host, "Kinobalken [OH]"},
    /* 135 */ {"SetOnKill", NS::Keyword, H::Host, "Funktion beim Tod einer Kreatur (02, 0B, 05) [OS]"},
    /* 136 */ {"SetOnCollect", NS::Keyword, H::Host, "Funktion beim Aufheben (02, 0B, 41) [OS]"},
    /* 137 */ {"SetDrop", NS::Keyword, H::Host, "Beute: Kreaturtyp, Chance in Prozent, Gegenstandstyp (02 0B 02) [OS]"},
    /* 138 */ {"GiveStat", NS::Keyword, H::Host, "Attribut (0B) [OH]"},
    /* 139 */ {"GiveSkill", NS::Keyword, H::Host, "Fertigkeit (0B) [OH]"},
    /* 140 */ {"MachVersteck", NS::Keyword, H::Host, "Versteck (vier 01) [OH]"},
};

const OpcodeInfo kUnknown = {"?", NS::Own, H::NoCase, "außerhalb der Sprungtabelle des Originals"};

}  // namespace

const OpcodeInfo& opcode_info(uint16_t op) {
    return op <= 140 ? kOps[op] : kUnknown;
}

const char* opcode_name(uint16_t op) {
    if (op <= 140) return kOps[op].name;
    static char buf[16];
    std::snprintf(buf, sizeof(buf), "Op%u", static_cast<unsigned>(op));
    return buf;
}

bool original_has_case(uint16_t op) {
    if (op > 140) return false;
    switch (op) {
        case 6:
        case 9:
        case 16:
        case 27:
        case 28:
        case 29:
        case 30:
        case 34:
        case 42:
        case 62:
        case 80:
        case 81:
        case 82:
        case 83:
        case 84:
        case 85:
        case 101:
        case 102:
            return false;
        default:
            return true;
    }
}

}  // namespace sacred::script
