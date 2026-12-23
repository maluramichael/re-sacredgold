#include "model/outfit.h"

#include <algorithm>

#include "gamedata/items.h"
#include "gamedata/weapons.h"
#include "model/equipment.h"

namespace sacred {
namespace {

constexpr int kLeftHand = 12, kRightHand = 13, kBack = 17;
constexpr int kShield = 13;  // Kategorie
constexpr int kWeapon = 5;   // Kategorie

}  // namespace

uint32_t class_default_item(uint32_t hero_class, int slot) {
    if (slot == 0) {
        switch (hero_class) {
            case 1:
                return 4007;  // Seraphim: Haar
            case 3:
                return 3219;  // Kampfmagier: Kapuze
            case 6:
                return 4028;  // Vampirin: Haar
            case 8:
                return 3018;  // Zwerg: Schutzbrille
            default:
                return 0;
        }
    }
    return slot == 2 && hero_class == 2 ? 4054 : 0;  // Gladiator: Rock mit Gürtel
}

bool outfit_slot_shown(int slot) {
    return slot >= 0 && slot <= kBack && !(slot >= 8 && slot <= 11);
}

Mounting mounting_for(int slot, uint32_t type, int category) {
    Mounting m;
    const bool fist = type >= 4067 && type <= 4072;
    if (fist) return m;
    if (slot == kRightHand) {
        m.socket = "Bone_weapon_01";
        m.host_bones = {"Bone_weapon_01", "Bip01 R Hand"};
    } else if (slot == kLeftHand) {
        m.socket = "Bone_weapon_02";
        if (category == kShield)
            m.host_bones = {"Shildbone", "Bip01 L Forearm", "Bip01 L ForeArm"};
        else
            m.host_bones = {"Bone_weapon_02", "Bip01 L Hand"};
    } else if (slot == kBack) {
        m.socket = "Bone_spine";
        m.host_bones = {"Bip01 Spine2"};
    }
    return m;
}

std::vector<OutfitPiece> hero_outfit(const ItemTable& items, uint32_t hero_class, OutfitSlots slots) {
    for (int slot = 0; slot < kOutfitSlots; ++slot) {
        const uint32_t def = class_default_item(hero_class, slot);
        if (!slots[size_t(slot)] && def && std::find(slots.begin(), slots.end(), def) == slots.end())
            slots[size_t(slot)] = def;
    }
    const bool night = hero_class == 7;
    std::vector<OutfitPiece> out;
    for (int slot = 0; slot < kOutfitSlots; ++slot) {
        const uint32_t type = slots[size_t(slot)];
        if (!outfit_slot_shown(slot) || !type || type >= items.size()) continue;
        const ItemType& it = items[type];
        OutfitPiece p;
        p.slot = slot;
        p.type = type;
        p.model = it.name();
        p.texture = it.texture();
        p.mount = mounting_for(slot, type, it.category());
        p.shimmer = night;
        if (night && !p.mount.worn()) continue;
        if (item_effect_drawn(it.effect_kind())) p.effect = {it.effect_kind(), it.effect_texture()};
        if (!p.model.empty()) out.push_back(std::move(p));
    }
    return out;
}

OutfitSlots creature_hands(const ItemTable& items, const WeaponTable& weapons, const std::vector<int32_t>& equipment) {
    OutfitSlots slots{};
    for (const int32_t t : equipment) {
        if (t <= 0 || size_t(t) >= items.size()) continue;
        const int category = items[size_t(t)].category();
        const WeaponRecord* w = weapons.find(uint32_t(t));
        const bool bow = category == kWeapon && w && (w->weapon_kind == 7 || w->weapon_kind == 12);
        if (category == kShield || bow)
            slots[kLeftHand] = uint32_t(t);
        else if (category == kWeapon)
            slots[size_t(slots[kRightHand] ? kLeftHand : kRightHand)] = uint32_t(t);
    }
    return slots;
}

int motion_weapon_class(const WeaponTable& weapons, uint32_t hero_class, const OutfitSlots& slots) {
    if (hero_class == 7) return 0;
    for (const int hand : {kRightHand, kLeftHand})
        if (const WeaponRecord* w = weapons.find(slots[size_t(hand)]))
            return w->weapon_kind == 14 ? 12 : w->weapon_kind;
    return 0;
}

std::vector<Mat34> mounted_world(const Mounting& m, const std::vector<GrnBone>& item_skeleton,
                                 const std::vector<Mat34>& item_bind, const std::vector<GrnBone>& host_skeleton,
                                 const std::vector<Mat34>& host_world) {
    if (m.worn()) return worn_world(item_skeleton, host_skeleton, host_world);
    for (const std::string& bone : m.host_bones) {
        std::vector<Mat34> w = hung_world(item_skeleton, item_bind, m.socket, host_skeleton, host_world, bone);
        if (!w.empty()) return w;
    }
    // Kein Knochen dieses Namens: Granny liefert dann den Index 0, das Teil hängt an der Wurzel.
    if (host_skeleton.empty()) return {};
    return hung_world(item_skeleton, item_bind, m.socket, host_skeleton, host_world, host_skeleton[0].name);
}

}  // namespace sacred
