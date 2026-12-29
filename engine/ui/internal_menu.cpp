#include "ui/internal_menu.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <optional>

#include "ui/key_names.h"
#include "ui/widgets.h"

namespace sacred {
namespace {

using re::menu::Entry;
using re::menu::Kind;
using re::menu::Nav;

// Namen der Auswahllisten: die der Einstellungsdatei (ui_scale) bzw. des Schalters (Entwickler), zugleich der
// Schlüssel für die Beschriftung.
constexpr const char* kScaleNames[] = {"auto", "1", "1.5", "2", "2.5", "3", "4"};  // wie die Liste des Launchers
constexpr const char* kWeatherNames[] = {"sectors", "rain", "fog", "snow", "none"};
constexpr const char* kTurboNames[] = {"off", "4", "8", "16"};
constexpr const char* kLootModeNames[] = {"off", "dim", "hide"};                    // wie rules::loot_mode_name
constexpr const char* kLootQualityNames[] = {"normal", "magic", "rare", "unique"};  // wie rules::loot_tier_name

// Persistierte Zeilen: Schlüssel der sacred.ini ist die Kennung, der Abschnitt bleibt leer (die Datei kennt keine).
Entry ini_entry(const char* id, const char* tab, Kind kind, int def) {
    Entry e{id, tab, kind};
    e.section = "";
    e.key = id;
    e.def = def;
    return e;
}
Entry ini_toggle(const char* id, const char* tab, int def) {
    return ini_entry(id, tab, Kind::Toggle, def);
}
struct Range {
    int lo, hi, step;
};
Entry ini_number(const char* id, const char* tab, int def, Range r) {
    Entry e = ini_entry(id, tab, Kind::Number, def);
    e.min = r.lo, e.max = r.hi, e.step = r.step;
    return e;
}
template <size_t N>
Entry ini_choice(const char* id, const char* tab, const char* const (&names)[N], int def) {
    Entry e = ini_entry(id, tab, Kind::Choice, def);
    e.names = names;
    e.max = int(N) - 1;
    return e;
}
// Zeilen der Entwickler-Reiter: nicht gespeichert (kein Abschnitt).
Entry dev(const char* id, const char* tab, Kind kind, int def = 0) {
    Entry e{id, tab, kind};
    e.def = def;
    e.developer = true;
    return e;
}
Entry dev_number(const char* id, const char* tab, int def, Range r) {
    Entry e = dev(id, tab, Kind::Number, def);
    e.min = r.lo, e.max = r.hi;
    return e;
}
Entry dev_choice(const char* id, const char* tab, const char* const* names, int count) {
    Entry e = dev(id, tab, Kind::Choice);
    e.names = names;
    e.max = count - 1;
    return e;
}

// Die Zeilen des Reiters Spiel.
void add_game_entries(std::vector<Entry>& v) {
    v.push_back(ini_toggle("autosave", "game", 1));
    v.push_back(ini_toggle("modern_autosave", "game", 1));
    v.push_back(ini_number("autosave_minutes", "game", 5, {1, 60, 1}));
    v.push_back(ini_number("autosave_slots", "game", 3, {1, 10, 1}));
    v.push_back(ini_toggle("autosave_wait_combat", "game", 1));
    v.push_back(Entry{"autosave_now", "game", Kind::Action});
    v.push_back(ini_toggle("explore_map", "game", 1));
    v.push_back(ini_toggle("pickup_anim", "game", 1));
    v.push_back(ini_number("pickup_auto", "game", 0, {0, 2, 1}));
    v.push_back(ini_toggle("auto_track", "game", 1));
    v.push_back(ini_toggle("compare_tooltip", "game", 1));
    v.push_back(ini_choice("loot_filter", "game", kLootModeNames, 0));
    v.push_back(ini_choice("loot_min_quality", "game", kLootQualityNames, 1));
    v.push_back(ini_toggle("achievements", "game", 1));
    v.push_back(Entry{"achievements_list", "game", Kind::Action});
    v.push_back(Entry{"stats_list", "game", Kind::Action});
    v.push_back(ini_toggle("damage_meter", "game", 0));
    v.push_back(ini_toggle("minimap", "game", 0));
    v.push_back(ini_toggle("shared_chest", "game", 1));
    v.push_back(Entry{"shared_chest_open", "game", Kind::Action});
}

// Teleporter tab: the groups of flow::PlaceGroup, the hero after the jump, the classes of a new hero.
constexpr const char* kGroupNames[] = {"tp_waystones", "tp_surface", "tp_interiors"};
constexpr const char* kHeroNames[] = {"tp_carried", "tp_new", "tp_all"};
constexpr const char* kClassNames[] = {"seraphim", "gladiator", "mage",  "darkelf",
                                       "woodelf",  "vampiress", "dwarf", "daemon"};
constexpr uint32_t kClassIds[] = {1, 2, 3, 4, 5, 6, 8, 9};  // Creature.pak, game/start.cpp

// Zeilen, deren Wert das Menü nicht selbst hält: Zustand der Cheats (die Wirkung bleibt bei flow::apply_cheat) und
// Schalter der Entwickler. Reihenfolge wie snapshot_.
constexpr const char* kTracked[] = {"god", "kill", "unseen", "speed", "dev_weather", "dev_turbo", "dev_daytime"};
constexpr size_t kTrackedCheats = 4;  // die ersten vier sind Cheats

struct Text {
    const char* id;
    const char* en;
    const char* de;
};

constexpr Text kLabels[] = {
    // Reiter
    {"ui", "Interface", "Oberfläche"},
    {"graphics", "Graphics", "Grafik"},
    {"sound", "Sound", "Ton"},
    {"controls", "Controls", "Steuerung"},
    {"game", "Game", "Spiel"},
    {"cheats", "Cheats", "Cheats"},
    {"teleport", "Teleporters", "Teleporter"},
    {"developer", "Developer", "Entwickler"},
    // Werte
    {"on", "on", "an"},
    {"off", "off", "aus"},
    {"auto", "auto", "automatisch"},
    {"1", "1x", "1x"},
    {"1.5", "1.5x", "1,5x"},
    {"2", "2x", "2x"},
    {"2.5", "2.5x", "2,5x"},
    {"3", "3x", "3x"},
    {"4", "4x", "4x"},
    {"8", "8x", "8x"},
    {"16", "16x", "16x"},
    {"sectors", "From the sectors", "Nach den Sektoren"},
    {"rain", "Rain", "Regen"},
    {"fog", "Fog", "Nebel"},
    {"snow", "Snow", "Schnee"},
    {"none", "None", "Keines"},
    {"dim", "Dimmed", "Abgedunkelt"},
    {"hide", "Hidden", "Versteckt"},
    {"normal", "Normal", "Normal"},
    {"magic", "Magic", "Magisch"},
    {"rare", "Rare", "Selten"},
    {"unique", "Unique", "Einzigartig"},
    // Zeilen: Oberfläche, Grafik, Ton, Steuerung, Spiel
    {"ui_scale", "Interface size", "Oberflächengröße"},
    {"ui_integer", "Whole-number size only", "Nur ganzzahlige Größe"},
    {"vsync", "Vertical sync", "Vertikale Synchronisation"},
    {"detail_level", "Detail level", "Detailstufe"},
    {"fsaa", "Smooth edges (FSAA)", "Kantenglättung (FSAA)"},
    {"map_alpha", "Map opacity", "Deckkraft der Karte"},
    {"screen_quake", "Screen quake", "Beben des Bildes"},
    {"music_volume", "Music volume", "Musiklautstärke"},
    {"sfx_volume", "Effects volume", "Effektlautstärke"},
    {"voice_volume", "Voice volume", "Sprachlautstärke"},
    {"menu_key", "Key of this menu", "Taste dieses Menüs"},
    {"quick_cast", "Quick cast", "Quick cast"},
    {"keys2", "2nd keys", "Zweittasten"},
    {"autosave", "Quest save points (original Autosave)", "Speicherpunkte der Quests (Autosave des Originals)"},
    {"modern_autosave", "Auto-save (engine)", "Auto-Save (Engine)"},
    {"autosave_minutes", "Auto-save every (minutes)", "Auto-Save alle (Minuten)"},
    {"autosave_slots", "Auto-save slots", "Plätze des Auto-Saves"},
    {"autosave_wait_combat", "Auto-save waits for combat to end", "Auto-Save wartet das Kampfende ab"},
    {"autosave_now", "Save now", "Jetzt speichern"},
    {"explore_map", "Map shows explored ground", "Karte zeigt Erkundetes"},
    {"pickup_anim", "Pick-up animation", "Aufheb-Animation"},
    {"pickup_auto", "Pick up automatically", "Automatisch aufheben"},
    {"auto_track", "Track the attacked enemy", "Angegriffenen Gegner verfolgen"},
    {"compare_tooltip", "Item tooltip compares with worn", "Tooltip vergleicht mit Getragenem"},
    {"performance_display", "Performance display", "Leistungsanzeige"},
    {"performance_corner", "Corner of the display", "Ecke der Anzeige"},
    {"small", "small", "klein"},
    {"detailed", "detailed", "ausführlich"},
    {"top_left", "top left", "oben links"},
    {"top_right", "top right", "oben rechts"},
    {"bottom_left", "bottom left", "unten links"},
    {"bottom_right", "bottom right", "unten rechts"},
    {"loot_filter", "Unwanted loot names on the ground", "Namen ungewollter Beute am Boden"},
    {"loot_min_quality", "Loot below this quality is unwanted", "Beute unter dieser Qualität ist ungewollt"},
    {"achievements", "Achievements (engine)", "Erfolge (Engine)"},
    {"achievements_list", "Show achievements", "Erfolge anzeigen"},
    {"stats_list", "Show session statistics", "Sitzungsstatistik anzeigen"},
    {"stats_title", "Session and loot", "Sitzung und Beute"},
    {"damage_meter", "Damage meter (engine)", "Schadensanzeige (Engine)"},
    {"minimap", "Minimap (engine)", "Minikarte (Engine)"},
    {"achievements_title", "Achievements", "Erfolge"},
    {"achievements_close", "Close", "Schließen"},
    {"shared_chest", "Shared chest for all heroes", "Gemeinsame Truhe aller Helden"},
    {"shared_chest_open", "Open the shared chest", "Gemeinsame Truhe öffnen"},
    // Cheats
    {"god", "Invulnerable", "Unverwundbar"},
    {"kill", "One hit kills", "Ein Schlag tötet"},
    {"unseen", "Enemies ignore the hero", "Gegner bemerken den Helden nicht"},
    {"speed", "Walk speed", "Lauftempo"},
    {"heal", "Heal", "Heilen"},
    {"killall", "Kill all in sight", "Alle in Sicht töten"},
    {"level", "Level up", "Stufe aufsteigen"},
    {"attr", "+5 attribute points", "+5 Attributpunkte"},
    {"skill", "+5 skill points", "+5 Fertigkeitspunkte"},
    {"gold1", "+1000 gold", "+1000 Gold"},
    {"gold2", "+10000 gold", "+10000 Gold"},
    {"arts", "Learn all combat arts", "Alle Kampfkünste lernen"},
    {"item_type", "Item type number", "Gegenstand, Typnummer"},
    {"item_give", "Give the item", "Gegenstand geben"},
    // Teleporter
    {"tp_group", "Where", "Wohin"},
    {"tp_waystones", "Waystones", "Teleportersteine"},
    {"tp_surface", "Areas of the world", "Gebiete der Welt"},
    {"tp_interiors", "Caves and dungeons", "Höhlen und Verliese"},
    {"tp_place", "Place", "Ort"},
    {"tp_hero", "Hero after the jump", "Held nach dem Sprung"},
    {"tp_carried", "As carried", "Wie getragen"},
    {"tp_new", "As in a new game", "Wie im neuen Spiel"},
    {"tp_all", "Everything", "Alles"},
    {"tp_class", "Class of a new hero", "Klasse eines neuen Helden"},
    {"seraphim", "Seraphim", "Seraphim"},
    {"gladiator", "Gladiator", "Gladiator"},
    {"mage", "Battle Mage", "Kampfmagier"},
    {"darkelf", "Dark Elf", "Dunkelelf"},
    {"woodelf", "Wood Elf", "Waldelfe"},
    {"vampiress", "Vampiress", "Vampirin"},
    {"dwarf", "Dwarf", "Zwerg"},
    {"daemon", "Daemon", "Dämonin"},
    {"tp_go", "Jump", "Springen"},
    // Entwickler
    {"dev_weather", "Weather", "Wetter"},
    {"dev_turbo", "Time lapse (draw every Nth frame)", "Zeitraffer (jedes N-te Bild)"},
    {"dev_daytime", "Hour of the day", "Tageszeit (Stunde)"},
};

// Was eine Zeile bedeutet, wenn der Name nicht reicht.
constexpr Text kHints[] = {
    {"tp_place", "Left and right step through the list; digits and Enter go to a number.",
     "Links und rechts blättern; Ziffern und Enter gehen zu einer Nummer."},
    {"tp_hero", "From the main menu a new hero is made in every case.",
     "Aus dem Hauptmenü entsteht in jedem Fall ein neuer Held."},
    {"pickup_auto", "0 everything, 1 gold and unique items, 2 gold only.",
     "0 alles, 1 Gold und Einzigartiges, 2 Gold."},
    {"detail_level", "0 low, 1 medium, 2 high.", "0 niedrig, 1 mittel, 2 hoch."},
    {"screen_quake", "Heavy landings, explosions and the steps of big demons shake the picture.",
     "Schwere Landungen, Explosionen und die Schritte großer Dämonen lassen das Bild beben."},
    {"autosave", "The quest scripts save at their save points, as in the original. Not the engine auto-save.",
     "Die Quests speichern an ihren Speicherpunkten wie im Original. Nicht der Auto-Save der Engine."},
    {"modern_autosave", "Extra of the engine, never in original mode. Slots 90 to 99 are its own.",
     "Extra der Engine, nie im Original-Modus. Die Plätze 90 bis 99 gehören ihm."},
    {"autosave_minutes", "1 to 60, counted in active play time (no window, no menu).",
     "1 bis 60, gezählt in aktiver Spielzeit (kein Fenster, kein Menü)."},
    {"autosave_slots", "1 to 10, rotating over the highest of slots 90 to 99; the oldest is replaced.",
     "1 bis 10, rotiert über die obersten der Plätze 90 bis 99, der älteste wird ersetzt."},
    {"autosave_wait_combat", "Saves 3 seconds after the fight, after 180 seconds at the latest.",
     "Speichert 3 Sekunden nach dem Kampf, spätestens nach 180 Sekunden."},
    {"autosave_now", "Same as F6. Saves into the next auto-save slot, also during a fight.",
     "Wie F6. Speichert in den nächsten Platz des Auto-Saves, auch im Kampf."},
    {"performance_display", "Frames per second and latency. Ctrl+F11 switches it.",
     "Bilder je Sekunde und Latenz. Strg+F11 schaltet um."},
    {"compare_tooltip", "Shows what is better or worse than the worn item. No effect in original mode.",
     "Zeigt, was besser oder schlechter ist als das Getragene. Im Original-Modus ohne Wirkung."},
    {"loot_filter",
     "Dims or hides the names. Hold the loot key (default X) to see all. Picking up is unaffected. Never in original "
     "mode.",
     "Dunkelt Namen ab oder blendet sie aus. Taste loot_key (Vorgabe X) halten zeigt alle. Aufheben bleibt. Nie im "
     "Original-Modus."},
    {"loot_min_quality", "More rules in sacred.ini (loot_hide_types, loot_min_value). Gold and unique items stay.",
     "Weitere Regeln in der sacred.ini (loot_hide_types, loot_min_value). Gold und Einzigartiges bleiben."},
    {"achievements", "Extra of the engine, never in original mode. Counts per hero, also in achievements.json.",
     "Extra der Engine, nie im Original-Modus. Zählt je Held, auch in achievements.json."},
    {"stats_list", "Kills, gold, damage and the loot log of this game. Esc or Enter goes back.",
     "Gegner, Gold, Schaden und Beute-Protokoll dieser Partie. Esc oder Enter geht zurück."},
    {"minimap", "Small map at the top right, never in original mode.",
     "Kleine Karte oben rechts, nie im Original-Modus."},
    {"damage_meter", "Damage per second over 5 s at the top, never in original mode.",
     "Schaden je Sekunde über 5 s oben im Bild, nie im Original-Modus."},
    {"achievements_list", "Read-only list with progress. Esc or Enter goes back.",
     "Nur lesende Liste mit Fortschritt. Esc oder Enter geht zurück."},
    {"shared_chest",
     "Extra of the engine, never in original mode. One chest file shared by all heroes of this account.",
     "Extra der Engine, nie im Original-Modus. Eine Truhendatei, die alle Helden dieses Kontos teilen."},
    {"shared_chest_open", "Click a backpack item to put it in, click a chest item to take it out. Not in a fight.",
     "Gegenstand im Rucksack anklicken legt ihn ein, in der Truhe anklicken nimmt ihn heraus. Nicht im Kampf."},
    {"item_type", "Type digits, then Enter or Give the item.", "Ziffern tippen, dann Enter oder Gegenstand geben."},
    {"speed", "1 to 10, type digits and Enter for an exact value.",
     "1 bis 10, Ziffern und Enter für einen genauen Wert."},
    {"arts", "Cannot be undone in this game.", "Lässt sich in diesem Spiel nicht zurücknehmen."},
    {"dev_daytime", "Sets the clock shown and the light, not the game time.",
     "Stellt Uhr und Licht, nicht die Spielzeit."},
};

// Zeilen, die erst nach einem Neustart wirken bzw. die das Spiel noch nicht auswertet (wie die Zeilen des
// Optionsfensters des Originals: gespeichert, ohne Wirkung; docs/launcher.md Reiter Controls).
constexpr const char* kRestart[] = {"vsync"};
constexpr const char* kNoEffect[] = {"detail_level", "fsaa",        "voice_volume", "sound",
                                     "pickup_anim",  "pickup_auto", "auto_track"};

template <size_t N>
bool listed(const char* const (&list)[N], const std::string& id) {
    for (const char* s : list)
        if (id == s) return true;
    return false;
}

const Text* find_text(const Text* list, size_t n, const std::string& id) {
    for (size_t i = 0; i < n; ++i)
        if (id == list[i].id) return &list[i];
    return nullptr;
}

const Entry* entry_of(const std::string& id) {
    for (const Entry& e : InternalMenu::entries())
        if (id == e.id) return &e;
    return nullptr;
}

// Maße in virtuellen Pixeln (1024x768 wie ui/ui.h).
constexpr float kW = 640.0f, kX = (1024.0f - kW) * 0.5f, kTop = 70.0f;
constexpr float kPad = 22.0f, kTabH = 26.0f, kRowH = 24.0f, kFootH = 62.0f, kGap = 8.0f, kValW = 200.0f;
constexpr float kArrowW = 30.0f;  // Breite der Klickfläche der Pfeile links und rechts vom Wert
constexpr uint32_t kText = 0xFFFFFFFFu, kHover = 0xFFFFFF80u, kOn = 0xFF80FF80u, kDim = 0xFFB0B0B0u;
constexpr size_t kMaxDigits = 6;

TextStyle row_style() {
    TextStyle st = style_font1();
    st.literal = true;
    return st;
}
TextStyle small_style() {
    TextStyle st = style_font7();
    st.literal = true;
    return st;
}

}  // namespace

IniMap ini_lines(const std::string& text) {
    IniMap m;
    for (const auto& line : settings_lines(text))
        if (!line.first.empty()) m[line.first] = line.second;
    return m;
}

std::string ini_text(const IniMap& m) {
    std::string out;
    for (const auto& kv : m) out += kv.first + " = " + kv.second + "\n";
    return out;
}

re::menu::Store ini_store(IniMap& m) {
    re::menu::Store s;
    s.read = [&m](const char*, const char* key) -> std::optional<std::string> {
        const auto it = m.find(key);
        if (it == m.end()) return std::nullopt;
        return it->second;
    };
    s.write = [&m](const char*, const char* key, const std::string& value) { m[key] = value; };
    return s;
}

const std::vector<Entry>& InternalMenu::entries() {
    static const std::vector<Entry> list = [] {
        std::vector<Entry> v;
        // Oberfläche
        Entry scale = ini_entry("ui_scale", "ui", Kind::Choice, 0);
        scale.names = kScaleNames;
        scale.max = int(std::size(kScaleNames)) - 1;
        v.push_back(scale);
        v.push_back(ini_toggle("ui_integer", "ui", 0));
        for (const Entry& e : re::perf::menu_entries("ui", "engine")) v.push_back(e);
        // Grafik
        v.push_back(ini_toggle("vsync", "graphics", 1));
        v.push_back(ini_number("detail_level", "graphics", 2, {0, 2, 1}));
        v.push_back(ini_toggle("fsaa", "graphics", 0));
        v.push_back(ini_number("map_alpha", "graphics", 127, {0, 254, 10}));
        v.push_back(ini_toggle("screen_quake", "graphics", 1));
        // Ton
        v.push_back(ini_number("music_volume", "sound", 51, {0, 100, 5}));
        v.push_back(ini_number("sfx_volume", "sound", 64, {0, 125, 5}));
        v.push_back(ini_number("voice_volume", "sound", 64, {0, 125, 5}));
        v.push_back(ini_toggle("sound", "sound", 1));
        // Steuerung
        v.push_back(ini_entry("menu_key", "controls", Kind::Key, 0x79));
        v.push_back(ini_toggle("quick_cast", "controls", 0));
        for (const KeyActionInfo& a : kKeyActions) v.push_back(ini_entry(a.id, "controls", Kind::Key, a.def));
        for (const KeyActionInfo& a : kKeyActions) v.push_back(ini_entry(a.id2, "keys2", Kind::Key, 0));
        // Spiel
        add_game_entries(v);
        // Cheats
        v.push_back(dev("god", "cheats", Kind::Toggle));
        v.push_back(dev("kill", "cheats", Kind::Toggle));
        v.push_back(dev("unseen", "cheats", Kind::Toggle));
        v.push_back(dev_number("speed", "cheats", 1, {1, 10, 1}));
        v.push_back(dev("heal", "cheats", Kind::Action));
        v.push_back(dev("killall", "cheats", Kind::Action));
        v.push_back(dev("level", "cheats", Kind::Action));
        v.push_back(dev("attr", "cheats", Kind::Action));
        v.push_back(dev("skill", "cheats", Kind::Action));
        v.push_back(dev("gold1", "cheats", Kind::Action));
        v.push_back(dev("gold2", "cheats", Kind::Action));
        v.push_back(dev("arts", "cheats", Kind::Action));
        v.push_back(dev_number("item_type", "cheats", 3015, {0, 999999, 1}));
        v.push_back(dev("item_give", "cheats", Kind::Action));
        // Teleporter
        v.push_back(dev_choice("tp_group", "teleport", kGroupNames, int(std::size(kGroupNames))));
        v.push_back(dev_number("tp_place", "teleport", 1, {1, 999, 1}));
        v.push_back(dev_choice("tp_hero", "teleport", kHeroNames, int(std::size(kHeroNames))));
        v.push_back(dev_choice("tp_class", "teleport", kClassNames, int(std::size(kClassNames))));
        v.push_back(dev("tp_go", "teleport", Kind::Action));
        // Entwickler
        v.push_back(dev_choice("dev_weather", "developer", kWeatherNames, int(std::size(kWeatherNames))));
        v.push_back(dev_choice("dev_turbo", "developer", kTurboNames, int(std::size(kTurboNames))));
        v.push_back(dev_number("dev_daytime", "developer", 12, {0, 23, 1}));
        return v;
    }();
    return list;
}

std::string InternalMenu::label_of(MenuLanguage l, const std::string& id) {
    for (const KeyActionInfo& a : kKeyActions)
        if (id == a.id || id == a.id2) return l == MenuLanguage::German ? a.de : a.en;
    const Text* t = find_text(kLabels, std::size(kLabels), id);
    if (!t) return std::string();
    return l == MenuLanguage::German ? t->de : t->en;
}

std::string InternalMenu::hint_of(MenuLanguage l, const std::string& id) {
    const bool de = l == MenuLanguage::German;
    std::string out;
    if (const Text* t = find_text(kHints, std::size(kHints), id)) out = de ? t->de : t->en;
    const char* note = nullptr;
    if (listed(kRestart, id))
        note = de ? "Wirkt nach einem Neustart." : "Takes effect after a restart.";
    else if (listed(kNoEffect, id))
        note = de ? "Wird gespeichert, das Spiel wertet es noch nicht aus." : "Saved; the game does not use it yet.";
    if (note) out += (out.empty() ? "" : " ") + std::string(note);
    return out;
}

InternalMenu::InternalMenu()
    : menu_(entries(), [this] {
          re::menu::Hooks h;
          h.label = [this](std::string_view id) {
              const std::string text = label_of(language_, std::string(id));
              return text.empty() ? std::string(id) : text;
          };
          h.key_name = [](int vk) { return sacred::key_name(vk); };
          h.key_code = [](std::string_view name) { return sacred::key_code(std::string(name)); };
          h.act = [this](const char* id) { act(id); };
          return h;
      }()) {
    snapshot_.assign(std::size(kTracked), 0);
    load(UiSettings());
}

void InternalMenu::set_developer(bool on) {
    if (on == developer_) return;  // called every frame
    developer_ = on;
    menu_.set_developer(on);
    if (!on) edit_.clear();
}

void InternalMenu::close() {
    menu_.close();
    page_.close();
    edit_.clear();
}

bool InternalMenu::back() {
    if (!menu_.is_open()) return false;
    if (page_.is_open()) {
        page_.close();
        return true;
    }
    if (!edit_.empty())
        edit_.clear();
    else
        menu_.nav(Nav::Back);  // bricht die Tastenfangzeile ab, sonst schließt es
    return true;
}

void InternalMenu::load(const UiSettings& s) {
    base_ = s;
    kv_ = ini_lines(format_settings(s));
    IniMap read = kv_;
    menu_.load(ini_store(read));
    // Das Menü schreibt nur Geändertes (ein ui_scale von 1.25, den die Liste nicht kennt, bleibt so stehen); canon_
    // merkt, was schon übernommen ist.
    canon_.clear();
    dirty_ = false;
}

bool InternalMenu::take_settings(UiSettings* out) {
    if (!dirty_) return false;
    dirty_ = false;
    *out = base_;
    return true;
}

std::vector<MenuCommand> InternalMenu::take_commands() {
    std::vector<MenuCommand> out;
    out.swap(commands_);
    return out;
}

void InternalMenu::persist() {
    bool changed = false;
    re::menu::Store st;
    st.read = [](const char*, const char*) { return std::optional<std::string>(); };
    st.write = [this, &changed](const char*, const char* key, const std::string& v) {
        const auto it = canon_.find(key);
        if (it != canon_.end() && it->second == v) return;
        canon_[key] = v;
        kv_[key] = v;
        changed = true;
    };
    menu_.save(st);
    if (changed) {
        base_ = parse_settings(ini_text(kv_), base_);
        dirty_ = true;
    }
}

void InternalMenu::sync_cheats(const Cheats& c) {
    menu_.set("god", c.god ? 1 : 0);
    menu_.set("kill", c.kill ? 1 : 0);
    menu_.set("unseen", c.unseen ? 1 : 0);
    menu_.set("speed", int(std::lround(c.speed)));
}

void InternalMenu::before() {
    for (size_t i = 0; i < std::size(kTracked); ++i) snapshot_[i] = menu_.value(kTracked[i]);
}

// Aus geänderten Zeilen der Entwickler-Reiter werden Befehle; der Wert der Cheats kehrt zurück, bis die Wirkung ihn
// über sync_cheats meldet.
void InternalMenu::after() {
    for (size_t i = 0; i < std::size(kTracked); ++i) {
        const std::string id = kTracked[i];
        const int now = menu_.value(kTracked[i]);
        if (now == snapshot_[i]) continue;
        MenuCommand c;
        if (id == "god")
            c.cheat = CheatCommand{CheatKind::God, 0};
        else if (id == "kill")
            c.cheat = CheatCommand{CheatKind::Kill, 0};
        else if (id == "unseen")
            c.cheat = CheatCommand{CheatKind::Unseen, 0};
        else if (id == "speed")
            c.cheat = CheatCommand{CheatKind::Speed, now};
        else {
            c.kind = MenuCommand::Kind::Set;
            c.id = id;
            c.value = now;
            const Entry* e = entry_of(id);
            if (e && e->names) c.text = e->names[std::clamp(now, 0, e->max)];
        }
        commands_.push_back(c);
        if (i < kTrackedCheats) menu_.set(kTracked[i], snapshot_[i]);
    }
    clamp_place();
    persist();
}

void InternalMenu::set_places(std::vector<flow::Place> places) {
    places_ = std::move(places);
    clamp_place();
}

int InternalMenu::places_in_group() const {
    const auto group = flow::PlaceGroup(menu_.value("tp_group"));
    return int(
        std::count_if(places_.begin(), places_.end(), [group](const flow::Place& p) { return p.group == group; }));
}

// A new group starts at its first place; the number never runs past the last one.
void InternalMenu::clamp_place() {
    const int group = menu_.value("tp_group");
    if (group != group_) menu_.set("tp_place", 1);
    group_ = group;
    const int count = places_in_group();
    if (count > 0 && menu_.value("tp_place") > count) menu_.set("tp_place", count);
}

const flow::Place* InternalMenu::selected_place() const {
    const auto group = flow::PlaceGroup(menu_.value("tp_group"));
    int left = menu_.value("tp_place");
    for (const flow::Place& p : places_)
        if (p.group == group && --left == 0) return &p;
    return nullptr;
}

void InternalMenu::act(const char* id) {
    const std::string s = id;
    MenuCommand c;
    if (s == "tp_go") {
        const flow::Place* p = selected_place();
        if (!p) return;
        c.kind = MenuCommand::Kind::Teleport;
        c.x = p->x, c.y = p->y, c.text = p->name;
        c.hero_mode = TeleportHero(menu_.value("tp_hero"));
        c.hero_class = kClassIds[menu_.value("tp_class")];
        commands_.push_back(c);
        return;
    }
    if (s == "achievements_list" || s == "stats_list") {
        page_stats_ = s == "stats_list";
        page_.open();
        return;
    }
    if (s == "autosave_now")
        c.kind = MenuCommand::Kind::SaveNow;
    else if (s == "shared_chest_open")
        c.kind = MenuCommand::Kind::OpenChest;
    else if (s == "heal")
        c.cheat = CheatCommand{CheatKind::Heal, 0};
    else if (s == "killall")
        c.cheat = CheatCommand{CheatKind::KillInSight, 0};
    else if (s == "level")
        c.cheat = CheatCommand{CheatKind::Level, 0};
    else if (s == "attr")
        c.cheat = CheatCommand{CheatKind::AttributePoints, 5};
    else if (s == "skill")
        c.cheat = CheatCommand{CheatKind::SkillPoints, 5};
    else if (s == "gold1")
        c.cheat = CheatCommand{CheatKind::Gold, 1000};
    else if (s == "gold2")
        c.cheat = CheatCommand{CheatKind::Gold, 10000};
    else if (s == "arts")
        c.cheat = CheatCommand{CheatKind::Arts, 0};
    else if (s == "item_give")
        c.cheat = CheatCommand{CheatKind::Item, menu_.value("item_type")};
    else
        return;
    commands_.push_back(c);
}

void InternalMenu::press(Nav n) {
    before();
    menu_.nav(n);
    after();
}

void InternalMenu::select_tab(int tab) {
    const int count = int(menu_.tabs().size());
    for (int guard = 0; guard < count && menu_.tab() != tab; ++guard) menu_.nav(Nav::NextTab);
    edit_.clear();
}

void InternalMenu::select_row(int row) {
    const int count = int(menu_.rows().size());
    for (int guard = 0; guard < count && menu_.row() != row; ++guard) menu_.nav(Nav::Down);
}

void InternalMenu::set_value(const char* id, int value) {
    before();
    menu_.set(id, value);
    after();
}

bool InternalMenu::number_row() const {
    const std::vector<const Entry*> r = menu_.rows();
    return menu_.row() < int(r.size()) && r[size_t(menu_.row())]->kind == Kind::Number;
}

void InternalMenu::commit_edit() {
    if (edit_.empty()) return;
    const std::vector<const Entry*> r = menu_.rows();
    const int v = std::atoi(edit_.c_str());
    edit_.clear();
    if (menu_.row() < int(r.size())) set_value(r[size_t(menu_.row())]->id, v);
}

bool InternalMenu::over(float mx, float my) const {
    return menu_.is_open() && window_.w > 0 && mx >= window_.x && my >= window_.y && mx < window_.x + window_.w &&
           my < window_.y + window_.h;
}

bool InternalMenu::row_center(const char* id, float* sx, float* sy) const {
    for (size_t i = 0; i < row_ids_.size() && i < row_hits_.size(); ++i)
        if (row_ids_[i] == id) {
            *sx = row_hits_[i].x + row_hits_[i].w * 0.5f;
            *sy = row_hits_[i].y + row_hits_[i].h * 0.5f;
            return true;
        }
    return false;
}

bool InternalMenu::tab_center(int tab, float* sx, float* sy) const {
    if (tab < 0 || size_t(tab) >= tab_hits_.size()) return false;
    *sx = tab_hits_[size_t(tab)].x + tab_hits_[size_t(tab)].w * 0.5f;
    *sy = tab_hits_[size_t(tab)].y + tab_hits_[size_t(tab)].h * 0.5f;
    return true;
}

InternalMenu::Layout InternalMenu::layout(Ui& ui) const {
    Layout lay;
    const std::vector<std::string> tabs = menu_.tabs();
    // Höhe nach dem längsten Reiter, damit das Fenster beim Wechsel nicht springt.
    size_t most = 1;
    for (const std::string& t : tabs) {
        size_t n = 0;
        for (const Entry& e : entries())
            if (t == e.tab && (!e.developer || developer_)) ++n;
        most = std::max(most, n);
    }
    const float h = kPad + kTabH + kGap + float(most) * kRowH + kGap + kFootH + kPad;
    lay.box = RectF{kX, kTop, kW, std::ceil(h / 2) * 2};
    const TextStyle small = small_style();
    float x = kX + kPad;
    for (const std::string& t : tabs) {
        std::string name = t;
        const std::string text = label_of(language_, t);
        if (!text.empty()) name = text;
        const float w = ui.text_width(name, small) + 18;
        lay.tabs.push_back(RectF{x, kTop + kPad, w, kTabH});
        x += w + 4;
    }
    const float top = kTop + kPad + kTabH + kGap;
    const size_t rows = menu_.rows().size();
    for (size_t i = 0; i < rows; ++i)
        lay.rows.push_back(RectF{kX + kPad * 0.5f, top + float(i) * kRowH, kW - kPad, kRowH});
    lay.foot = top + float(most) * kRowH + kGap;
    return lay;
}

// Klick auf eine Zeile: wählt sie; bei Zahlen und Listen ändern die Pfeile links und rechts vom Wert, sonst löst der
// Klick die Zeile aus.
void InternalMenu::click_row(Ui& ui, const Layout& lay, size_t i) {
    const Entry& e = *menu_.rows()[i];
    if (menu_.capturing()) menu_.nav(Nav::Back);
    if (menu_.row() != int(i)) edit_.clear();
    select_row(int(i));
    if (e.kind != Kind::Number && e.kind != Kind::Choice) {
        press(Nav::Activate);
        return;
    }
    const float vx = ui.mouse_vx(), vx0 = lay.rows[i].x + lay.rows[i].w - kValW;
    if (vx >= vx0 && vx < vx0 + kArrowW)
        press(Nav::Left);
    else if (vx >= vx0 + kValW - kArrowW && vx < vx0 + kValW)
        press(Nav::Right);
}

// Mausrad über einer Zahl oder Liste ändert sie.
void InternalMenu::wheel_rows(Ui& ui, const Layout& lay, int wheel) {
    const std::vector<const Entry*> rows = menu_.rows();
    const size_t n = std::min(lay.rows.size(), rows.size());
    for (size_t i = 0; i < n; ++i) {
        if (!ui.hover(lay.rows[i]) || (rows[i]->kind != Kind::Number && rows[i]->kind != Kind::Choice)) continue;
        select_row(int(i));
        for (int step = 0; step < std::abs(wheel); ++step) press(wheel > 0 ? Nav::Right : Nav::Left);
        return;
    }
}

void InternalMenu::mouse(Ui& ui, const UiInput& in, const MenuKeys& keys, const Layout& lay) {
    if (!ui.mouse_known()) return;
    const size_t n = std::min(lay.rows.size(), menu_.rows().size());
    if (in.mouse_pressed) {
        for (size_t i = 0; i < lay.tabs.size(); ++i)
            if (ui.hover(lay.tabs[i])) {
                if (menu_.capturing()) menu_.nav(Nav::Back);
                select_tab(int(i));
                return;
            }
        for (size_t i = 0; i < n; ++i)
            if (ui.hover(lay.rows[i])) return click_row(ui, lay, i);
    }
    if (keys.wheel != 0) wheel_rows(ui, lay, keys.wheel);
}

// Tasten. Die Tastenfangzeile nimmt nur die nächste Taste, Esc bricht sie ab (back).
bool InternalMenu::capture_allowed(int vk) const {
    const std::vector<const Entry*> rows = menu_.rows();
    const bool menu_row = menu_.row() < int(rows.size()) && std::string(rows[size_t(menu_.row())]->id) == "menu_key";
    return menu_row ? menu_key_allowed(vk) : bind_key_allowed(vk) || vk == 0x08;
}

// Rücktaste macht eine Aktionstaste frei; eine schon vergebene Taste wandert zur neuen Zeile.
void InternalMenu::capture_key(int vk) {
    const std::vector<const Entry*> rows = menu_.rows();
    if (menu_.row() >= int(rows.size())) return;
    const std::string id = rows[size_t(menu_.row())]->id;
    if (id != "menu_key") {
        if (vk == 0x08) vk = 0;
        for (const KeyActionInfo& a : kKeyActions)
            for (const char* other : {a.id, a.id2})
                if (vk != 0 && id != other && menu_.value(other) == vk) menu_.set(other, 0);
    }
    menu_.capture(vk);
}

void InternalMenu::keyboard(const UiInput& in, const MenuKeys& keys) {
    if (menu_.capturing()) {
        if (keys.captured > 0) {
            capture_key(keys.captured);
            persist();
        }
        return;
    }
    if (number_row()) {
        for (const char c : in.typed)
            if (c >= '0' && c <= '9' && edit_.size() < kMaxDigits) edit_ += c;
        if (in.key_backspace && !edit_.empty()) edit_.pop_back();
    }
    if (in.key_enter && !edit_.empty()) return commit_edit();
    if (in.key_up || in.key_down || keys.next_tab || keys.prev_tab) edit_.clear();
    if (in.key_up) press(Nav::Up);
    if (in.key_down) press(Nav::Down);
    if (in.key_left) press(Nav::Left);
    if (in.key_right) press(Nav::Right);
    if (in.key_enter) press(Nav::Activate);
    if (keys.next_tab) press(Nav::NextTab);
    if (keys.prev_tab) press(Nav::PrevTab);
}

void InternalMenu::frame(Ui& ui, const UiInput& in, const MenuKeys& keys, const Cheats& cheats) {
    window_ = RectF{};
    row_hits_.clear();
    tab_hits_.clear();
    row_ids_.clear();
    if (!menu_.is_open()) {
        edit_.clear();
        return;
    }
    sync_cheats(cheats);
    if (page_.is_open()) return frame_page(ui, in, keys);
    keyboard(in, keys);
    mouse(ui, in, keys, layout(ui));
    const Layout lay = layout(ui);
    window_ = ui.screen(lay.box);
    for (const RectF& t : lay.tabs) tab_hits_.push_back(ui.screen(t));
    const std::vector<const Entry*> rows = menu_.rows();
    for (size_t i = 0; i < lay.rows.size() && i < rows.size(); ++i) {
        row_hits_.push_back(ui.screen(lay.rows[i]));
        row_ids_.push_back(rows[i]->id);
    }
    draw(ui, lay);
}

// Die Liste der Erfolge steht an der Stelle der Reiter (ui/achievement_page.h): sie nimmt Tasten, Rad und Maus.
void InternalMenu::frame_page(Ui& ui, const UiInput& in, const MenuKeys& keys) {
    if (page_.input(in, keys.next_tab, keys.prev_tab, keys.wheel)) return;
    if (in.mouse_pressed && ui.mouse_known() && page_.click(ui.mouse_vx(), ui.mouse_vy())) return;
    window_ = ui.screen(page_.draw(ui));
}

void InternalMenu::set_achievements(std::vector<AchievementRow> rows, std::string note) {
    page_.set_rows(std::move(rows), label_of(language_, "achievements_title"), std::move(note),
                   label_of(language_, "achievements_close"));
}

void InternalMenu::set_stats(std::vector<AchievementRow> rows, std::string note) {
    page_.set_rows(std::move(rows), label_of(language_, "stats_title"), std::move(note),
                   label_of(language_, "achievements_close"));
}

void InternalMenu::draw_tabs(Ui& ui, const Layout& lay) const {
    const std::vector<std::string> tabs = menu_.tabs();
    for (size_t i = 0; i < lay.tabs.size() && i < tabs.size(); ++i) {
        const bool on = int(i) == menu_.tab();
        ui.fill(lay.tabs[i], on ? 0xA0604020u : (ui.hover(lay.tabs[i]) ? 0x70403018u : 0x50201810u));
        TextStyle st = small_style();
        st.color = on ? kHover : kText;
        const std::string text = label_of(language_, tabs[i]);
        ui.text_fit(text.empty() ? tabs[i] : text, st,
                    TextSlot{lay.tabs[i].x + lay.tabs[i].w * 0.5f, lay.tabs[i].y + 17, lay.tabs[i].w - 8});
    }
}

void InternalMenu::draw_row(Ui& ui, const RectF& r, const Entry& e, bool sel) const {
    const TextStyle row = row_style();
    if (sel)
        ui.fill(r, 0x50806020u);
    else if (ui.hover(r))
        ui.fill(r, 0x28604020u);
    const float base = r.y + (r.h + ui.cap_height(row)) * 0.5f;
    TextStyle st = row;
    st.color = sel ? kHover : kText;
    const std::string label = label_of(language_, e.id);
    ui.text_fit(label.empty() ? e.id : label, st, TextSlot{r.x + 8, base, r.w - kValW - 16, TextAlign::Left});
    const float vx0 = r.x + r.w - kValW;
    std::string value = menu_.shown(e);
    if (sel && !edit_.empty() && e.kind == Kind::Number)
        value = edit_ + "_";
    else if (std::string_view(e.id) == "tp_place")
        if (const flow::Place* p = selected_place()) value += "/" + std::to_string(places_in_group()) + "  " + p->name;
    if (e.kind == Kind::Number || e.kind == Kind::Choice) {
        TextStyle arrow = row;
        arrow.color = sel ? kHover : kDim;
        ui.text("<", arrow, vx0 + kArrowW * 0.5f, base, TextAlign::Center);
        ui.text(">", arrow, vx0 + kValW - kArrowW * 0.5f, base, TextAlign::Center);
    }
    if (value.empty()) return;
    TextStyle vs = row;
    vs.color = e.kind == Kind::Toggle && menu_.value(e.id) ? kOn : (sel ? kHover : kText);
    ui.text_fit(value, vs, TextSlot{vx0 + kValW * 0.5f, base, kValW - 2 * kArrowW});
}

// Fuß: Antwort auf den letzten Befehl, Hinweis zur Zeile, Bedienung.
void InternalMenu::draw_foot(Ui& ui, const Layout& lay) const {
    TextStyle foot = small_style();
    const float cx = lay.box.x + lay.box.w * 0.5f;
    float y = lay.foot + 14;
    if (!status_.empty()) {
        foot.color = kHover;
        ui.text(status_, foot, cx, y, TextAlign::Center);
    }
    y += 16;
    const std::vector<const Entry*> rows = menu_.rows();
    foot.color = kDim;
    if (menu_.row() < int(rows.size())) {
        const std::string hint = hint_of(language_, rows[size_t(menu_.row())]->id);
        if (!hint.empty()) ui.text(hint, foot, cx, y, TextAlign::Center);
    }
    y += 16;
    const std::string key = sacred::key_name(menu_.value("menu_key"));
    const std::string help =
        language_ == MenuLanguage::German
            ? key + " oder Esc schließt, Pfeile wählen und ändern, Enter führt aus, Tab wechselt den Reiter"
            : key + " or Esc closes, arrows choose and change, Enter acts, Tab switches the tab";
    ui.text(help, foot, cx, y, TextAlign::Center);
}

void InternalMenu::draw(Ui& ui, const Layout& lay) const {
    const RectF& box = lay.box;
    ui.fill(box, 0xE0080810u);
    ui.piece(21, box.x + 4, box.y - 4, box.w - 4, 6);
    ui.piece(21, box.x + 4, box.y + box.h - 3, box.w - 4, 6);
    ui.piece(34, box.x - 4, box.y, 6, box.h);
    ui.piece(34, box.x + box.w, box.y, 6, box.h);
    draw_tabs(ui, lay);
    const std::vector<const Entry*> rows = menu_.rows();
    for (size_t i = 0; i < lay.rows.size() && i < rows.size(); ++i)
        draw_row(ui, lay.rows[i], *rows[i], int(i) == menu_.row());
    draw_foot(ui, lay);
}

}  // namespace sacred
