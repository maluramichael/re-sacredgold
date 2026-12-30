#pragma once
// Counting fights in the original (docs/slice.md): what the hero and his foe are worth, every blow as the game itself
// resolves it, and the items on the ground. One text file per name.
//   stats: "hero" and "foe" lines, after every blow a "blow" line before them
//   ground: one "item" line per item near the hero, between "ground" and "end"
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>
#include "game_memory.h"

namespace fight {

inline char g_stats_file[MAX_PATH];
inline unsigned g_last_foe;  // struck last by the hero
inline double g_last_blow;  // game time of the hero's last blow

// Lines of an earlier run must not count again: the first use of a name in a run starts its file anew.
inline void path_of(char* out, const char* folder, const char* name) {
    static std::set<std::string> started;
    wsprintfA(out, "%s\\%s.txt", folder, name);
    if (started.insert(name).second) DeleteFileA(out);
}

// Values as the statistics window shows them: attack and defence are base times factor, the physical damage runs from
// the end at +0x42E to the one at +0x41E, each times the factor at +0x43E and 1 + the bonus at +0x44E.
inline void values(FILE* f, const char* who, unsigned id) {
    const char* o = object(id);
    if (!o || !is_creature(o)) return;
    const float factor = rd<float>(o, 0x43E) * (1 + rd<float>(o, 0x44E));
    fprintf(f, "%s %.0f id=%u type=%u level=%u hp=%d/%d attack=%.1f defence=%.1f damage=%.2f-%.2f at=%d,%d xp=%d\n", who,
            game_ms(), id, rd<unsigned>(o, 0x10), rd<unsigned short>(o, 0x3FE), rd<int>(o, 0x4D8), rd<int>(o, 0x4D4),
            rd<float>(o, 0x402) * rd<float>(o, 0x48E), rd<float>(o, 0x406) * rd<float>(o, 0x492),
            rd<float>(o, 0x42E) * factor, rd<float>(o, 0x41E) * factor, rd<int>(o, 0x1C),
            rd<int>(o, 0x20), rd<int>(o, 0x3B4));
}

// Seconds the hero has been in combat stance since his last death (0x424650 of his statistics, 0x425290): they raise
// his damage.
inline unsigned survived() {
    typedef void*(__cdecl* StatisticsFn)(unsigned);
    typedef unsigned(__fastcall* SecondsFn)(void*);
    void* statistics = reinterpret_cast<StatisticsFn>(0x425290)(1);
    return statistics ? reinterpret_cast<SecondsFn>(0x424650)(statistics) : 0;
}

// The one place where a creature takes a strike (0x532047 in cCreature::receive_event) calls 0x56B130 with the
// target's values (its creature at +4), the event (attacker at +8) and gets the damage back, 0 for a miss.
typedef int(__fastcall* StrikeFn)(char* values, int, const char* event, void* out, int);
inline int __fastcall my_strike(char* target, int edx, const char* event, void* out, int last) {
    const unsigned from = rd<unsigned>(event, 8);
    const char* o = rd<const char*>(target, 4);
    const unsigned to = rd<unsigned>(o, 0xC);
    const int before = rd<int>(o, 0x4D8);
    const int damage = reinterpret_cast<StrikeFn>(0x56B130)(target, edx, event, out, last);
    if (from == 1) g_last_foe = to, g_last_blow = game_ms();
    FILE* f = *g_stats_file ? fopen(g_stats_file, "a") : nullptr;
    if (f) {
        fprintf(f, "blow %.0f from=%u to=%u damage=%d hp=%d survived=%u\n", game_ms(), from, to, damage, before,
                survived());
        values(f, "hero", 1);
        values(f, "foe", from == 1 ? to : from);
        fclose(f);
    }
    return damage;
}

inline void hook_strikes() {
    BYTE* call = reinterpret_cast<BYTE*>(0x532047);
    DWORD old = 0;
    if (call[0] != 0xE8 || !VirtualProtect(call, 5, PAGE_EXECUTE_READWRITE, &old)) return;
    *reinterpret_cast<INT32*>(call + 1) = INT32(reinterpret_cast<BYTE*>(my_strike) - (call + 5));
    VirtualProtect(call, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), call, 5);
}

inline void stats(const char* folder, const char* name) {
    *g_stats_file = 0;
    if (!*name) return;
    hook_strikes();
    path_of(g_stats_file, folder, name);
    if (FILE* f = fopen(g_stats_file, "a")) {
        values(f, "hero", 1);
        values(f, "foe", g_last_foe);
        fclose(f);
    }
}

// Kind of an item by its class (named by the type information in the exe), nullptr for any other object.
inline const char* item_kind(const char* o) {
    switch (rd<uintptr_t>(o, 0)) {
        case 0x891A64: return "armour";
        case 0x891B0C: return "item";
        case 0x891B60: return "smith";  // cBsItem3D
        case 0x891C00: return "potion";
        case 0x891C50: return "ring";
        case 0x891CA0: return "scroll";
        case 0x891CF0: return "shield";
        case 0x891D40: return "special";
        case 0x891D90: return "upgrade";
        case 0x891DE0: return "weapon";
        default: return nullptr;
    }
}
// The items within 12 cells of the hero.
inline void ground(const char* folder, const char* name) {
    char path[MAX_PATH];
    path_of(path, folder, name);
    const char* hero = object(1);
    FILE* f = hero ? fopen(path, "a") : nullptr;
    if (!f) return;
    fprintf(f, "ground %.0f\n", game_ms());
    for (unsigned id = 2; id < object_count(); ++id) {
        const char* o = object(id);
        const char* kind = o ? item_kind(o) : nullptr;
        if (!kind) continue;
        const int x = rd<int>(o, 0x1C), y = rd<int>(o, 0x20);
        if (abs(x - rd<int>(hero, 0x1C)) > 12 * 54 || abs(y - rd<int>(hero, 0x20)) > 12 * 54) continue;
        fprintf(f, "item id=%u type=%u kind=%s at=%d,%d\n", id, rd<unsigned>(o, 0x10), kind, x, y);
    }
    fprintf(f, "end\n");
    fclose(f);
}

inline unsigned nearest(unsigned type) {
    const char* hero = object(1);
    unsigned best = 0;
    double best_d = 1e18;
    for (unsigned id = 2; hero && id < object_count(); ++id) {
        const char* o = object(id);
        if (!o || rd<unsigned>(o, 0x10) != type || !is_creature(o) || rd<int>(o, 0x4D8) <= 0) continue;
        const double dx = rd<int>(o, 0x1C) - rd<int>(hero, 0x1C), dy = rd<int>(o, 0x20) - rd<int>(hero, 0x20);
        if (dx * dx + dy * dy < best_d) best_d = dx * dx + dy * dy, best = id;
    }
    return best;
}

// Every kill has the same hero: full health, and still on his level. The share of experience on Bronze (Balance.bin,
// read at 0x57DB0E) goes to 0, which leaves 1 point per kill. The points themselves must stay alone: the game keeps a
// second copy, and a hero whose two differ dies.
inline void fresh_hero(char* hero) {
    *reinterpret_cast<int*>(hero + 0x4D8) = rd<int>(hero, 0x4D4);
    *reinterpret_cast<float*>(0xAD4C14) = 0;
}

}  // namespace fight
