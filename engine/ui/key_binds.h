#pragma once
// The keys of the game: two per action, in sacred.ini as key_<action> and key2_<action> (names as in ui/key_names.h,
// "none" for free), set in the launcher and the internal menu (tab Controls). Two layouts give the keys the player has
// not chosen: ours (the default) and the one of the original 2.28 (handlers 0x618090, 0x757840, 0x6E1BC0 and
// 0x6C1F30, the list in docs/module-ui.md "Keys"), which original mode always takes. Fixed are Esc, Enter, Tab (area
// map), page up and down, Home and the keypad (zoom); the original layout adds Ctrl+B, F, X and Z.
#include <array>
#include <cstddef>
#include <cstdint>

namespace sacred {

enum class KeyAction : uint8_t {
    Inventory,
    Character,
    QuestBook,
    Map,
    Potion,
    Collect,
    Horse,
    Follow,
    QuickSave,
    QuickLoad,
    SaveNow,
    Art1,
    Art2,
    Art3,
    Art4,
    Art5,
    PotionUndead,
    PotionMentor,
    PotionAntidote,
    PotionConcentration,
    PotionFollower,
    ArtsPage,
    CombosPage,
    Options,
    SaveMenu,
    Pause,
    Help,
    ArtKey1,
    ArtKey2,
    ArtKey3,
    ArtKey4,
    ArtKey5,
    ArtKey6,
    Count,
};

struct KeyActionInfo {
    const char* id;   // Zeile der sacred.ini und des Menüs, erste Taste
    const char* id2;  // zweite Taste
    const char* en;
    const char* de;
    uint8_t def;       // virtual key of the first key in our layout, 0 none
    uint8_t original;  // in the layout of the original
};

enum class KeyLayout : uint8_t { Modern, Original };
constexpr const char* kKeyLayoutNames[] = {"modern", "original"};  // key_layout in sacred.ini

constexpr size_t kKeyActionCount = size_t(KeyAction::Count);

constexpr std::array<KeyActionInfo, kKeyActionCount> kKeyActions{{
    {"key_inventory", "key2_inventory", "Inventory", "Inventar", 'I', 'I'},
    {"key_character", "key2_character", "Character", "Charakter", 'C', 0},
    {"key_questbook", "key2_questbook", "Quest book", "Questbuch", 'L', 'L'},
    {"key_map", "key2_map", "World map", "Weltkarte", 'M', 'M'},
    {"key_potion", "key2_potion", "Healing potion", "Heiltrank", 0x20, 0x20},
    {"key_collect", "key2_collect", "Collect", "Einsammeln", 'A', 'A'},
    {"key_horse", "key2_horse", "Horse", "Pferd", 'H', 0},
    {"key_follow", "key2_follow", "Camera follows hero", "Kamera folgt dem Helden", 'F', 0},
    {"key_quicksave", "key2_quicksave", "Quick save", "Schnellspeichern", 0x78, 0x78},
    {"key_quickload", "key2_quickload", "Quick load", "Schnellladen", 0x77, 0x77},
    {"key_savenow", "key2_savenow", "Autosave now", "Jetzt speichern", 0x75, 0},
    {"key_art1", "key2_art1", "Combat art 1", "Kampfkunst 1", '6', '6'},
    {"key_art2", "key2_art2", "Combat art 2", "Kampfkunst 2", '7', '7'},
    {"key_art3", "key2_art3", "Combat art 3", "Kampfkunst 3", '8', '8'},
    {"key_art4", "key2_art4", "Combat art 4", "Kampfkunst 4", '9', '9'},
    {"key_art5", "key2_art5", "Combat art 5", "Kampfkunst 5", '0', '0'},
    {"key_potion_undead", "key2_potion_undead", "Potion against undead", "Trank gegen Untote", 'Q', 'Q'},
    {"key_potion_mentor", "key2_potion_mentor", "Potion of the mentors", "Trank der Mentoren", 'W', 'W'},
    {"key_potion_antidote", "key2_potion_antidote", "Antidote", "Gegengift", 'E', 'E'},
    {"key_potion_concentration", "key2_potion_concentration", "Concentration potion", "Konzentrationstrank", 'R', 'R'},
    {"key_potion_follower", "key2_potion_follower", "Healing potion for a companion", "Heiltrank für Gefährten", 'B',
     'B'},
    {"key_arts", "key2_arts", "Combat arts page", "Seite Kampfkünste", 0, 'F'},
    {"key_combos", "key2_combos", "Combos page", "Seite Kombos", 0, 'C'},
    {"key_options", "key2_options", "Options", "Optionen", 'O', 'O'},
    {"key_savemenu", "key2_savemenu", "Save window", "Fenster der Spielstände", 'S', 'S'},
    {"key_pause", "key2_pause", "Pause", "Pause", 'P', 'P'},
    {"key_help", "key2_help", "Help screens", "Hilfeseiten", 0, 'H'},
    {"key_artkey1", "key2_artkey1", "Bound combat art 1", "Gemerkte Kampfkunst 1", 0x70, 0x70},
    {"key_artkey2", "key2_artkey2", "Bound combat art 2", "Gemerkte Kampfkunst 2", 0x71, 0x71},
    {"key_artkey3", "key2_artkey3", "Bound combat art 3", "Gemerkte Kampfkunst 3", 0x72, 0x72},
    {"key_artkey4", "key2_artkey4", "Bound combat art 4", "Gemerkte Kampfkunst 4", 0x73, 0x73},
    {"key_artkey5", "key2_artkey5", "Bound combat art 5", "Gemerkte Kampfkunst 5", 0x74, 0x74},
    {"key_artkey6", "key2_artkey6", "Bound combat art 6", "Gemerkte Kampfkunst 6", 0, 0x75},
}};

struct KeyBinds {
    std::array<std::array<uint8_t, 2>, kKeyActionCount> vk{};  // 0: frei
    KeyBinds() : KeyBinds(KeyLayout::Modern) {}
    explicit KeyBinds(KeyLayout layout) {
        for (size_t i = 0; i < kKeyActionCount; ++i)
            vk[i][0] = layout == KeyLayout::Original ? kKeyActions[i].original : kKeyActions[i].def;
    }
    bool operator==(const KeyBinds& o) const { return vk == o.vk; }
};

using KeySlots = std::array<std::array<bool, 2>, kKeyActionCount>;

// Gives every slot that is not chosen its key of the layout. A key the player has chosen for another action, or
// loot_key, keeps its meaning: the slot stays free then.
void fill_keys(KeyBinds& binds, const KeySlots& chosen, KeyLayout layout, int loot_key);
// The same keys in another layout: what differs from the keys of `from` was chosen by the player and stays.
KeyBinds keys_in_layout(const KeyBinds& binds, KeyLayout from, KeyLayout to, int loot_key);

// Ob eine Taste der Aktion in diesem Bild gilt. down fragt eine Taste ab (Flanke oder gehalten) und wird für beide
// aufgerufen, damit eine Flankenabfrage keine verpasst. Die Taste des internen Menüs gehört dem Menü.
template <class F>
bool key_active(const KeyBinds& b, KeyAction a, int menu_key, F down) {
    bool hit = false;
    for (const uint8_t vk : b.vk[size_t(a)])
        if (vk != 0 && vk != menu_key) hit = down(int(vk)) || hit;
    return hit;
}

// Tasten, die eine Aktion bekommen darf: Buchstaben, Ziffern, Leertaste, F1 bis F12, Einfg, Entf, Ende.
constexpr bool bind_key_allowed(int vk) {
    return (vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9') || vk == 0x20 || (vk >= 0x70 && vk <= 0x7B) ||
           vk == 0x2D || vk == 0x2E || vk == 0x23;
}

}  // namespace sacred
