#include "game/cheat_mark.h"

#include <exception>

#include "game/save_io.h"

namespace sacred::game {
namespace {
constexpr uint32_t kCheatMarkVersion = 1;
constexpr uint32_t kCheatUsed = 1;  // Bit 0 der Flags
}  // namespace

SaveSection cheat_mark_section() {
    SaveWriter w;
    w.u32(kCheatMarkVersion);
    w.u32(kCheatUsed);
    SaveSection s;
    s.tag = kCheatSaveTag;
    s.data = w.take();
    return s;
}

bool cheat_mark_in(ByteView save) {
    const ByteView body = find_save_section(save, kCheatSaveTag);
    if (!body.data) return false;
    try {
        SaveReader r(body);
        if (r.u32() != kCheatMarkVersion) return false;
        return (r.u32() & kCheatUsed) != 0;
    } catch (const std::exception&) {
        return false;
    }
}

}  // namespace sacred::game
