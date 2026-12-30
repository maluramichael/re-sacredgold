#pragma once
// The original's own data as the hook reads it. Addresses are those of Sacred.exe 2.28 (md5 b35c68aa...).
#include <windows.h>
#include <cstddef>
#include <cstdint>

const uintptr_t kScriptManager = 0xAACF80, kObjectManager = 0xAD5C40;
typedef void*(__fastcall* ObjectByIdFn)(void*, int, unsigned);  // thiscall

template <class T>
T rd(const void* base, size_t offset) {
    return *reinterpret_cast<const T*>(static_cast<const char*>(base) + offset);
}
inline unsigned object_count() {
    void* om = *reinterpret_cast<void**>(kObjectManager);
    return om ? unsigned((rd<uintptr_t>(om, 8) - rd<uintptr_t>(om, 4)) / 4) : 0;
}
inline char* object(unsigned id) {
    void* om = *reinterpret_cast<void**>(kObjectManager);
    if (!om || !id || id >= object_count()) return nullptr;
    return static_cast<char*>(reinterpret_cast<ObjectByIdFn>(0x5FE000)(om, 0, id));
}
// Objects with a health and a dialogue field: the record is readable that far.
inline bool is_creature(const char* o) {
    char probe[4];
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), o + 0x4DC, probe, sizeof(probe), &got) != 0;
}

// Time of the game in ms.
inline double game_ms() { return *reinterpret_cast<double*>(0xCD7A60) * 1000; }
