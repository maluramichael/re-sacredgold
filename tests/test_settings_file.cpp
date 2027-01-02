// sacred.ini through re::IniFile: a file of an earlier build loads unchanged and saving keeps what the engine does not
// know.
#include <string>

#include "check.h"
#include "ui/settings.h"

using namespace sacred;
using sacred::test::check;

namespace {

// format_settings as the build at 505e4c2 wrote it, before the file went through re::IniFile.
constexpr const char* kEarlierFile = R"ini(# re-sacredgold: Einstellungen (vom Optionsmenü geschrieben)
resolution = 2560x1080
window = borderless
vsync = 0
ui_scale = 1.25
ui_integer = 1
music_volume = 35
skip_intro = 0
original_mode = 0
renderer = gdi
# Mehrspieler: Master-Server der Spielsuche als host:port. Noch festzulegen: leer lassen, dann gibt
# es nur "Direkt verbinden" (Option -master host:port geht vor).
master_server = example.org:26181
player_name = Bob der Seraph
net_port = 27000
export_original_saves = 0
waypoint_map = 1
menu_key = F11
modern_autosave = 0
autosave_minutes = 12
autosave_slots = 7
autosave_wait_combat = 0
compare_tooltip = 0
loot_filter = off
loot_min_quality = magic
loot_hide_types = none
loot_min_value = 250
loot_key = Ctrl
achievements = 0
match_report = 1
shared_chest = 0
damage_meter = 1
minimap = 1
performance_display = off
performance_corner = top_right
quick_cast = 1
key_inventory = B
key2_inventory = none
key_character = C
key2_character = none
key_questbook = L
key2_questbook = none
key_map = M
key2_map = none
key_potion = Space
key2_potion = none
key_horse = H
key2_horse = none
key_follow = F
key2_follow = none
key_quicksave = F9
key2_quicksave = none
key_quickload = F8
key2_quickload = none
key_savenow = F6
key2_savenow = none
key_art1 = 6
key2_art1 = none
key_art2 = 7
key2_art2 = none
key_art3 = 8
key2_art3 = none
key_art4 = 9
key2_art4 = none
key_art5 = 0
key2_art5 = none
detail_level = 2
map_alpha = 127
sfx_volume = 100
voice_volume = 64
pickup_anim = 1
pickup_auto = 2
sound = 1
sound_quality = 2
auto_track = 1
autosave = 1
explore_map = 1
violence = 0
fsaa = 0
net_speed = 2
screen_quake = 0
)ini";

UiSettings earlier_values() {
    UiSettings s;
    s.width = 2560;
    s.height = 1080;
    s.mode = WindowMode::Borderless;
    s.vsync = false;
    s.ui_scale = 1.25f;
    s.ui_integer = true;
    s.music_volume = 35;
    s.skip_intro = false;
    s.renderer = "gdi";
    s.master_server = "example.org:26181";
    s.player_name = "Bob der Seraph";
    s.net_port = 27000;
    s.match_report = true;
    s.export_original_saves = false;
    s.waypoint_map = true;
    s.menu_key = 0x7A;
    s.modern_autosave = false;
    s.autosave_minutes = 12;
    s.autosave_slots = 7;
    s.autosave_wait_combat = false;
    s.compare_tooltip = false;
    s.loot.min_value = 250;
    s.loot_key = 0x11;
    s.achievements = false;
    s.shared_chest = false;
    s.damage_meter = true;
    s.minimap = true;
    s.keys.vk[0][0] = 'B';
    s.keys.vk[size_t(KeyAction::PotionFollower)][0] = 0;  // newer than the file, its B is taken
    s.quick_cast = true;
    s.opt.sfx_volume = 100;
    s.opt.pickup_auto = 2;
    s.opt.screen_quake = 0;
    return s;
}

}  // namespace

SACRED_TEST(settings_file_of_an_earlier_build) {
    check(parse_settings(kEarlierFile) == earlier_values(), "every value of the earlier file is read");
    const std::string saved = format_settings(earlier_values(), kEarlierFile);
    check(saved.find("resolution =") == std::string::npos && saved.find("width = 2560\n") != std::string::npos &&
              saved.find("height = 1080\n") != std::string::npos && saved.find("cheats = 0\n") != std::string::npos,
          "the earlier file is migrated to shared keys and the new setting is added");
}

SACRED_TEST(settings_file_comments) {
    // '#' and ';' behind a value are a comment, also after a save and for an empty value.
    const std::string hand = "player_name = Bob ; me\nmaster_server = # none\nrenderer=gdi\n";
    const UiSettings s = parse_settings(hand);
    check(s.player_name == "Bob" && s.master_server.empty() && s.renderer == "gdi", "values without their comments");
    const std::string once = format_settings(s, hand);
    check(once.rfind("player_name = Bob ; me\nmaster_server = # none\nrenderer=gdi\n", 0) == 0, "comments stay");
    check(format_settings(s, once) == once, "a second save changes nothing");
    check(once.find("\nvsync = 1\n") != std::string::npos, "a key the file lacks is added");
}
