#pragma once
// What gear above the wearer's level costs, and the speeds a figure starts with (Stats_Recompute, 0x5796A0).
// Rules, addresses and what is left out: docs/module-rules.md "Speeds".
#include <vector>

namespace sacred {
struct GameData;
struct ItemValues;
}  // namespace sacred

namespace sacred::rules {

constexpr int kSkillArmour = 11;
constexpr int kTopSpeed = 220;

struct Speeds {
    int attack = 140;  // +0x3C
    int cast = 120;    // +0x3E
    int pace = 130;    // +0x40
};
// 0x579ADA..0x579B01: the Wood Elf starts slower than everyone else.
Speeds start_speeds(int creature_type);
// 0x57D1B7..0x57D2BC: and may become slower.
int lowest_speed(int creature_type);
int within_speed_limits(int speed, int creature_type);

struct ArmourPiece {
    int level = 0;
    int weight = 0;  // percent of the loss that reaches the pace (word 6 of the template in wpmod.bin), 0: none
};
struct GearBurden {
    int weapon_level = 0;  // the highest of the held weapons
    std::vector<ArmourPiece> armour;
};
ArmourPiece armour_piece(const GameData& g, const ItemValues& v);
GearBurden gear_burden(const GameData& g, const std::vector<const ItemValues*>& worn);

// The part of the speed that is left, 1 when level and skill together reach the level of the item.
// Weapon (0x57C6BB, 0x579140): ((skill + level + 9) / (item + 9))^2.
double weapon_speed_share(int item_level, int wearer_level, int skill_level);
// Armour (0x579FBF, 0x579470): the same loss, weighted for the piece.
double armour_pace_share(const ArmourPiece& piece, int wearer_level, int skill_level);
// Of several pieces only the worst counts (0x57A12C).
double armour_pace_share(const GearBurden& burden, int wearer_level, int skill_level);

}  // namespace sacred::rules
