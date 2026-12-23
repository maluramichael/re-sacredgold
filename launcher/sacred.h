// What re-sacredgold-launcher adds to the launcher of anvil (re::launcher, docs/launcher.md there): the controls of
// this game (controls.cpp), its two ini files, its game folder, its key names, the mod rules of the engine, the try
// list and the title picture (sacred.cpp). One control per key of sacred.ini and per start switch of sacred.exe;
// tests/test_launcher.cpp holds this.
#pragma once
#include <optional>
#include <string>
#include <vector>

#include "re/launcher/box_view.h"
#include "ui/settings.h"

namespace sacred::launcher {

re::launcher::Info info();
// Colours, icon and our own picture; with a game folder the box shows a loading screen of the player's data.
re::launcher::ui::Theme theme();

// The value of a key as the engine writes it, "" for an unknown key.
std::string ini_value(const UiSettings& settings, const std::string& key);

// A place to jump to: try.txt beside the launcher (in the repository tools/try.txt), "name|text|switches|input script".
struct TryPlace {
    std::string name, text, args, script;
};
std::vector<TryPlace> parse_try_list(const std::string& text);
// Switches for the engine: into the game without menu and films, close the first windows, keep mouse and keys.
std::vector<std::string> try_arguments(const TryPlace& place);

// The box, storing keys under the names of sacred.ini.
class View : public re::launcher::ui::BoxView {
public:
    using BoxView::BoxView;

protected:
    std::string key_name(const re::launcher::ui::KeyInput& input) const override;
};

class Launcher : public re::launcher::Launcher {
public:
    using re::launcher::Launcher::Launcher;

    re::launcher::Picture title_picture() override;

protected:
    void declare() override;
    void loaded() override;
    void changed(const std::string& id) override;
    void pressed(const std::string& id, re::launcher::Progress& progress) override;
    bool launcher_switch(const std::string& name, const std::function<std::string()>& next) override;
    std::vector<std::string> folder_candidates() override;
    re::launcher::FolderState check_folder(const std::string& folder) override;
    std::optional<std::string> read_value(const re::launcher::Control& control, const re::launcher::IniFile& ini,
                                          const re::launcher::IniRef& ref) override;
    bool write_value(const re::launcher::Control& control, re::launcher::IniFile& ini,
                     const std::string& ini_id) override;
    std::vector<std::string> arguments() override;
    std::vector<re::launcher::ModConflict> mod_conflicts() override;

private:
    std::vector<TryPlace> places_;
    int trying_ = -1;           // index of the place while "Try it" starts the game
    std::string mods_switch_;   // -mods of the command line, for this run only
    std::string conflict_key_;  // the mods the cached conflicts belong to
    std::vector<re::launcher::ModConflict> conflicts_;
};

}  // namespace sacred::launcher
