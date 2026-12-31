#include "gamedata/am_container.h"

#include <stdexcept>

#include "re/inflate.h"

namespace sacred {

const AmEntry* AmDirectory::find(uint32_t tag) const {
    for (const AmEntry& e : entries)
        if (e.tag == tag) return &e;
    return nullptr;
}

AmDirectory am_directory(ByteView file) {
    if (file.size < 0x1C0) throw std::runtime_error("AMH: Datei zu klein");
    AmDirectory d;
    d.magic = std::string(reinterpret_cast<const char*>(file.data), 3);
    if (d.magic != "AMH" && d.magic != "AMS") throw std::runtime_error("AMH: Kennung fehlt");
    d.version = file.read<uint8_t>(3);
    const uint32_t slots = file.read<uint32_t>(4);
    if (slots == 0 || slots > 64) throw std::runtime_error("AMH: unplausible Zahl der Plätze");
    const size_t table_end = 0x100 + 12 * size_t(slots);
    if (table_end > file.size) throw std::runtime_error("AMH: Verzeichnis länger als die Datei");
    for (uint32_t slot = 0; slot < slots; ++slot) {
        AmEntry e;
        e.tag = file.read<uint32_t>(0x100 + 12 * size_t(slot));
        e.offset = file.read<uint32_t>(0x104 + 12 * size_t(slot));
        e.size = file.read<uint32_t>(0x108 + 12 * size_t(slot));
        if (e.tag != 0) d.entries.push_back(e);
    }
    for (size_t i = 0; i < d.entries.size(); ++i) {
        AmEntry& e = d.entries[i];
        const size_t end = i + 1 < d.entries.size() ? d.entries[i + 1].offset : file.size;
        if (e.offset < table_end || e.offset > end || end > file.size)
            throw std::runtime_error("AMH: Abschnitte nicht in Reihenfolge");
        e.disk = end - e.offset;
    }
    return d;
}

std::vector<uint8_t> am_unpack(ByteView file, const AmEntry& e, bool* compressed) {
    const ByteView disk = file.sub(e.offset, e.disk);
    const bool packed = disk.size >= 32 && disk.read<uint32_t>(0) == kAmCompressed;
    if (compressed) *compressed = packed;
    if (!packed) return std::vector<uint8_t>(disk.begin(), disk.end());
    // Größe 0 hieße für den Entpacker "ohne Grenze"; kein echter Abschnitt ist so.
    if (e.size == 0 || e.size > kAmMaxSection) throw std::runtime_error("AMH: Abschnitt mit unplausibler Größe");
    const uint32_t csize = disk.read<uint32_t>(4);
    std::vector<uint8_t> data = re::zlib_decompress(disk.sub(32, csize), e.size, e.size);
    if (data.size() != e.size) throw std::runtime_error("AMH: entpackte Größe stimmt nicht");
    return data;
}

}  // namespace sacred
