#include "world/texture_cache.h"

#include <exception>

#include "core/log.h"

namespace sacred {

std::shared_ptr<const Image> TextureCache::get(uint32_t index) {
    auto it = entries_.find(index);
    if (it != entries_.end()) {
        lru_.splice(lru_.begin(), lru_, it->second.pos);
        return it->second.image;
    }
    std::shared_ptr<const Image> img;
    if (index < archive_.count()) {
        try {
            Image decoded = archive_.decode(index);
            if (!decoded.empty()) img = std::make_shared<const Image>(std::move(decoded));
        } catch (const std::exception& e) {
            ++failures_;
            log_line("Textur %u: %s", index, e.what());
        }
    }
    const size_t size = img ? img->pixels.size() * 4 : 0;
    while (bytes_ + size > budget_ && !lru_.empty()) {
        auto victim = entries_.find(lru_.back());
        bytes_ -= victim->second.image ? victim->second.image->pixels.size() * 4 : 0;
        entries_.erase(victim);
        lru_.pop_back();
    }
    lru_.push_front(index);
    entries_[index] = Entry{img, lru_.begin()};
    bytes_ += size;
    return img;
}

}  // namespace sacred
