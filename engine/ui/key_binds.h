#pragma once
// Tastenbelegung (Karte #3347): je Aktion zwei Tasten, in sacred.ini als key_<aktion> und key2_<aktion> (Namen wie
// ui/key_names.h, "none" für frei), einstellbar im internen Menü (Reiter Steuerung). Die Vorgaben sind
// die Tasten des Originals; im Original-Modus gelten immer sie. Fest bleiben Esc, Enter, Tab (Übersichtskarte), Bild
// auf und ab und Pos1 (Zoom).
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
    Count,
};

struct KeyActionInfo {
    const char* id;   // Zeile der sacred.ini und des Menüs, erste Taste
    const char* id2;  // zweite Taste
    const char* en;
    const char* de;
    uint8_t def;  // Windows-Tastencode der ersten Taste
};

constexpr size_t kKeyActionCount = size_t(KeyAction::Count);

constexpr std::array<KeyActionInfo, kKeyActionCount> kKeyActions{{
    {"key_inventory", "key2_inventory", "Inventory", "Inventar", 'I'},
    {"key_character", "key2_character", "Character", "Charakter", 'C'},
    {"key_questbook", "key2_questbook", "Quest book", "Questbuch", 'L'},
    {"key_map", "key2_map", "World map", "Weltkarte", 'M'},
    {"key_potion", "key2_potion", "Healing potion", "Heiltrank", 0x20},
    {"key_collect", "key2_collect", "Collect", "Einsammeln", 'A'},
    {"key_horse", "key2_horse", "Horse", "Pferd", 'H'},
    {"key_follow", "key2_follow", "Camera follows hero", "Kamera folgt dem Helden", 'F'},
    {"key_quicksave", "key2_quicksave", "Quick save", "Schnellspeichern", 0x78},
    {"key_quickload", "key2_quickload", "Quick load", "Schnellladen", 0x77},
    {"key_savenow", "key2_savenow", "Autosave now", "Jetzt speichern", 0x75},
    {"key_art1", "key2_art1", "Combat art 1", "Kampfkunst 1", '6'},
    {"key_art2", "key2_art2", "Combat art 2", "Kampfkunst 2", '7'},
    {"key_art3", "key2_art3", "Combat art 3", "Kampfkunst 3", '8'},
    {"key_art4", "key2_art4", "Combat art 4", "Kampfkunst 4", '9'},
    {"key_art5", "key2_art5", "Combat art 5", "Kampfkunst 5", '0'},
}};

struct KeyBinds {
    std::array<std::array<uint8_t, 2>, kKeyActionCount> vk{};  // 0: frei
    KeyBinds() {
        for (size_t i = 0; i < kKeyActionCount; ++i) vk[i][0] = kKeyActions[i].def;
    }
    bool operator==(const KeyBinds& o) const { return vk == o.vk; }
};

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
