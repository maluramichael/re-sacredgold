// Skriptbefehle: Questauswahl, Händler, Questbits des Helden und der Spruch beim Ablehnen (docs/module-script.md
// "Questauswahl, Händler, Questbits und Waffenpools"). Quellen: OpenSacred docs/re/netscript.md ("Quests", "Variables
// and groups") und sound.md ("REJECTNQ"), dort am Code der GOG-Exe gelesen; die Bedingung 9C und das Questbit
// (0x4987B0, 0x424D50) hier selbst gelesen.
#include <cctype>
#include <cstdio>

#include "game/script_host.h"

namespace sacred::game {
namespace {

using script::Operand;
using script::Record;

bool is_name(const std::string& s, const char* want) {
    size_t i = 0;
    for (; i < s.size() && want[i]; ++i)
        if (std::tolower(static_cast<unsigned char>(s[i])) != std::tolower(static_cast<unsigned char>(want[i])))
            return false;
    return i == s.size() && want[i] == 0;
}

constexpr int kQBits = 160;  // Bits je Schwierigkeit (0x424D50 lehnt ab 0xA0 ab)

}  // namespace

bool GameScriptHost::hero_qbit(int bit) const {
    return bit >= 0 && bit < kQBits && world_.hero_qbits.count(difficulty_ * kQBits + bit) != 0;
}

bool GameScriptHost::ops_quests(const Record& r, const script::CallContext& ctx) {
    (void)ctx;
    switch (r.op) {
        case 25:  // CheckForQuestPool (0x490A30): Vorlage nach Name (01) oder Nummer (0B)
            // Die Suche (0x46EDD0) findet ohne Vorlage nichts und ändert nichts. Mit Vorlagen, die nur ein Mod liefern
            // kann, wählt das Original Auftraggeber aus; das ist nicht umgesetzt.
            if (!r.find(0x01) && !r.find(0x0B)) return false;
            ++stats_.quest_pool_checks;
            return quest_templates_ == 0;
        case 36: {  // AddHandel (0x48E4D0): die Kreatur dieses Namens oder der Held, nichts wird geschrieben
            const Operand* n = r.find(0x01);
            return n && (is_name(n->s, "hero") || pop_.find_creature(n->s));
        }
        case 68:  // SetVarBit "HeroQBit" (0x424DA0): Questbit des Helden
        case 69:  // UnsetVarBit "HeroQBit"
            return hero_qbit_record(r);
        case 119:  // GetClientVars (0x490500): Werte der dynamischen Quest der Kreatur in die genannten Variablen
            // Kreaturen tragen eine dynamische Quest nur, wenn eine Vorlage ihre Auftraggeber gemacht hat (+0x94 nicht
            // -1); die Funktionen dazu (DQTrgRegion<n>) läuft das Original nie. Es gibt also nichts zu schreiben.
            if (!r.find(0x01)) return false;
            ++stats_.client_var_reads;
            return true;
        case 126:  // RejectQuest (0x47603D, 0x696060): ein Spruch des Helden, die Operanden zählen nicht
            return reject_quest();
        default:
            return false;
    }
}

bool GameScriptHost::hero_qbit_record(const Record& r) {
    const Operand* name = r.find(0x01);
    const Operand* bit = r.find_last(0x0B);
    if (!name || !bit || !is_name(name->s, "HeroQBit") || bit->named || bit->v[0] < 0 || bit->v[0] >= kQBits)
        return false;
    // Ein zweites 01 (Kreatur oder Variable) kommt in keinem Baum vor.
    const int32_t key = difficulty_ * kQBits + bit->v[0];
    if (r.op == 68)
        world_.hero_qbits.insert(key);
    else
        world_.hero_qbits.erase(key);
    return true;
}

bool GameScriptHost::reject_quest() {
    // 0x696060: rand() % 11 über REJECTNQ<KLASSE>01 bis 11 für die sechs Klassen mit Zeilen im Ton; Zwerg und Dämonin
    // (deren Zeilen in der Tabelle stehen) sagen nichts. Ob die Sprachqualität (+0x82, "SOUNDQUALITY") 0 ist und die
    // Zeile dann ausfällt, kennt die Engine nicht (vermutet: Sprache immer an).
    static const char* const kVoice[] = {"SERA", "GLAD", "MAGE", "DELF", "HELF", "VAMP"};
    if (hero_class_ < 1 || hero_class_ > 6) return false;
    char name[40];
    std::snprintf(name, sizeof name, "SOUND_FX_REJECTNQ%s%02d", kVoice[hero_class_ - 1], int(random() % 11) + 1);
    last_reject_ = name;
    sounds_.push_back(last_reject_);
    ++stats_.sounds;
    ++stats_.rejects;
    return true;
}

}  // namespace sacred::game
