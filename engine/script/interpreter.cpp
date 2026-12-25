#include "script/interpreter.h"

#include <utility>

#include "script/opcodes.h"

namespace sacred::script {
namespace {

// Tags, deren Zeichenketten der Leser über ConstructVar erweitert (docs/re/netscript.md "Strings built as they run").
bool expands(uint8_t tag) {
    switch (tag) {
        case 0x01:
        case 0x29:
        case 0x63:
        case 0x68:
        case 0x69:
        case 0x6A:
        case 0x9D:
        case 0x1E:
            return true;
        default:
            return false;
    }
}

// Variablennamen hält das Original in 32 Byte (Einträge zu 0x24 Byte: name[32], i32 Wert).
std::string var_key(const std::string& name) {
    return name.size() > 31 ? name.substr(0, 31) : name;
}

}  // namespace

Interpreter::Interpreter(const ScriptTree& tree, ScriptHost& host) : tree_(tree), host_(host) {
    const Vectoren& v = tree_.vectoren();
    v.build_index();
    quest_flags_.assign(v.quests.size(), 0);
    for (size_t i = 1; i < v.quests.size(); ++i) quest_by_id_.emplace(int32_t(v.quests[i].id), int(i));
    done_.assign(v.functions.size(), 0);
}

// ---------------------------------------------------------------------------------------------------------------
// Variablen

// Suche ohne Rücksicht auf Groß- und Kleinschreibung und bei gleicher Länge (0x859690 und Längenvergleich),
// hier über einen Index der kleingeschriebenen Namen.
ScriptVariable* Interpreter::find_var(const std::string& name) {
    auto it = var_index_.find(ascii_lower(var_key(name)));
    return it == var_index_.end() ? nullptr : &vars_[it->second];
}

const ScriptVariable* Interpreter::find_var(const std::string& name) const {
    auto it = var_index_.find(ascii_lower(var_key(name)));
    return it == var_index_.end() ? nullptr : &vars_[it->second];
}

void Interpreter::add_var(const std::string& name, int32_t value) {
    var_index_.emplace(ascii_lower(var_key(name)), vars_.size());
    vars_.push_back({var_key(name), value});
}

Interpreter::StateSnapshot Interpreter::snapshot() const {
    StateSnapshot s;
    s.vars = vars_;
    s.quest_flags = quest_flags_;
    s.done = done_;
    s.defpos = defpos_;
    s.dialogs = dialogs_;
    return s;
}

bool Interpreter::restore(StateSnapshot s) {
    if (s.quest_flags.size() != quest_flags_.size() || s.done.size() != done_.size()) return false;
    vars_.clear();
    var_index_.clear();
    for (const ScriptVariable& v : s.vars) {
        if (var_index_.count(ascii_lower(var_key(v.name)))) continue;  // doppelte Namen: der erste gilt
        add_var(v.name, v.value);
        vars_.back().value = v.value;
    }
    quest_flags_ = std::move(s.quest_flags);
    done_ = std::move(s.done);
    defpos_.clear();
    defpos_index_.clear();
    for (const DefPosEntry& e : s.defpos) {
        const std::string key = ascii_lower(e.name);
        if (defpos_index_.count(key)) {
            defpos_[defpos_index_[key]] = e;
            continue;
        }
        defpos_index_.emplace(key, defpos_.size());
        defpos_.push_back(e);
    }
    dialogs_ = std::move(s.dialogs);
    top_depth_ = 0;
    steps_in_run_ = 0;
    return true;
}

bool Interpreter::get_var(const std::string& name, int32_t& value) const {
    const ScriptVariable* v = find_var(name);
    if (!v) return false;
    value = v->value;
    return true;
}

void Interpreter::set_var(const std::string& name, int32_t value) {
    if (ScriptVariable* v = find_var(name)) {
        v->value = value;
        return;
    }
    add_var(name, value);
}

std::string Interpreter::expand(const std::string& s) const {
    if (s.find('+') == std::string::npos) return s;
    std::string out;
    size_t i = 0;
    while (i < s.size()) {
        if (s[i] == '+' && istarts_with(s.substr(i + 1), "Var(")) {
            const size_t close = s.find(')', i + 5);
            if (close != std::string::npos) {
                int32_t v = 0;  // fehlende Variable: 0 (vermutet)
                get_var(s.substr(i + 5, close - i - 5), v);
                out += std::to_string(v);
                i = close + 1;
                continue;
            }
        }
        out += s[i++];
    }
    return out;
}

int32_t Interpreter::number(const Operand& op) const {
    int32_t v = op.count ? op.v[0] : 0;
    if (op.named) {
        int32_t x = 0;  // nicht gefundener Name: 0 (vermutet; das Original liest dann weitere Bytes)
        get_var(op.s, x);
        return x;
    }
    if (op.kind == TagKind::Expr && op.has_s2) get_var(expand(op.s2), v);
    return v;
}

ScriptPosition Interpreter::position(const Operand& op) {
    ScriptPosition p;
    if (op.tag == 0x20) {
        p.valid = op.count == 3;
        p.world_point = true;
        p.x = op.v[0];
        p.y = op.v[1];
        p.layer = op.v[2];
        return p;
    }
    if (!op.named) {
        p.valid = op.count == 3;
        p.x = op.v[0];
        p.y = op.v[1];
        p.layer = op.v[2];
        return p;
    }
    p.name = op.s;
    if (istarts_with(op.s, "CPOS:")) {
        p.valid = host_.creature_position(op.s, p);
        p.name = op.s;
        return p;
    }
    const DefPosEntry* e = find_defpos(op.s);
    if (e && e->count < 2 && !e->alias.empty()) e = find_defpos(e->alias);
    if (e && e->count >= 2) {
        p.valid = true;
        p.from_defpos = true;
        p.x = e->v[0];
        p.y = e->v[1];
        p.radius = e->count > 2 ? e->v[2] : 0;
        p.layer = e->count > 3 && e->v[3] > 0 ? e->v[3] : 0;  // vierte Zahl, unter 0 wird 0 (0x472BC0)
    }
    return p;
}

const Interpreter::DefPosEntry* Interpreter::find_defpos(const std::string& name) const {
    auto it = defpos_index_.find(ascii_lower(name));
    return it == defpos_index_.end() ? nullptr : &defpos_[it->second];
}

bool Interpreter::function_done(int index) const {
    return index > 0 && size_t(index) < done_.size() && done_[size_t(index)] != 0;
}

// ---------------------------------------------------------------------------------------------------------------
// Quests

int Interpreter::quest_index(int32_t id) const {
    auto it = quest_by_id_.find(id);
    return it == quest_by_id_.end() ? -1 : it->second;
}

uint32_t Interpreter::quest_flags(int32_t id) const {
    const int qi = quest_index(id);
    return qi < 0 ? 0 : quest_flags_[size_t(qi)];
}

int Interpreter::section_function(int32_t id, const char* prefix) const {
    // Wie der Lader 0x465690: Abschnittsfunktionen nach Namen "QIS_<Abschnitt><n>" suchen.
    return tree_.vectoren().find_function(std::string(prefix) + std::to_string(id));
}

void Interpreter::set_up_quest(int32_t id, const CallContext& ctx) {
    const int qi = quest_index(id);
    if (qi < 0) return;
    uint32_t& fl = quest_flags_[size_t(qi)];
    if (fl & kQuestSetUp) return;  // nur einmal
    fl |= kQuestSetUp | kQuestSettingUp;
    const int setup = section_function(id, "QIS_OnSetUp");
    if (setup > 0) run_function(setup, ctx);
    const int trig = section_function(id, "QIS_Trigger");
    if (trig > 0) run_function(trig, ctx);  // Antwort ohne Bedeutung
    quest_flags_[size_t(qi)] &= ~uint32_t(kQuestSettingUp);
}

void Interpreter::trigger_quest(int32_t id, const CallContext& ctx) {
    const int qi = quest_index(id);
    if (qi < 0 || !(quest_flags_[size_t(qi)] & kQuestSetUp)) return;
    const int trig = section_function(id, "QIS_Trigger");
    const bool ran = trig > 0 ? run_function(trig, ctx) : true;  // fehlender Trigger: gilt als durchgelaufen (vermutet)
    if (!ran || (quest_flags_[size_t(qi)] & kQuestEntered)) return;
    host_.quest_event(id, QuestEvent::Entered);
    quest_flags_[size_t(qi)] |= kQuestEntered;
    const int enter = section_function(id, "QIS_OnEnter");
    if (enter > 0) run_function(enter, ctx);
}

void Interpreter::end_quest(int32_t id, bool lost, const CallContext& ctx) {
    const int qi = quest_index(id);
    if (qi < 0) return;
    const uint32_t fl = quest_flags_[size_t(qi)];
    if (!(fl & kQuestEntered) || (fl & kQuestFinished)) return;
    const int fn = section_function(id, lost ? "QIS_OnLose" : "QIS_OnExit");
    if (fn > 0) run_function(fn, ctx);
    quest_flags_[size_t(qi)] |= kQuestFinished;
    host_.quest_event(id, lost ? QuestEvent::Lost : QuestEvent::Finished);
}

void Interpreter::untrigger_quest(int32_t id) {
    const int qi = quest_index(id);
    if (qi < 0) return;
    quest_flags_[size_t(qi)] &= ~uint32_t(kQuestEntered);
    host_.quest_event(id, QuestEvent::Untriggered);
}

void Interpreter::op_end_quests(const Record& r, bool lost, const CallContext& ctx) {
    // 0x48EE20: jeder Operand nennt eine Quest per Nummer (0B) oder Namen (01); keiner gefunden: die Quest der
    // Funktion.
    bool any = false;
    const Vectoren& v = tree_.vectoren();
    for (const Operand& o : r.operands) {
        int32_t id = -1;
        if (o.tag == 0x0B) {
            id = number(o);
            if (quest_index(id) <= 0) id = -1;
        } else if (o.tag == 0x01) {
            for (size_t i = 1; i < v.quests.size(); ++i)
                if (iequals(v.quests[i].name, o.s)) {
                    id = int32_t(v.quests[i].id);
                    break;
                }
        }
        if (id >= 0) {
            any = true;
            end_quest(id, lost, ctx);
        }
    }
    if (!any && ctx.quest >= 0) end_quest(ctx.quest, lost, ctx);
}

// ---------------------------------------------------------------------------------------------------------------
// Ablauf

bool Interpreter::refuse_name(const std::string& name) const {
    // 0x46BB72-0x46BC0A: Funktionen der dynamischen Quests laufen nie.
    if (istarts_with(name, "InitRg") &&
        (name.find("Pools") != std::string::npos || name.find("(DQ_Quest)") != std::string::npos))
        return true;
    return istarts_with(name, "DQTrgRegion") || istarts_with(name, "DQStartRegion");
}

bool Interpreter::run_function(const std::string& name, const CallContext& caller) {
    const int idx = tree_.vectoren().find_function(expand(name));
    if (idx < 0) {
        ++stats_.missing_function;
        return false;
    }
    return run_function(idx, caller);
}

bool Interpreter::run_function(int index, const CallContext& caller) {
    const Vectoren& v = tree_.vectoren();
    if (index <= 0 || size_t(index) >= v.functions.size()) return false;
    if (caller.depth >= kMaxCallDepth) {
        ++stats_.depth_limit;
        return false;
    }
    const FunctionBlock& f = v.functions[size_t(index)];
    if (done_[size_t(index)] || refuse_name(f.name)) {
        ++stats_.refused;
        return false;
    }
    if (f.quest >= 0) {
        const int qi = quest_index(f.quest);
        if (qi < 0 || !(quest_flags_[size_t(qi)] & kQuestSetUp)) {
            ++stats_.refused;
            return false;
        }
    }
    if (caller.depth == 0) steps_in_run_ = 0;
    CallContext ctx;
    ctx.function = index;
    ctx.quest = f.quest;
    ctx.creature = caller.creature;
    ctx.depth = caller.depth + 1;
    return walk(tree_.function_code(index), ctx);
}

bool Interpreter::run_stream(ByteView code, const CallContext& ctx) {
    if (ctx.depth == 0) steps_in_run_ = 0;
    CallContext c = ctx;
    c.depth = ctx.depth + 1;
    return walk(code, c);
}

void Interpreter::run_start_script() {
    CallContext ctx;
    run_stream(tree_.start(), ctx);
    run_stream(tree_.quest(), ctx);
}

bool Interpreter::walk(ByteView code, const CallContext& ctx) {
    Frame f;
    f.code = code;
    f.ctx = ctx;
    Record rec;
    uint16_t op = 0, len = 0;
    while (f.cursor < code.size) {
        if (steps_in_run_ >= step_limit_) {
            if (steps_in_run_ == step_limit_) {
                ++stats_.step_limit;
                ++steps_in_run_;
            }
            return false;
        }
        ++steps_in_run_;
        if (!peek_header(code, f.cursor, op, len) || len < 4 || f.cursor + len > code.size) return false;
        decode_record(code, f.cursor, rec);
        f.cursor += len;
        if (f.skip) {
            if (rec.op == 42) f.skip = false;
            continue;
        }
        ++stats_.records;
        if (rec.op < 256) ++stats_.per_op[rec.op];
        switch (step(f, rec)) {
            case Step::Stop:
                return false;
            case Step::Continue:
                break;
            case Step::Done:
                if (f.ctx.function > 0) done_[size_t(f.ctx.function)] = 1;
                break;
            case Step::Restart:
                f.cursor = 0;
                f.skip = false;
                break;
        }
    }
    return true;
}

bool Interpreter::condition(const Record& r, const CallContext& ctx) {
    // 0x4987B0: alle Tags müssen gelten, in ihrer Reihenfolge.
    for (const Operand& o : r.operands) {
        switch (o.tag) {
            case 0x48:
            case 0x49:
            case 0x4A:
            case 0x6D:
            case 0x6E: {
                if (o.tag == 0x48 && istarts_with(o.s, "LOC_RG")) {
                    ++stats_.host_conditions;
                    if (!host_.test_condition(o, ctx)) return false;
                    break;
                }
                int32_t var = 0;
                if (!get_var(o.s, var)) return false;  // fehlende Variable: immer falsch
                const int32_t n = number(o);
                bool ok = false;
                switch (o.tag) {
                    case 0x48:
                        ok = var == n;
                        break;
                    case 0x49:
                        ok = ((uint32_t(var) >> (uint32_t(n) & 31u)) & 1u) != 0;
                        break;
                    case 0x4A:
                        ok = ((uint32_t(var) >> (uint32_t(n) & 31u)) & 1u) == 0;
                        break;
                    case 0x6D:
                        ok = var > n;
                        break;
                    default:
                        ok = var < n;
                        break;
                }
                if (!ok) return false;
                break;
            }
            case 0xA0:
                if (host_.network_game()) return false;
                break;
            case 0x91:
                if (!host_.network_game()) return false;
                break;
            default:
                ++stats_.host_conditions;
                if (!host_.test_condition(o, ctx)) return false;
                break;
        }
    }
    return true;
}

Interpreter::Step Interpreter::if_false(Frame& f) {
    // Weiter nach Längen bis zum ersten ELSEIF, dessen Bedingung gilt, oder bis zum ersten ELSE; innere IF zählen
    // nicht.
    Record r;
    uint16_t op = 0, len = 0;
    while (peek_header(f.code, f.cursor, op, len) && len >= 4 && f.cursor + len <= f.code.size) {
        if (op == 0 || op > kMaxOpcode) break;
        const size_t at = f.cursor;
        f.cursor += len;
        if (op == 66) {
            decode_record(f.code, at, r);
            if (condition(r, f.ctx)) return Step::Continue;
        } else if (op == 59) {
            return Step::Continue;
        }
    }
    ++stats_.open_if;  // "IF mit offenem Ende": Funktion endet
    return Step::Stop;
}

Interpreter::Step Interpreter::elseif_reached(Frame& f) {
    // Ein ELSEIF im Fluss: sein Zweig lief schon; weiter hinter den Datensatz nach dem nächsten ELSE.
    uint16_t op = 0, len = 0;
    while (peek_header(f.code, f.cursor, op, len) && len >= 4 && f.cursor + len <= f.code.size) {
        f.cursor += len;
        if (op == 59) return skip_after_else(f);
    }
    ++stats_.open_if;  // "ELSEIF mit offenem Ende"
    return Step::Stop;
}

Interpreter::Step Interpreter::skip_after_else(Frame& f) {
    // Der Zweig eines ELSE ist genau ein Datensatz.
    uint16_t op = 0, len = 0;
    if (peek_header(f.code, f.cursor, op, len) && len >= 4 && f.cursor + len <= f.code.size) f.cursor += len;
    return Step::Continue;
}

Interpreter::Step Interpreter::step(Frame& f, const Record& r) {
    const CallContext& ctx = f.ctx;
    switch (r.op) {
        case 0:
        case 43:  // ExitDlg
            return Step::Stop;
        case 44:  // DelDlg
            host_.remove_dialog(ctx);
            return Step::Stop;
        case 58:  // IF
            return condition(r, ctx) ? Step::Continue : if_false(f);
        case 66:  // ELSEIF
            return elseif_reached(f);
        case 59:  // ELSE
            return skip_after_else(f);
        case 41: {  // Blockwähler
            f.skip = true;
            const int sel = r.body.size >= 2 ? r.body.read<uint16_t>(0) : 0;
            if (sel >= 1 && sel <= 5 && host_.block_selected(sel, ctx)) f.skip = false;
            return Step::Continue;
        }
        case 42:
            return Step::Continue;
        case 111:  // ToBegin
            return Step::Restart;
        case 14: {  // DeleteFunktionBlock
            bool any = false;
            for (const Operand& o : r.operands) {
                if (o.tag == 0x01) {
                    const int idx = tree_.vectoren().find_function(expand(o.s));
                    if (idx > 0) done_[size_t(idx)] = 1;
                    any = true;
                } else if (o.tag == 0x0B) {
                    if (ctx.function > 0) done_[size_t(ctx.function)] = 1;
                    any = true;
                }
            }
            return any ? Step::Stop : Step::Done;
        }
        case 24: {  // GroupIsDead
            const Operand* g = r.find(0x0B);
            return host_.group_is_dead(g ? number(*g) : 0) ? Step::Continue : Step::Stop;
        }
        case 10:
        case 11:
        case 12:
        case 13: {  // Questwächter (kommen nicht vor; Bedeutung nach Namen, vermutet)
            const Operand* q = r.find(0x0B);
            const uint32_t fl = quest_flags(q ? number(*q) : ctx.quest);
            const bool done = (fl & kQuestFinished) != 0;
            const bool running = (fl & kQuestEntered) && !done;
            const bool ok = r.op == 10 ? done : r.op == 11 ? !done : r.op == 12 ? running : !running;
            return ok ? Step::Continue : Step::Stop;
        }
        case 15:
            host_.typed_done(r.op);
            op_end_quests(r, false, ctx);
            return Step::Continue;
        case 54:
            host_.typed_done(r.op);
            op_end_quests(r, true, ctx);
            return Step::Continue;
        case 20: {
            host_.typed_done(r.op);
            const Operand* q = r.find(0x0B);
            if (q) trigger_quest(number(*q), ctx);
            return Step::Continue;
        }
        case 21: {
            host_.typed_done(r.op);
            const Operand* q = r.find(0x0B);
            if (q) set_up_quest(number(*q), ctx);
            return Step::Continue;
        }
        case 77: {
            const Operand* q = r.find(0x0B);
            untrigger_quest(q ? number(*q) : ctx.quest);
            return Step::Continue;
        }
        case 22: {  // CallFunktion
            const Operand* n = r.find(0x01);
            // Quest 72: AnimEnd72 names Shareefa and waits behind her walk (0x4813D0).
            const std::string* who = nullptr;
            for (const Operand& o : r.operands)
                if (o.tag == 0x01 && &o != n) who = &o.s;
            if (n && !(who && host_.queue_call(n->s, *who, ctx))) run_function(n->s, ctx);
            return Step::Continue;
        }
        case 23:
            op_defpos(r);
            return Step::Continue;
        case 35:    // FillRegion: benannte Ecken kennt nur der Interpreter, der Host bekommt Zellen
        case 92: {  // Attack: likewise its place (04)
            Record cells = r;
            for (Operand& o : cells.operands) {
                const bool place = r.op == 92 ? o.tag == 0x04 : o.tag == 0x0C || o.tag == 0x0D;
                if (!place || !o.named) continue;
                const ScriptPosition p = position(o);
                if (!p.valid) continue;
                o.named = false;
                o.count = 3;
                o.v[0] = p.x, o.v[1] = p.y, o.v[2] = p.layer;
            }
            ++stats_.host_records;
            host_.world_record(cells, ctx);
            return Step::Continue;
        }
        case 108:
        case 109:
        case 112:
        case 113:
        case 133:
            if (op_pool(r)) host_.typed_done(r.op);
            return Step::Continue;
        case kOpDialogEntry: {
            std::vector<uint8_t> e(r.body.begin(), r.body.end());
            if (dialogs_.empty()) dialogs_.push_back(e);
            dialogs_.push_back(std::move(e));
            return Step::Continue;
        }
        case 65:
        case 67:
            op_set_var(r);
            return Step::Continue;
        case 68:
            op_set_var_bit(r, ctx);
            return Step::Continue;
        case 69:
            op_unset_var_bit(r, ctx);
            return Step::Continue;
        case 75:
            op_inc_dec_var(r, false);
            return Step::Continue;
        case 76:
            op_inc_dec_var(r, true);
            return Step::Continue;
        case 105:
            op_rnd_var(r);
            return Step::Continue;
        default:
            break;
    }
    if (r.op > kMaxOpcode) {
        ++stats_.unknown_ops;
        ++stats_.unknown_detail[r.op];
        return Step::Continue;  // wie der Standardfall des Originals: überspringen
    }
    if (!original_has_case(r.op)) {
        ++stats_.no_case;
        return Step::Continue;
    }
    if (host_typed(r, ctx)) {
        host_.typed_done(r.op);
    } else {
        ++stats_.host_records;
        host_.world_record(r, ctx);
    }
    return Step::Continue;
}

// ---------------------------------------------------------------------------------------------------------------
// Variablen-Datensätze

namespace {

// Gemeinsames Muster von SetVar, IncVar und DecVar (0x49B2B0, 0x49C930, 0x49CEC0): der erste 01 ist das Ziel,
// jeder weitere 01 setzt den Wert auf den der genannten Variable (wenn es sie gibt), jedes 0B auf seine Zahl.
template <typename GetVar, typename Num>
bool name_and_value(const Record& r, std::string& name, int32_t& value, GetVar get, Num num) {
    bool have_name = false;
    for (const Operand& o : r.operands) {
        if (o.tag == 0x01) {
            if (!have_name) {
                name = o.s;
                have_name = true;
            } else {
                get(o.s, value);
            }
        } else if (o.tag == 0x0B) {
            value = num(o);
        }
    }
    return have_name && !name.empty();
}

}  // namespace

void Interpreter::op_set_var(const Record& r) {
    std::string name;
    int32_t value = 0;
    if (name_and_value(
            r, name, value, [this](const std::string& n, int32_t& v) { get_var(n, v); },
            [this](const Operand& o) { return number(o); }))
        set_var(expand(name), value);
}

void Interpreter::op_inc_dec_var(const Record& r, bool dec) {
    std::string name;
    int32_t amount = 0;
    if (!name_and_value(
            r, name, amount, [this](const std::string& n, int32_t& v) { get_var(n, v); },
            [this](const Operand& o) { return number(o); }))
        return;
    name = expand(name);
    ScriptVariable* v = find_var(name);
    if (!v) {
        add_var(name, amount);  // beide legen mit dem Betrag an (DecVar: belegt an 0x49CEC0)
        return;
    }
    const int32_t old = v->value;
    if (dec) {
        const int32_t n = int32_t(uint32_t(old) - uint32_t(amount));
        v->value = n < 0 ? 0 : n;  // nicht unter 0
    } else {
        const int32_t n = int32_t(uint32_t(old) + uint32_t(amount));
        v->value = n < old ? old : n;  // kleinere Summe: alter Wert bleibt
    }
}

void Interpreter::op_set_var_bit(const Record& r, const CallContext& ctx) {
    const Operand* first = r.find(0x01);
    if (!first) return;
    const std::string name = expand(first->s);
    if (iequals(name, "HeroQBit")) {  // Questbit des Helden (0x424DA0): Welt
        ++stats_.host_records;
        host_.world_record(r, ctx);
        return;
    }
    uint32_t mask = 0;
    bool second = false;
    for (const Operand& o : r.operands) {
        if (o.tag == 0x01 && &o != first && !second) {
            second = true;
            if (istarts_with(o.s, "res") || iequals(o.s, "HERO")) {
                // Kreatur statt Variable (Warteschlange im Animationsmodus); kommt in 2.28 nicht vor.
                ++stats_.host_records;
                host_.world_record(r, ctx);
                return;
            }
            int32_t n = 0;
            if (get_var(o.s, n)) mask |= 1u << (uint32_t(n) & 31u);
        } else if (o.tag == 0x0B) {
            mask |= 1u << (uint32_t(number(o)) & 31u);
        }
    }
    if (ScriptVariable* v = find_var(name))
        v->value = int32_t(uint32_t(v->value) | mask);
    else
        add_var(name, int32_t(mask));
}

void Interpreter::op_unset_var_bit(const Record& r, const CallContext& ctx) {
    const Operand* first = r.find(0x01);
    const Operand* bit = r.find_last(0x0B);
    if (!first || !bit) return;
    const std::string name = expand(first->s);
    if (iequals(name, "HeroQBit")) {
        ++stats_.host_records;
        host_.world_record(r, ctx);
        return;
    }
    if (ScriptVariable* v = find_var(name))  // fehlende Variable: nichts
        v->value = int32_t(uint32_t(v->value) & ~(1u << (uint32_t(number(*bit)) & 31u)));
}

void Interpreter::op_rnd_var(const Record& r) {
    // 0x49D450: rand() % (hoch - tief + 1) + tief
    const Operand* name = r.find(0x01);
    if (!name) return;
    int32_t lo = 0, hi = 0;
    int k = 0;
    for (const Operand& o : r.operands)
        if (o.tag == 0x0B) (k++ == 0 ? lo : hi) = number(o);
    const int32_t span = hi - lo + 1;
    const int32_t x = host_.random();
    set_var(expand(name->s), span > 0 ? x % span + lo : lo);
}

void Interpreter::op_defpos(const Record& r) {
    DefPosEntry e;
    bool have_name = false;
    for (const Operand& o : r.operands) {
        if (o.tag == 0x01) {
            if (!have_name) {
                e.name = o.s;
                have_name = true;
            } else {
                e.alias = o.s;
            }
        } else if (o.tag == 0x0B && e.count < 4) {
            e.v[e.count++] = number(o);
        }
    }
    if (!have_name) return;
    const std::string key = ascii_lower(e.name);
    auto it = defpos_index_.find(key);
    if (it != defpos_index_.end()) {
        defpos_[it->second] = e;  // gleicher Name ersetzt
        return;
    }
    defpos_index_.emplace(key, defpos_.size());
    defpos_.push_back(e);
}

// ---------------------------------------------------------------------------------------------------------------
// Host-Datensätze mit vorverdauten Operanden

void Interpreter::op_create_npc(const Record& r, const CallContext& ctx) {
    NpcSpawn s;
    s.record = &r;
    bool have_type = false, have_pos = false;
    for (const Operand& o : r.operands) {
        switch (o.tag) {
            case 0x01:
                if (s.name.empty()) s.name = expand(o.s);
                break;
            case 0x02:
                if (!have_type) {
                    s.creature_type = o.v[0];
                    have_type = true;
                } else {
                    s.equipment.push_back(o.v[0]);
                }
                break;
            case 0x04:
                s.position = position(o);
                have_pos = true;
                break;
            case 0x20:
                if (!have_pos) s.position = position(o);
                break;
            case 0x03:
                s.heading = o.v[0];
                break;
            case 0x11:
                s.group = number(o);
                break;
            case 0x05:
                s.death_function = o.s;
                break;
            case 0x60:
                s.sight_function = o.s;
                break;
            default:
                break;
        }
    }
    host_.create_npc(s, ctx);
}

void Interpreter::op_create_obj(const Record& r, const CallContext& ctx) {
    ObjectSpawn s;
    s.record = &r;
    bool to_hero = false;
    for (const Operand& o : r.operands) {
        switch (o.tag) {
            case 0x01:
                (s.name.empty() ? s.name : s.queue_of) = expand(o.s);
                break;
            case 0x02:
                if (s.object_type < 0) s.object_type = o.v[0];
                break;
            case 0x04:
                s.position = position(o);
                break;
            case 0x20:
                s.world = position(o);
                break;
            case 0x03:
                s.heading = o.v[0];
                break;
            case 0x29:
                s.trigger = expand(o.s);
                break;
            case 0x41:
                s.contents = o.s;
                break;
            case 0x61:
            case 0x62:
                to_hero = true;
                break;
            case 0x8E:
                s.quest_item = true;
                break;
            default:
                break;
        }
    }
    s.to_hero = to_hero && !s.quest_item;
    // Gibt die Funktion 41 selbst den Gegenstand, legt die Exe ihn stattdessen in die Welt (0x48680B).
    if (s.to_hero && !s.contents.empty() && ctx.function >= 0 &&
        tree_.vectoren().find_function(s.contents) == ctx.function)
        s.to_hero = false;
    host_.create_object(s, ctx);
}

bool Interpreter::host_typed(const Record& r, const CallContext& ctx) {
    const auto str = [this, &r](uint8_t tag, int nth = 0) {
        int k = 0;
        for (const Operand& o : r.operands)
            if (o.tag == tag && k++ == nth) return expands(tag) ? expand(o.s) : o.s;
        return std::string();
    };
    const auto num = [this, &r](uint8_t tag, int nth, int32_t def) {
        int k = 0;
        for (const Operand& o : r.operands)
            if (o.tag == tag && k++ == nth) return number(o);
        return def;
    };
    const auto pos = [this, &r]() {
        if (const Operand* o = r.find(0x04)) return position(*o);
        if (const Operand* o = r.find(0x20)) return position(*o);
        return ScriptPosition();
    };
    switch (r.op) {
        case 1:
            op_create_npc(r, ctx);
            return true;
        case 8:
            op_create_obj(r, ctx);
            return true;
        case 17:
            host_.give_experience(num(0x0B, 0, 0), ctx);
            return true;
        case 18:
            host_.give_gold(num(0x0B, 0, 0), ctx);
            return true;
        case 26:
            host_.dialog_text_append(str(0x1E), r.find(0x7C) != nullptr, ctx);
            return true;
        case 45:
            host_.set_start_position(num(0x0B, 0, 0), num(0x0B, 1, 0), num(0x0B, 2, 0));
            return true;
        case 46:
            host_.teleport(str(0x01), pos(), ctx);
            return true;
        case 53:
            host_.quest_log(num(0x0B, 0, -1), num(0x0B, 1, 0), str(0x01));
            return true;
        case 55:
            host_.remove_object(str(0x01), ctx);
            return true;
        case 60:
            host_.dialog_button(str(0x01, 0), str(0x01, 1), ctx);
            return true;
        case 72:
            host_.npc_goto(str(0x01), pos(), ctx);
            return true;
        case 74:
            host_.group_goto(num(0x11, 0, 0), pos(), r.find(0x7B) != nullptr, ctx);
            return true;
        case 95:
            host_.open_dialog(str(0x01), ctx);
            return true;
        case 104:
            if (r.count(0x01) < 2 || !host_.queue_sound(str(0x01), str(0x01, 1), ctx)) host_.play_sound(str(0x01), ctx);
            return true;
        default:
            return false;
    }
}

}  // namespace sacred::script
