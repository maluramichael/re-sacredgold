#include <windows.h>

#include "anvil_setup.h"
#include "game_check.h"

namespace {

re::setup::GameCheck check(const std::string& game) {
    using namespace sacred::setup;
    const auto found = check_game_dir(to_fs(game));
    if (found.state == GameState::Missing)
        return {re::setup::GameState::Missing,
                "No Sacred Gold installation here (" + from_fs(found.missing) + " is missing)."};
    if (found.state == GameState::Known)
        return {re::setup::GameState::Known, "Found Sacred Gold (" + edition_text(found) + "). Ready to install."};
    return {re::setup::GameState::Unknown,
            "Only GOG 2.28 has been tested. Please report this version: " + edition_text(found)};
}

}  // namespace

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int) {
    auto spec = re::setup::packed_spec();
    spec.display_name = spec.publisher = spec.menu_folder = spec.name;
    spec.background_env = "SACRED_BACKGROUND";
    spec.game_value = "SacredDir";
    spec.icon_file = spec.engine;
    spec.links = {{spec.name, spec.launcher, "", false},
                  {"re-sacredgold (direct)", spec.engine, "-data {game}", false},
                  {spec.name, spec.launcher, "", true}};
    spec.remove = {"sacred.log"};
    spec.texts.intro =
        "re-sacredgold is a new engine for Sacred Gold. It needs your own installed copy of Sacred Gold "
        "and does not change it.";
    spec.texts.game_label = "Sacred Gold folder (with Sacred.exe and the PAK and World subfolders):";
    spec.texts.browse_title = "Choose the folder where Sacred Gold is installed";
    spec.texts.kept = "Your saves, mods, settings, achievements and shared chest are kept.";
    spec.check = check;
    spec.likely_folders = [] {
        return std::vector<std::string>{sacred::setup::from_fs(sacred::setup::find_gog_dir())};
    };
    return re::setup::run(instance, spec);
}
