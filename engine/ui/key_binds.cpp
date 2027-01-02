#include "ui/key_binds.h"

namespace sacred {
namespace {

bool chosen_elsewhere(const KeyBinds& binds, const KeySlots& chosen, uint8_t vk) {
    for (size_t i = 0; i < kKeyActionCount; ++i)
        for (size_t k = 0; k < 2; ++k)
            if (chosen[i][k] && binds.vk[i][k] == vk) return true;
    return false;
}

}  // namespace

void fill_keys(KeyBinds& binds, const KeySlots& chosen, KeyLayout layout, int loot_key) {
    const KeyBinds keys(layout);
    for (size_t i = 0; i < kKeyActionCount; ++i)
        for (size_t k = 0; k < 2; ++k) {
            if (chosen[i][k]) continue;
            const uint8_t vk = keys.vk[i][k];
            binds.vk[i][k] = vk == loot_key || chosen_elsewhere(binds, chosen, vk) ? uint8_t(0) : vk;
        }
}

KeyBinds keys_in_layout(const KeyBinds& binds, KeyLayout from, KeyLayout to, int loot_key) {
    if (from == to) return binds;
    const KeyBinds old(from);
    KeySlots chosen{};
    for (size_t i = 0; i < kKeyActionCount; ++i)
        for (size_t k = 0; k < 2; ++k) chosen[i][k] = binds.vk[i][k] != old.vk[i][k];
    KeyBinds out = binds;
    fill_keys(out, chosen, to, loot_key);
    return out;
}

}  // namespace sacred
