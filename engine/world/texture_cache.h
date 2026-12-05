#pragma once
// Entpackte Texturen aus texture.pak nach Bedarf, mit Obergrenze für den Speicher (32-Bit-Prozess):
// die zuletzt am längsten unbenutzten fliegen zuerst raus. Ein Kachelblatt oder MIX-Atlas mit 256 x 256
// Texeln belegt entpackt 256 KB.
#include <cstdint>
#include <list>
#include <map>
#include <memory>

#include "assets/texture.h"

namespace sacred {

class TextureCache {
public:
    TextureCache(const TextureArchive& archive, size_t budget_bytes) : archive_(archive), budget_(budget_bytes) {}

    // Entpackte Textur oder nullptr, wenn der Eintrag fehlt, leer ist oder nicht entpackt werden kann.
    std::shared_ptr<const Image> get(uint32_t index);

    const TextureArchive& archive() const { return archive_; }
    size_t bytes() const { return bytes_; }
    size_t size() const { return entries_.size(); }
    uint32_t failures() const { return failures_; }

private:
    using Lru = std::list<uint32_t>;
    struct Entry {
        std::shared_ptr<const Image> image;
        Lru::iterator pos;
    };
    const TextureArchive& archive_;
    size_t budget_;
    size_t bytes_ = 0;
    uint32_t failures_ = 0;
    Lru lru_;  // vorne = zuletzt benutzt
    std::map<uint32_t, Entry> entries_;
};

}  // namespace sacred
