// What re-sacredgold-launcher adds to the launcher of anvil (re::launcher, docs/launcher.md there): the controls of
// this game (controls.cpp), its two ini files, its game folder, its key names, the mod rules of the engine, the try
// list and the colours (sacred.cpp). One control per key of sacred.ini and per start switch of sacred.exe;
// tests/test_launcher.cpp holds this.
#pragma once
#include <optional>
#include <string>
#include <vector>

#include "re/launcher/box_view.h"
#include "ui/settings.h"

namespace sacred::launcher {

re::launcher::Info info();
// Colours and the pictures of launcher/art.
re::launcher::ui::Theme theme();

// The value of a key as the engine writes it, "" for an unknown key.
std::string ini_value(const UiSettings& settings, const std::string& key);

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

protected:
    void declare() override;
    void loaded() override;
    void changed(const std::string& id) override;
    bool launcher_switch(const std::string& name, const std::function<std::string()>& next) override;
    std::string ini_path(const re::launcher::IniSpec& spec) const override;
    std::vector<std::string> folder_candidates() override;
    re::launcher::FolderState check_folder(const std::string& folder) override;
    std::optional<std::string> read_value(const re::launcher::Control& control, const re::launcher::IniFile& ini,
                                          const re::launcher::IniRef& ref) override;
    bool write_value(const re::launcher::Control& control, re::launcher::IniFile& ini,
                     const std::string& ini_id) override;
    std::vector<std::string> arguments() override;
    std::vector<re::launcher::ModConflict> mod_conflicts() override;

private:
    KeyLayout key_layout_ = KeyLayout::Modern;  // the layout the key controls stand in
    std::string mods_switch_;                   // -mods of the command line, for this run only
    std::string conflict_key_;                  // the mods the cached conflicts belong to
    std::vector<re::launcher::ModConflict> conflicts_;
};

}  // namespace sacred::launcher
