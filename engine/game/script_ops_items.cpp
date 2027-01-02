// Skriptbefehle: Gegenstände, Belohnungen und Kartenzeichen (docs/module-script.md). MouseEvent, MachVersteck,
// Gewinn, GiveStat und GiveSkill brauchen Interaktion, Held oder Variablen und stehen in interact/item_records.cpp.
#include <algorithm>
#include <cctype>

#include "game/combat.h"
#include "game/script_host.h"

namespace sacred::game {
namespace {

// 0x426610: Items.pak-Kategorie 2, 3 oder 32 ist eine Kreatur.
bool is_creature_category(uint8_t c) {
    return c == 2 || c == 3 || c == 32;
}

bool is_hero_name(const std::string& s) {
    return s.size() == 4 && std::tolower(static_cast<unsigned char>(s[0])) == 'h' &&
           std::tolower(static_cast<unsigned char>(s[1])) == 'e' &&
           std::tolower(static_cast<unsigned char>(s[2])) == 'r' &&
           std::tolower(static_cast<unsigned char>(s[3])) == 'o';
}

// SetOnKill (135, 0x4AF190) und SetOnCollect (136, 0x4AF8C0): 02 Typ, 0B Zahl, 05 oder 41 Funktion. Ein
// vorhandener Typ bekommt die neue Zahl (0 nimmt ihn heraus) und den neuen Namen, ein neuer braucht einen Namen.
bool set_counter(std::vector<CountEntry>& list, const script::Record& r) {
    const script::Operand* t = r.find(0x02);
    const script::Operand* n = r.find(0x0B);
    if (!t || !n) return false;
    std::string function;
    for (const script::Operand& o : r.operands)
        if (o.tag == 0x05 || o.tag == 0x41) function = o.s.substr(0, 63);
    const auto it = std::find_if(list.begin(), list.end(), [t](const CountEntry& e) { return e.type == t->v[0]; });
    if (it != list.end()) {
        if (n->v[0] == 0) {
            list.erase(it);
            return true;
        }
        it->left = it->asked = n->v[0];
        if (!function.empty()) it->function = function;
        return true;
    }
    if (n->v[0] == 0 || function.empty()) return false;
    list.push_back({t->v[0], n->v[0], n->v[0], function});
    return true;
}

// Ein Schritt des Zählers für type: true, wenn es einen gibt; function ist gesetzt, wenn er damit voll ist.
bool step(std::vector<CountEntry>& list, int32_t type, bool item, std::vector<CountNotice>& notices,
          std::string& function) {
    const auto it = std::find_if(list.begin(), list.end(), [type](const CountEntry& e) { return e.type == type; });
    if (it == list.end()) return false;
    --it->left;
    notices.push_back({type, it->asked - it->left, it->asked, item, {}});
    if (it->left <= 0) {
        function = it->function;
        list.erase(it);
    }
    return true;
}

}  // namespace

std::string GameScriptHost::count_kill(int32_t type) {
    std::string function;
    step(items_.on_kill, type, false, notices_, function);
    return function;
}

bool GameScriptHost::count_collect(int32_t item, std::string& function) {
    // 0x4AAB2D: erst bekommt jeder Eintrag, dessen Typ eine Kreatur ist, den Gegenstand ihres SetDrop.
    for (CountEntry& e : items_.on_collect) {
        if (!is_creature_category(types_.get(e.type).category)) continue;
        if (const ScriptDrop* d = drop_of(e.type)) e.type = d->item;
    }
    return step(items_.on_collect, item, true, notices_, function);
}

const ScriptDrop* GameScriptHost::drop_of(int32_t creature) const {
    for (const ScriptDrop& d : items_.drops)
        if (d.creature == creature) return &d;
    return nullptr;
}

void GameScriptHost::notify(const std::string& text_key) {
    CountNotice line;
    line.text = text_key;
    notices_.push_back(std::move(line));
}

std::vector<CountNotice> GameScriptHost::take_count_notices() {
    std::vector<CountNotice> r;
    r.swap(notices_);
    return r;
}

bool GameScriptHost::ops_items(const script::Record& r, const script::CallContext& ctx) {
    (void)ctx;
    switch (r.op) {
        case 114: {  // Waffenpool (0x475F1A): der letzte Gegenstand (02) kommt in den Pool 0 bis 254 (0B), Doppelte
                     // bleiben
            const script::Operand* pool = r.find(0x0B);
            const script::Operand* item = r.find_last(0x02);
            if (!pool || pool->named || !item || pool->v[0] < 0 || pool->v[0] > 254) return false;
            if (weapon_pools_.size() <= size_t(pool->v[0])) weapon_pools_.resize(size_t(pool->v[0]) + 1);
            weapon_pools_[size_t(pool->v[0])].push_back(uint32_t(item->v[0]));
            return true;
        }
        case 135:
            return set_counter(items_.on_kill, r);
        case 136:
            return set_counter(items_.on_collect, r);
        case 137: {  // SetDrop (0x4AFFF0): zwei 02 (Kreatur und Gegenstand, in beliebiger Folge), 0B Chance
            int32_t type[2] = {0, 0};
            int n = 0;
            for (const script::Operand& o : r.operands)
                if (o.tag == 0x02 && n < 2) type[n++] = o.v[0];
            const script::Operand* chance = r.find(0x0B);
            if (!n || !chance) return false;
            if (n == 2 && is_creature_category(types_.get(type[1]).category) &&
                !is_creature_category(types_.get(type[0]).category))
                std::swap(type[0], type[1]);
            std::vector<ScriptDrop>& list = items_.drops;
            const auto it =
                std::find_if(list.begin(), list.end(), [&type](const ScriptDrop& d) { return d.creature == type[0]; });
            if (it != list.end()) {
                if (chance->v[0] == 0) {
                    *it = list.back();  // 0x4B0262: der letzte rückt an seine Stelle
                    list.pop_back();
                } else {
                    it->chance = chance->v[0];
                    if (n == 2) it->item = type[1];
                }
                return true;
            }
            if (n < 2) return false;
            list.push_back({type[0], type[1], chance->v[0]});  // auch mit Chance 0 (0x4B01D7)
            return true;
        }
        case 97: {  // SetMapIcon (0x4A81F0): Zelle und bis zu zwei Zahlen, mit Text und vier Zahlen ein Ortsname
            int32_t v[4] = {0, 0, 0, 0};
            int n = 0;
            for (const script::Operand& o : r.operands)
                if (o.tag == 0x0B && n < 4) v[n++] = o.v[0];
            if (n < 2) return false;
            MapIcon m{v[0], v[1], v[2], v[3], std::string()};
            const script::Operand* text = r.find(0x01);
            if (text && n == 4) m.text = text->s;
            items_.map_icons.push_back(m);
            return true;
        }
        case 103: {  // SetCV (0x48DF30): 01 Kreatur, 0B Grundwert 0..5, 0B Wert 0..100
            const script::Operand* name = r.find(0x01);
            int32_t v[2] = {0, 0};
            int n = 0;
            for (const script::Operand& o : r.operands)
                if (o.tag == 0x0B && n < 2) v[n++] = o.v[0];
            // Die Attribute des Helden bleiben (kein Datensatz nennt ihn).
            if (!name || n < 2 || v[0] < 0 || v[0] > 5 || is_hero_name(name->s)) return false;
            const Creature* c = pop_.find_creature(name->s);
            if (!c) return false;
            auto base = items_.base_values.find(c->id);
            if (base == items_.base_values.end())
                base = items_.base_values.insert({c->id, {{-1, -1, -1, -1, -1, -1}}}).first;
            base->second[size_t(v[0])] = int16_t(std::clamp(v[1], 0, 100));
            // Ohne Kampfzustand rechnet ihn der Kampf beim ersten Mal gleich mit den neuen Werten.
            if (combat_) combat_->refresh_block(c->id);
            return true;
        }
        default:
            return false;
    }
}

}  // namespace sacred::game
