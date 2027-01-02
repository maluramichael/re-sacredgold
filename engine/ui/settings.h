#pragma once
// Einstellungsdatei der Engine (sacred.ini neben der Exe), eigenes einfaches Format, kein Settings.cfg des
// Originals:
//   # Kommentar (auch ";")
//   schlüssel = wert
// Eine Zeile je Schlüssel, Leerzeichen um "=" egal, unbekannte Schlüssel und kaputte Werte werden
// übergangen (der Vorgabewert bleibt).
// Reading and writing go through re::IniFile (anvil re/ini.h): of two equal keys the last one counts, keys compare with
// case, and saving changes the values only: comments, unknown keys and the order stay.
//
// Schlüssel (alle optional):
//   resolution   = 1280x720            Größe des Fensters bzw. des exklusiven Vollbildmodus
//   window       = windowed|borderless|exclusive
//   vsync        = 1|0
//   ui_scale     = auto|<faktor>       Höchstfaktor der Oberfläche (make_ui_scale max_scale), auto = einpassen; Vorgabe
//   integer_scale = 0|1                 Faktor ganzzahlig runden (scharfe Pixel, Grenzen in gfx/viewport.cpp)
//   music_volume = 0..100
//   original_mode = 0|1                Original-Modus (Vorgabe 0)
//   skip_intro   = 1|0                 Intro-Filme überspringen (Vorgabe 1); im Original-Modus (-original) ohne Wirkung
//   detail_level, map_alpha, sfx_volume, voice_volume, pickup_anim, pickup_auto, sound, sound_quality, auto_track,
//   autosave, explore_map, violence, fsaa, net_speed: Optionsfenster des Originals (GameOptions)
//   screen_quake = 1|0                quake and jolt of the screen (GameOptions, only in the original's Settings.cfg)
//   modern_autosave = 1|0             Auto-Save der Engine (flow/autosave.h, Vorgabe 1), nie im Original-Modus; nicht
//   die
//                                     Option autosave des Optionsfensters (Speicherpunkte der Quests, Befehl 121)
//   autosave_minutes = 5               Abstand in Minuten aktiver Spielzeit, 1 bis 60
//   autosave_slots = 3                 rotierende Plätze (GAME99, GAME98, ...), 1 bis 10
//   autosave_wait_combat = 1|0         im Kampf aufschieben, 3 s nach dem Kampfende (höchstens 180 s) speichern
//   renderer     = auto|d3d9|metal|gdi
//   master_server = host:port         Master-Server der Spielsuche (docs/module-net.md); Vorgabe
//   games.devnetik.de:26181, leer = keiner,
//                                     dann nur "Direkt verbinden". Option -master geht vor.
//   player_name  = Name               Name im Mehrspieler (leer: Vorgabename der Klasse)
//   net_port     = 26180              UDP-Port, auf dem ein Host Spieler annimmt
//   match_report = 0|1                the host sends an anonymous report after a network game (net/match_reporter.h),
//                                     default 0. Option -matchreport turns it on for one start
//   cheats = 0|1                    lets the player open the Cheats tab of the in-game menu (default 0)
//   export_original_saves = 1|0       neben jedem Spielstand einer aus einem Stand des Originals geladenen Sitzung
//   einen
//                                     im Format des Originals schreiben (save\original\GAMEnn.PAK, Vorgabe 1)
//   waypoint_map = 0|1                Teleportersteine: Ziel auf der Weltkarte wählen statt in der Liste (Vorgabe 0:
//   Liste
//                                     wie im Original); im Original-Modus ohne Wirkung
//   compare_tooltip = 1|0             Tooltip eines Gegenstands vergleicht mit dem Getragenen im selben Platz (besser
//                                     grün, schlechter rot; Vorgabe 1); im Original-Modus ohne Wirkung
//   loot_filter  = off|dim|hide       Lootfilter (rules/loot_filter.h, Karte 3348): Namen ungewollter Beute am Boden
//                                     abdunkeln (dim) oder weglassen (hide); Vorgabe off, im Original-Modus ohne
//                                     Wirkung; Aufheben, Autoaufheben und die Beute selbst bleiben unberührt; Gold,
//                                     Einzigartiges, Setteile und Questgegenstände filtert nichts; Option
//                                     -loot-filter geht vor
//   loot_min_quality = magic          normal|magic|rare|unique|set: Gegenstände darunter sind ungewollt (Vorgabe
//                                     magic: Weißes; normal: keine Regel)
//   loot_hide_types = none            Liste der Typklassen, die ungewollt sind: weapon, shield, armour (auch armor),
//                                     helmet, boots, belt, shoulder, arms, greaves, gloves, wings, ring, amulet,
//                                     potion, book, rune, upgrade, other; getrennt mit Komma; "gold" ist erlaubt und
//                                     ohne Wirkung
//   loot_min_value = 0                Gegenstände unter diesem Goldwert sind ungewollt (0: keine Regel)
//   loot_key     = X                  gehaltene Taste zeigt alle Namen ungefiltert: ein Buchstabe, der keine Spieltaste
//                                     ist (nicht C, F, H, I, L, M), Ctrl oder Alt (ui/key_names.h loot_key_allowed)
//   achievements = 1|0                Erfolge der Engine (game/achievements.h, Vorgabe 1), mit Zähler, Toast und Liste.
//                                     nie im Original-Modus. Stand je Held im Spielstand, kontoweit in
//                                     achievements.json neben dieser Datei; Definitionen aus achievements.ini
//                                     (Spielordner und Mods)
//   key_layout = modern|original      the keys of an action without a line of its own (ui/key_binds.h)
//   key_<aktion>, key2_<aktion>       Tastenbelegung (ui/key_binds.h), Namen wie ui/key_names.h oder none.
//   quick_cast = 0|1                  Taste eines Kunstplatzes wirkt die Kunst sofort auf den Zeiger (Vorgabe 0).
//   damage_meter = 0|1                Schadensanzeige oben im Bild (Vorgabe 0).
//   minimap = 0|1                     kleine Karte oben rechts (Vorgabe 0, nie im Original-Modus).
//   shared_chest = 1|0                gemeinsame Truhe aller Helden (Datei shared_chest.rsc neben der sacred.ini, im
//                                     internen Menü Reiter Spiel "Gemeinsame Truhe öffnen"; Vorgabe 1); im
//                                     Original-Modus, unter dem Autopiloten und als Gast im Mehrspieler ohne Wirkung
//   performance_display = off|small|detailed  frames per second and latency over the picture (Ctrl+F11 switches)
//   performance_corner  = top_left|top_right|bottom_left|bottom_right (default top_right)
//   menu_key     = F10               Taste des internen Menüs im Spiel (ui/internal_menu.h): Name wie in
//                                     ui/key_names.h, erlaubt sind F1 bis F7, F10 bis F12, Insert, Delete, Home, End,
//                                     Pause, ScrollLock, Backquote; Option -menukey geht vor
#include <string>
#include <utility>
#include <vector>

