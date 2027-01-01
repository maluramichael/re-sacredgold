#include "check.h"
#include "re/launcher/system.h"
#include "re/setup.h"

namespace {

using sacred::test::check;

int setup(const std::string& root, const std::vector<std::string>& args) {
    re::launcher::Run run;
    run.dir = re::executable_dir();
    run.exe = re::join_path(run.dir, "re-sacredgold-setup.exe");
    run.args = {"/S", "/testroot", root};
    run.args.insert(run.args.end(), args.begin(), args.end());
    run.wait = true;
    run.timeout_ms = 60000;
    const auto result = re::launcher::run(run);
    check(result.started && !result.timed_out, "setup finished " + result.error);
    return result.exit_code;
}

}  // namespace

SACRED_TEST(setup_roundtrip) {
    re::setup::Spec spec;
    spec.name = spec.menu_folder = "re-sacredgold";
    const std::string root =
        re::join_path(sacred::temp_directory(), "setup test " + std::to_string(GetCurrentProcessId()));
    const auto places = re::setup::places_for(spec, re::join_path(root, "custom"), root);
    const auto& app = places.install_dir;
    const std::string game = re::join_path(root, "Sacred Gold");
    // The old setup ignores /testroot and returns 3 here. Never let it install into the user profile.
    if (setup(root, {"/game"}) != 1) {
        check(false, "expected exit 1 for a missing switch value");
        return;
    }
    check(setup(root, {"/game", root + "\\missing"}) == 3, "missing data");
    for (const char* path : {"PAK\\texture.pak", "World\\sectors.wldx", "scripts\\us\\global.res"}) {
        const auto file = re::join_path(game, path);
        re::make_dirs(re::parent_dir(file));
        check(re::write_file(file, "other edition"), file);
    }
    check(setup(root, {"/game", game}) == 2, "unknown edition");
    check(setup(root, {"/game", game, "/force", "/desktop", "/dir", app}) == 0, "install");
    const std::vector<std::string> keep = {"save\\hero",   "mods\\example",     "sacred.ini",
                                           "launcher.ini", "achievements.json", "shared_chest.rsc"};
    for (const auto& name : keep) {
        const auto file = re::join_path(app, name);
        re::make_dirs(re::parent_dir(file));
        check(re::write_file(file, name), file);
    }
    const auto engine = re::join_path(app, "re-sacredgold.exe");
    check(re::file_exists(engine) && re::remove_file(engine), "remove engine before repair");
    check(setup(root, {"/game", game, "/force"}) == 0, "update in previous folder");
    const std::vector<std::string> installed = {engine,
                                                re::join_path(app, "re-sacredgold-launcher.exe"),
                                                re::join_path(app, "re-sacredgold-setup.exe"),
                                                re::join_path(app, "LICENSE.txt"),
                                                re::join_path(app, "NOTICE.txt"),
                                                re::join_path(places.menu_dir, "re-sacredgold.lnk"),
                                                re::join_path(places.menu_dir, "re-sacredgold (direct).lnk"),
                                                re::join_path(places.desktop_dir, "re-sacredgold.lnk")};
    for (const auto& file : installed) check(re::file_exists(file), file);
    constexpr bool kMachine = false;
    check(re::launcher::registry_value(kMachine, places.apps_key, "SacredDir") == game, "launcher game folder");
    check(setup(root, {"/uninstall"}) == 0, "uninstall");
    check(re::launcher::registry_value(kMachine, places.apps_key, "DisplayName").empty(), "Apps entry gone");
    for (const auto& file : installed) check(!re::file_exists(file), file);
    for (const auto& name : keep) {
        std::string data;
        check(re::read_file(re::join_path(app, name), &data) && data == name, name);
    }
}
