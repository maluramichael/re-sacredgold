#include "script/script_tree.h"

#include <stdexcept>
#include <utility>

#include "assets/vfs.h"
#include "core/file.h"
#include "core/log.h"
#include "mods/mod_set.h"
#include "script/assembler.h"

namespace sacred::script {

const std::vector<std::string>& script_directories() {
    static const std::vector<std::string> dirs = [] {
        std::vector<std::string> d = {"bin/NetScript", "bin/NetScriptCamp"};
        const char* classes[] = {"DAEMONIN", "DARKELVE", "ELVE",        "GLADIATOR",
                                 "MAGICIAN", "SERAPHIM", "VAMPIRELADY", "ZWERG"};
        for (const char* c : classes) d.push_back(std::string("bin/TYPE_NPC_") + c);
        d.push_back("bin/Addon/NetScript");
        d.push_back("bin/Addon/NetScriptCamp");
        for (const char* c : classes) d.push_back(std::string("bin/Addon/TYPE_NPC_") + c);
        return d;
    }();
    return dirs;
}

ByteView ScriptTree::function_code(int index) const {
    if (index <= 0 || size_t(index) >= vectoren_.functions.size()) return {};
    const FunctionBlock& f = vectoren_.functions[size_t(index)];
    if (f.offset < 0 || f.length < 0 || size_t(f.offset) + size_t(f.length) > funk_.size()) return {};
    return {funk_.data() + f.offset, size_t(f.length)};
}

int ScriptTree::set_function(const std::string& name, const std::vector<uint8_t>& code, const int32_t* quest,
                             const int32_t* region, bool* replaced) {
    int index = -1;
    for (size_t i = 1; i < vectoren_.functions.size(); ++i)
        if (iequals(vectoren_.functions[i].name, name)) {
            index = int(i);
            break;
        }
    if (replaced) *replaced = index >= 0;
    // Neuer Vectoren-Wert ohne Namensindex (der wird bei der nächsten Suche neu angelegt).
    Vectoren v;
    v.functions = std::move(vectoren_.functions);
    v.quests = std::move(vectoren_.quests);
    v.regions = std::move(vectoren_.regions);
    v.rest = vectoren_.rest;
    if (v.functions.empty()) v.functions.emplace_back();  // Index 0 bleibt leer
    if (index < 0) {
        FunctionBlock f;
        f.name = name;
        v.functions.push_back(f);
        index = int(v.functions.size() - 1);
    }
    FunctionBlock& f = v.functions[size_t(index)];
    f.offset = int32_t(funk_.size());
    f.length = int32_t(code.size());
    if (quest) f.quest = *quest;
    if (region) f.region = *region;
    funk_.insert(funk_.end(), code.begin(), code.end());
    vectoren_ = std::move(v);
    return index;
}

namespace {

// netscript/<verzeichnis>/*.nsa der aktiven Mods auf einen Baum legen, unwichtigster Mod zuerst.
void apply_mod_scripts(ScriptTree& t, const std::string& dir) {
    const std::shared_ptr<const ModSet> mods = active_mods();
    if (mods->empty()) return;
    const std::vector<ModFile> files = mods->script_files(dir);
    if (files.empty()) return;
    std::vector<std::pair<std::string, int>> owner;  // Funktionsname klein -> Mod, der sie zuletzt gesetzt hat
    size_t replaced_count = 0, added = 0;
    for (const ModFile& file : files) {
        const std::string& mod_name = mods->mods()[size_t(file.mod)].name;
        AsmResult r;
        try {
            const std::vector<uint8_t> raw = read_file(file.path);
            r = assemble(std::string(raw.begin(), raw.end()));
        } catch (const std::exception& e) {
            log_line("Mod \"%s\": %s", mod_name.c_str(), e.what());
            continue;
        }
        for (const std::string& e : r.errors)
            log_line("Mod \"%s\": %s: %s", mod_name.c_str(), file.path.c_str(), e.c_str());
        for (const AsmFunction& f : r.functions) {
            if (!f.ok) {
                log_line("Mod \"%s\": Funktion \"%s\" hat Fehler und bleibt weg", mod_name.c_str(), f.name.c_str());
                continue;
            }
            const std::string key = ascii_lower(f.name);
            for (auto& o : owner)
                if (o.first == key && o.second != file.mod)
                    log_line("Mod-Konflikt: netscript %s: %s: \"%s\" gewinnt vor \"%s\"", dir.c_str(), f.name.c_str(),
                             mod_name.c_str(), mods->mods()[size_t(o.second)].name.c_str());
            bool was = false;
            t.set_function(f.name, f.code, f.has_quest ? &f.quest : nullptr, f.has_region ? &f.region : nullptr, &was);
            bool known = false;
            for (auto& o : owner)
                if (o.first == key) {
                    o.second = file.mod;
                    known = true;
                }
            if (!known) {
                owner.emplace_back(key, file.mod);
                if (was)
                    ++replaced_count;
                else
                    ++added;
            }
        }
    }
    log_line("Mods: Skriptbaum %s: %zu Funktionen ersetzt, %zu neu", dir.c_str(), replaced_count, added);
}

}  // namespace

ScriptTree ScriptTree::load_with(const std::string& name, const std::function<std::string(const char*)>& locate) {
    ScriptTree t;
    t.name_ = name;
    const auto opt = [&locate](const char* file, std::vector<uint8_t>& out) {
        const std::string p = locate(file);
        if (!p.empty()) out = read_file(p);
        return !p.empty();
    };
    opt("FunkCode.bin", t.funk_);
    opt("StartCode.bin", t.start_);
    opt("QuestCode.bin", t.quest_);
    opt("QuestPoolCode.bin", t.quest_pool_);
    if (!opt("Vectoren.bin", t.vectoren_raw_)) throw std::runtime_error(name + ": keine Vectoren.bin");
    t.has_defpos_ = opt("DefPos.bin", t.defpos_raw_);
    t.vectoren_ = parse_vectoren({t.vectoren_raw_.data(), t.vectoren_raw_.size()});
    if (t.has_defpos_) t.defpos_ = parse_defpos({t.defpos_raw_.data(), t.defpos_raw_.size()});
    apply_mod_scripts(t, name);
    return t;
}

ScriptTree ScriptTree::from_memory(const std::string& name, std::vector<uint8_t> funk, std::vector<uint8_t> vectoren,
                                   std::vector<uint8_t> start, std::vector<uint8_t> quest) {
    ScriptTree t;
    t.name_ = name;
    t.funk_ = std::move(funk);
    t.vectoren_raw_ = std::move(vectoren);
    t.start_ = std::move(start);
    t.quest_ = std::move(quest);
    t.vectoren_ = parse_vectoren({t.vectoren_raw_.data(), t.vectoren_raw_.size()});
    return t;
}

ScriptTree ScriptTree::load_dir(const std::string& dir) {
    return load_with(dir, [&dir](const char* file) {
        const std::string p = path_join(dir, file);
        return file_exists(p) ? p : std::string();
    });
}

ScriptTree ScriptTree::load(const Vfs& vfs, const std::string& rel_dir) {
    return load_with(rel_dir, [&vfs, &rel_dir](const char* file) { return vfs.find(rel_dir + "/" + file); });
}

}  // namespace sacred::script
