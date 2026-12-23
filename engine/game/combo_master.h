#pragma once
// The combat master's work without windows (docs/combat/kampfkuenste.md "The combat master"): the combo on his bench
// with its price and making (0x6D2130, 0x6D23E0, 0x6D22A0) and the exchange of runes (0x6D4160, 0x6D4400, 0x6D4520).
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "game/arts.h"
#include "game/hero_inventory.h"
#include "rules/random.h"

namespace sacred {
struct GameData;
}

namespace sacred::game {

class HeroCharacter;

// The combo in the master's frame and its four steps as they are being set.
struct ComboBench {
    int combo = -1;  // 0..3, -1: the frame is empty
    std::array<ComboStep, 4> steps{};
    std::array<ComboStep, 4> loaded{};  // as the combo came in (0x6D1F80)
};
void combo_load(const HeroCharacter& hero, ComboBench& b, int combo);
// The steps that hold an art times the sum of 100 x level over the steps whose art or level changed (0x6D23E0).
uint32_t combo_price(const ComboBench& b);
bool combo_has_art(const ComboBench& b);
// The button is lit where the gold reaches the price; the press makes the combo only where it is above (0x6D26D0,
// 0x6D22A0). Takes the gold, sets the combo and empties the bench.
bool combo_can_press(const HeroCharacter& hero, const ComboBench& b);
bool combo_make(HeroCharacter& hero, ComboBench& b);

// ---- Rune exchange -------------------------------------------------------------------------------------------------
constexpr int kExchangeSlots = 4;
struct RuneExchange {
    std::array<std::optional<InventoryItem>, kExchangeSlots> slots;
    std::optional<InventoryItem> made;  // waiting in the result's slot
    int chosen = 0;                     // index into the hero's class's list (four runes, the arrows)
    int count() const;
};
// The rune types (5375..5782) that name an art, of every class (0) or of the hero's class (0x6D4160).
std::vector<uint32_t> exchange_runes(const GameData& gd, int hero_class);
// 0 below two runes, else the balance's lotto2, lotto3, lotto4.
uint32_t exchange_price(const GameData& gd, const RuneExchange& x);
bool exchange_can(const HeroCharacter& hero, const RuneExchange& x);
// Two runes: one of every class's list; three: one of the hero's class's; four: the chosen one (0x6D4520).
bool exchange_make(HeroCharacter& hero, RuneExchange& x, rules::Random& random);
// The arrows (0x6D4250): step through the class's list, round its ends.
void exchange_turn(const GameData& gd, int hero_class, RuneExchange& x, int step);
// The rune the arrows chose, 0 with an empty list.
uint32_t exchange_choice(const GameData& gd, int hero_class, const RuneExchange& x);

}  // namespace sacred::game
