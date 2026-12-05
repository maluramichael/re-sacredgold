#include "gamedata/triggers.h"

#include <stdexcept>

#include "core/file.h"

namespace sacred {

TriggerTable TriggerTable::load(const std::string& path) {
    std::vector<uint8_t> data = read_file(path);
    return parse({data.data(), data.size()});
}

TriggerTable TriggerTable::parse(ByteView file) {
    if (file.size < 0x10C || std::string(reinterpret_cast<const char*>(file.data), 3) != "TRG" ||
        file.read<uint8_t>(3) != 1)
        throw std::runtime_error("Triggers.PAK: keine TRG-v1-Datei");
    const uint32_t count = file.read<uint32_t>(4);
    TriggerTable t;
    t.dir_flags = file.read<uint32_t>(0x100);
    t.dir_offset = file.read<uint32_t>(0x104);
    t.dir_size = file.read<uint32_t>(0x108);
    if (uint64_t(count) * Trigger::kSize != t.dir_size || uint64_t(t.dir_offset) + t.dir_size > file.size)
        throw std::runtime_error("Triggers.PAK: Verzeichniseintrag passt nicht zur Anzahl");
    t.triggers_.resize(count);
    for (uint32_t i = 0; i < count; ++i) {
        ByteView r = file.sub(t.dir_offset + size_t(i) * Trigger::kSize, Trigger::kSize);
        Trigger& g = t.triggers_[i];
        g.id = r.read<uint32_t>(0);
        g.word_04 = r.read<uint16_t>(4);
        g.lo = r.read<uint16_t>(6);
        g.hi = r.read<uint16_t>(8);
        g.state = r.read<uint16_t>(10);
        g.tail = r.read<uint32_t>(12);
        for (uint8_t b : r) g.used = g.used || b != 0;
    }
    return t;
}

size_t TriggerTable::used_count() const {
    size_t n = 0;
    for (const Trigger& g : triggers_) n += g.used ? 1 : 0;
    return n;
}

}  // namespace sacred