#include "gfx/types.h"
#include "re/ini.h"
#include "re/perf.h"
#include "rules/loot_filter.h"
#include "ui/key_binds.h"

namespace sacred {

constexpr int kLootMaxValue = 100000000;  // Obergrenze von loot_min_value

// Die Werte des Optionsfensters des Originals (docs/module-ui.md "Optionsfenster"), Einheiten wie dort in der
// Settings.cfg (Schlüssel in Klammern); die Engine schreibt sie klein in sacred.ini.
struct GameOptions {
    int detail_level = 2;   // DETAILLEVEL 0..2
    int map_alpha = 127;    // MINIMAP_ALPHA 0..254
    int sfx_volume = 64;    // SFXVOLUME 0..125
    int voice_volume = 64;  // VOICEVOLUME 0..125
    int pickup_anim = 1;    // PICKUPANIM 0|1
    int pickup_auto = 0;    // Collect filter: 0 all, 1 selected loot, 2 gold
    int sound = 1;          // SOUND 0|1
    int sound_quality = 2;  // SOUNDQUALITY 0..2
    int auto_track = 1;     // AUTOTRACKENEMY 0|1, Vorgabe 1 (Exe 0x81409D schreibt 1, wenn der Schlüssel fehlt)
    // AUTOSAVE 0|1, Vorgabe 1: ohne Schlüssel gibt der Getter 1 (0x81B88C), schreibt dabei aber 0 in den Speicher
    // (0x81B83F), ein zweites Lesen im selben Lauf ergibt also 0. Die Engine behält 1 (erstes Öffnen wie im Orakel).
    int autosave = 1;
    int explore_map = 1;   // EXPLOREMAP 0|1
    int violence = 0;      // VIOLENCE 0|1
    int fsaa = 0;          // FSAA_FILTER 0|1
    int net_speed = 2;     // NETWORK_SPEEDSETTINGS 2 DSL, 1 ISDN
    int screen_quake = 1;  // SCREEN_QUAKE 0|1 (0x81DDE0), not in the original's options window
    bool operator==(const GameOptions& o) const {
        return detail_level == o.detail_level && map_alpha == o.map_alpha && sfx_volume == o.sfx_volume &&
               voice_volume == o.voice_volume && pickup_anim == o.pickup_anim && pickup_auto == o.pickup_auto &&
               sound == o.sound && sound_quality == o.sound_quality && auto_track == o.auto_track &&
               autosave == o.autosave && explore_map == o.explore_map && violence == o.violence && fsaa == o.fsaa &&
               net_speed == o.net_speed && screen_quake == o.screen_quake;
    }
};

// Zeigt das Original die Zeile "Gewaltdarstellung"? Nur, wenn seine Settings.cfg VIOLENCE nennt und nicht als 2
// (0x81A180). settings_cfg ist deren Inhalt.
bool original_shows_violence(const std::string& settings_cfg);
// Has the original's Settings.cfg a COMPAT_VIDEO value? Then it stretches its films over the whole screen, without one
// it draws them shifted up (video/movie_screen.h, FilmPlacement).
bool original_compat_video(const std::string& settings_cfg);

struct UiSettings {
    GameOptions opt;
    int width = 1280;
    int height = 720;
    WindowMode mode = WindowMode::Windowed;
    bool vsync = true;
    float ui_scale = 1.5f;  // Höchstfaktor, Vorgabe 1,5 (große Schirme); 0 = automatisch einpassen
    bool ui_integer = false;
    // Prozent. Vorgabe 51 = MUSICVOLUME 64 des Originals (Exe 0x81B226), der Knopf steht wie bei Effekten und Sprache.
    int music_volume = 51;
    bool original_mode =
        false;  // Original-Modus: 1024x768, ohne eigene Ergänzungen, Filme wie im Original; -original erzwingt
    bool skip_intro = true;  // Intro-Filme überspringen (Logos beim Start, Intro beim neuen Spiel); -skipintro erzwingt
    std::string renderer = "auto";
    std::string master_server =
        "games.devnetik.de:26181";  // Master-Server im Container (games.devnetik.de); leer: keiner
    std::string player_name;
    int net_port = 26180;
    bool match_report = false;  // anonymous report after a hosted game, only with the consent of the player
    bool cheats = false;        // unlocks the Cheats tab of the in-game menu
    bool export_original_saves = true;
    bool waypoint_map =
        false;            // Teleportersteine: Ziel auf der Weltkarte wählen statt in der Liste (nie im Original-Modus)
    int menu_key = 0x79;  // Taste des internen Menüs, Windows-Tastencode (VK_F10)
    // Auto-Save der Engine (flow/autosave.h). Getrennt von opt.autosave, den Speicherpunkten der Quests des Originals.
    bool modern_autosave = true;
    int autosave_minutes = 5;
    int autosave_slots = 3;
    bool autosave_wait_combat = true;
    // Tooltip mit Vergleich zum Getragenen (hud/item_tip_compare.cpp); gilt nie im Original-Modus
    // (rules::compare_tooltip_active)
    bool compare_tooltip = true;
    // Lootfilter für die Namen liegender Gegenstände (rules/loot_filter.h); gilt nie im Original-Modus
    rules::LootFilterConfig loot;
    int loot_key = 'X';  // gehaltene Taste zeigt alle Namen (Windows-Tastencode)
    // Erfolge (game/achievements.h): gilt nie im Original-Modus (game::achievements_active)
    bool achievements = true;
    // Gemeinsame Truhe (game/shared_chest.h, Karte 3349); gilt nie im Original-Modus (game::shared_chest_active)
    bool shared_chest = true;
    // The keys (ui/key_binds.h). Original mode takes the layout of the original and the keys the player has chosen.
    KeyLayout key_layout = KeyLayout::Modern;
    KeyBinds keys;  // in key_layout
    bool quick_cast = false;
    // Schadensanzeige (app/stats_play.h, Karte 3345); gilt nie im Original-Modus
    bool damage_meter = false;
    bool minimap = false;  // Minikarte (hud/overview_map.h, Karte 3350); gilt nie im Original-Modus
    // Frame rate and latency over the picture (anvil re/perf.h), also in original mode: a tool, not part of the game.
    re::perf::Level performance_display = re::perf::kDefaultLevel;
    re::perf::Corner performance_corner = re::perf::kDefaultCorner;

