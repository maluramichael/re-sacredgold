// sacred.exe: eigenständige Engine für Sacred Gold (Ascaron, 2004/2005), liest die Original-Spieldaten.
// Liegt im Spielverzeichnis oder bekommt es per -data <pfad>. A macOS app takes the folder it lies in, else
// ~/Games/sacred (core/folders.h).
//   sacred.exe [-data <spielverzeichnis>] [-mods <ordner>] [-res 1280x720] [-quit <sekunden>]
//              [-shot <datei.bmp> [-shot-at <sekunden>]] [-preview <name> ...] [-script "..."]
// Ohne -preview startet die Spielsitzung (game_shell.h: Logos, Menü, Heldenwahl, Laden, Intro, Spiel); -preview
// <name> startet eine Prüfansicht der Pakete (preview.h). "-preview help" listet alle.
#include <exception>
#include <string>

#include "app.h"
#include "assets/vfs.h"
#include "core/background.h"
#include "core/file.h"
#include "core/folders.h"
#include "core/log.h"
#include "game_check.h"
#include "game_shell.h"
#include "platform/args.h"
#include "platform/os.h"
#include "platform/window.h"
#include "preview.h"

namespace sacred {
namespace {

std::string find_game_dir(const Options& opt) {
    if (!opt.data_dir.empty()) return opt.data_dir;
    std::string program = program_directory();
    if (looks_like_game_dir(program)) return program;
    // Entwicklung: .local/bin/sacred.exe, Spieldaten in .local/game
    std::string dev = path_join(re::executable_dir(), "../game");
    if (looks_like_game_dir(dev)) return dev;
    return program;
}

int run(const Options& opt) {
    const std::string game = find_game_dir(opt);
    const std::string mods = opt.mods_dir.empty() ? path_join(program_directory(), "mods") : opt.mods_dir;
    // Original-Modus (-original, sacred.ini, Autopilot, Schaufenster): keine Mods, auch nicht mit -mods.
    const bool original = original_mode_requested(!arg_value("-preview"));
    log_line("Spielverzeichnis: %s", game.c_str());
    log_line("Edition: %s", setup::edition_text(setup::check_game_dir(setup::to_fs(game))).c_str());
    log_line("Start: game data");
    Vfs vfs(game, mods, original);
    for (const std::string& r : vfs.roots()) log_line("Datenwurzel: %s", r.c_str());
    if (!arg_value("-preview")) {
        log_line("Start: game session");
        return run_game_shell(opt, vfs);
    }
    log_line("Start: preview %s", opt.preview.c_str());

    std::string list;
    for (const PreviewRegistry::Entry& e : PreviewRegistry::all()) {
        if (opt.preview == e.name) return e.fn(opt, vfs);
        list += std::string(e.name) + ": " + e.help + "\n";
    }
    log_line("Prüfansichten:\n%s", list.c_str());
    show_error_box("Sacred (re-sacredgold)",
                   ("Unbekannte Prüfansicht \"" + opt.preview + "\". Vorhanden:\n\n" + list).c_str());
    return opt.preview == "help" ? 0 : 1;
}

}  // namespace
}  // namespace sacred

namespace {

int start() {
    using namespace sacred;
    log_open(path_join(program_directory(), "sacred.log"));
    log_head(RESACRED_VERSION);
    try {
        return run(parse_options());
    } catch (const std::exception& e) {
        log_line("Fehler: %s", e.what());
        // Unbeaufsichtigte Läufe und das Schaufenster zeigen kein Meldungsfenster.
        if (!arg_flag("-autopilot") && !arg_flag("-showcase") && !background_mode())
            show_error_box("Sacred (re-sacredgold)", e.what());
        return 1;
    }
}

}  // namespace

#ifdef _WIN32
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    return start();
}
#else
int main(int argc, char** argv) {
    sacred::set_process_args(argc, argv);
    return start();
}
#endif
