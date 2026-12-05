#include "script/script_tree.h"

#include <stdexcept>
#include <utility>

#include "assets/vfs.h"
#include "core/file.h"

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
