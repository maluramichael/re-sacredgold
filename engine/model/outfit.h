#pragma once
// Welche Teile ein Held zeigt und wie jedes an ihm sitzt: eine Stelle für die Heldenwahl (ui/hero_figures) und
// die Welt (scene/scene_outfit). Die Matrizen dazu rechnet model/equipment.h.
//
// Herkunft (OpenSacred docs/re/equipment.md, dort am Code der GOG-Exe 2.28 gelesen):
//   - Plätze 0 bis 7 und 14 bis 16 werden getragen (0x401A70), ebenso die Faustwaffen 4067 bis 4072 in einer
//     Hand (0x43EE30). Die Plätze 8 bis 13, 17 und 18 hängen an Knochen (0x555300).
//   - Hand rechts (13): Steckdose Bone_weapon_01 an den eigenen Knochen Bone_weapon_01 des Trägers, sonst
//     Bip01 R Hand. Hand links (12): Steckdose Bone_weapon_02; Waffen an Bone_weapon_02, sonst Bip01 L Hand;
//     Schilde (Kategorie 13) an den Unterarm, beim Zwerg an Shildbone (nur sein Skelett hat ihn). Rücken (17):
//     Bone_spine an Bip01 Spine2. Fehlt dem Träger jeder Knochen, hält er das Teil an seiner Wurzel (0x44C670).
//   - Standardteil der Klasse in einem leeren Platz (0x426580, 0x556A30): Seraphim 4007 und Kampfmagier 3219,
//     Vampirin 4028, Zwerg 3018 in Platz 0, Gladiator 4054 in Platz 2.
//   - Nicht gezeichnet: Ringe (8 bis 11, im Original gesehen: an den Händen ist nichts zu sehen) und das Pferd
//     (18, noch nicht gebaut).
//   - Ein Teil zeigt das Modell seines Typs (Items.pak +0x37) mit der Textur aus +0x08; die setzt der
//     Objektzeichner als Überschreibung (0x44B230). Ohne Textur im Typ (Flügel 4006) gelten die Namen im Modell.
// Nicht nachgebaut: eine linke Waffe, deren Modell kein Bone_weapon_02 hat, wandert im Original in die freie
// rechte Hand (0x5555F3).
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "model/grn.h"
#include "model/item_effect.h"
#include "model/math3d.h"

namespace sacred {

class ItemTable;
class WeaponTable;

// Die 19 Ausrüstungsplätze (Nummern wie rules::EquipSlot), je Platz der Item-Typ, 0 leer.
constexpr int kOutfitSlots = 19;
using OutfitSlots = std::array<uint32_t, kOutfitSlots>;

// Wie ein Teil am Träger sitzt.
struct Mounting {
    std::string socket;                   // Steckdose im Teil (nur gehängt)
    std::vector<std::string> host_bones;  // Knochen des Trägers, der erste vorhandene zählt; leer: getragen
    bool worn() const { return host_bones.empty(); }
};

struct OutfitPiece {
    int slot = 0;
    uint32_t type = 0;
    std::string model;     // Items.pak +0x37
    uint32_t texture = 0;  // Items.pak +0x08, 0: die Texturen des Modells
    Mounting mount;
    ItemEffect effect;     // Zusatzschichten unter der Textur (Flag 0x100000)
    bool shimmer = false;  // worn by the night form: only a pulsing light over her body (0x44B859)
};

// Standardteil der Klasse für den Platz, 0 wenn die Klasse dort keines hat.
uint32_t class_default_item(uint32_t hero_class, int slot);
// Zeigt das Original in diesem Platz etwas?
bool outfit_slot_shown(int slot);
Mounting mounting_for(int slot, uint32_t type, int category);

// Teile eines Helden mit dieser Ausrüstung: leere Plätze bekommen das Standardteil der Klasse (außer es steckt
// schon in einem anderen Platz, wie beim Gürtel des Gladiators in der Heldenwahl). Reihenfolge nach Platz. Typen
// ohne Modellnamen fallen weg.
// Class 7, the night form of the Vampiress: worn pieces shimmer, what hangs in her hands or on her back is not shown
// (seen in gameplay footage, the place in the exe is not known).
std::vector<OutfitPiece> hero_outfit(const ItemTable& items, uint32_t hero_class, OutfitSlots slots);

// Hände einer Kreatur aus ihrer Ausrüstung (CreateNPC 02, EquipNPC; 0x54B130, 0x54ACC0 nach OpenSacred
// equipment.md): Bögen und Armbrüste (Waffenart 7 und 12) und Schilde links, jede andere Waffe rechts, eine zweite
// links; andere Gegenstände bleiben außen vor (die Modelle der Kreaturen bringen ihre Kleidung mit).
OutfitSlots creature_hands(const ItemTable& items, const WeaponTable& weapons, const std::vector<int32_t>& equipment);

// Weapon class of the motions of a hero who wears this (0x546F80): the kind of the weapon in the right hand, else of
// the one in the left, 14 counts as 12, 0 without one. The night form (class 7) always moves with class 0 (0x5467C9).
int motion_weapon_class(const WeaponTable& weapons, uint32_t hero_class, const OutfitSlots& slots);

// Weltmatrizen des Teils aus der Pose des Trägers.
std::vector<Mat34> mounted_world(const Mounting& m, const std::vector<GrnBone>& item_skeleton,
                                 const std::vector<Mat34>& item_bind, const std::vector<GrnBone>& host_skeleton,
                                 const std::vector<Mat34>& host_world);

}  // namespace sacred