    DisplaySettings display() const {
        DisplaySettings d;
        d.mode = mode;
        d.width = width;
        d.height = height;
        d.vsync = vsync;
        return d;
    }
    bool operator==(const UiSettings& o) const {
        return width == o.width && height == o.height && mode == o.mode && vsync == o.vsync && ui_scale == o.ui_scale &&
               ui_integer == o.ui_integer && music_volume == o.music_volume && skip_intro == o.skip_intro &&
               original_mode == o.original_mode && renderer == o.renderer && master_server == o.master_server &&
               player_name == o.player_name && net_port == o.net_port && match_report == o.match_report &&
               cheats == o.cheats && export_original_saves == o.export_original_saves &&
               waypoint_map == o.waypoint_map && menu_key == o.menu_key && modern_autosave == o.modern_autosave &&
               autosave_minutes == o.autosave_minutes && autosave_slots == o.autosave_slots &&
               autosave_wait_combat == o.autosave_wait_combat && compare_tooltip == o.compare_tooltip &&
               loot == o.loot && loot_key == o.loot_key && achievements == o.achievements &&
               shared_chest == o.shared_chest && damage_meter == o.damage_meter && minimap == o.minimap &&
               key_layout == o.key_layout && keys == o.keys && quick_cast == o.quick_cast && opt == o.opt &&
               performance_display == o.performance_display && performance_corner == o.performance_corner;
    }
    bool operator!=(const UiSettings& o) const { return !(*this == o); }
};

// Every key of the file with the text of its value in s, in the order of a new file.
std::vector<std::pair<std::string, std::string>> settings_values(const UiSettings& s);
// A text of the file as the engine sees it: every key in section "". settings_ini_text gives the text back.
re::IniFile settings_ini(const std::string& text);
std::string settings_ini_text(const re::IniFile& ini);

// The text of the file with the values of s. existing keeps what is not a value of s; empty gives a new file.
std::string format_settings(const UiSettings& s, const std::string& existing = std::string());
// Liest einen Text über die Werte in base (fehlende Schlüssel behalten ihren Wert).
UiSettings parse_settings(const std::string& text, const UiSettings& base = UiSettings());

// false, wenn die Datei fehlt oder nicht lesbar ist (out bleibt dann unverändert).
bool load_settings(const std::string& path, UiSettings* out);
// false, wenn nicht geschrieben werden konnte.
bool save_settings(const std::string& path, const UiSettings& s);

// What tells an unattended run apart (handbook 10).
struct RunSwitches {
    bool autopilot = false;  // also the showcase
    bool shot = false, quit = false, background = false;
    bool script = false;
    bool script_input = false;  // a person plays on beside the script (-script-input: try spots)
    bool ini_given = false;     // -ini names the file, so the run uses it
};

// Is the settings file read and written? Unattended runs keep the defaults, so that a picture or a test does not
// depend on what somebody last set in the options.
bool settings_file_used(const RunSwitches& run);

// sacred.ini in program_directory(), in the user folder if that is read only (core/folders.h)
std::string default_settings_path();

const char* window_mode_key(WindowMode m);

}  // namespace sacred
