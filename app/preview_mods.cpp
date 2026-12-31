// Werkzeug für Modder (Meilenstein 15), ohne Fenster:
//   sacred.exe -preview mods                         aktive Mods, Inhalt und Konflikte nach sacred.log
//   sacred.exe -preview mods -tree bin/NetScript -function Sector3236Enter [-out datei.nsa]
//       schreibt die NetScript-Funktion in Textform (script/disasm.h, zurücklesbar mit script/assembler.h) in die
//       Datei (Vorgabe <funktion>.nsa in program_directory()); "-function *" schreibt alle Funktionen des
//       Verzeichnisses.
// Die Ausgabe enthält Namen aus den Spieldaten und gehört nicht ins Repository.
#include <string>

#include "app.h"
#include "assets/vfs.h"
#include "core/file.h"
#include "core/folders.h"
#include "core/log.h"
#include "mods/mod_set.h"
#include "preview.h"
#include "script/disasm.h"
#include "script/script_tree.h"

namespace sacred {
namespace {

int preview_mods(const Options&, const Vfs& vfs) {
    const ModSet& mods = vfs.mods();
    log_line("Mod-Werkzeug: %zu aktive Mods, Engine %s", mods.mods().size(), kEngineVersion);
    for (const ModInfo& m : mods.mods())
        log_line("  %s %s von %s: %s (min_engine %s, %s)", m.name.c_str(), m.version.c_str(), m.author.c_str(),
                 m.description.c_str(), m.min_engine.empty() ? "-" : m.min_engine.c_str(), m.dir.c_str());
    if (!mods.empty()) log_line("  %s", mods.describe().c_str());
    for (const std::string& c : mods.conflicts()) log_line("  Konflikt: %s", c.c_str());

    const char* tree_arg = arg_value("-tree");
    const char* fn_arg = arg_value("-function");
    if (!tree_arg || !fn_arg) return 0;
    const script::ScriptTree tree = script::ScriptTree::load(vfs, tree_arg);
    std::string text = "; " + std::string(tree_arg) + ", aus sacred.exe -preview mods\n";
    const std::string fn = fn_arg;
    if (fn == "*") {
        for (size_t i = 1; i < tree.vectoren().functions.size(); ++i)
            text += script::disassemble_function(tree, int(i)) + "\n";
    } else {
        const int idx = tree.vectoren().find_function(fn);
        if (idx <= 0) {
            log_line("Mod-Werkzeug: Funktion \"%s\" gibt es in %s nicht", fn.c_str(), tree_arg);
            return 1;
        }
        text += script::disassemble_function(tree, idx);
    }
    const char* out_arg = arg_value("-out");
    const std::string out =
        out_arg ? std::string(out_arg) : path_join(program_directory(), (fn == "*" ? "alle" : fn) + ".nsa");
    write_file(out, std::vector<uint8_t>(text.begin(), text.end()));
    log_line("Mod-Werkzeug: %s geschrieben", out.c_str());
    return 0;
}

}  // namespace

SACRED_PREVIEW("mods",
               "aktive Mods ins Log; -tree <verzeichnis> -function <name>|* [-out <datei>] schreibt NetScript als Text",
               preview_mods);

}  // namespace sacred
