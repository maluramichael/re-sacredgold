#include "scene/texture_pages.h"

#include <algorithm>
#include <exception>

#include "assets/texture.h"
#include "core/log.h"

namespace sacred::scene {
namespace {
constexpr int kSlot = 256;
}

TexturePages::TexturePages(Renderer& r, const TextureArchive& archive, int slots, size_t standalone_budget)
    : r_(r), max_slots_(slots), standalone_budget_(standalone_budget) {
    set_.add(&archive);
    page_size_ = ((std::min)(2048, r.max_texture_size()) / kSlot) * kSlot;
    if (page_size_ < kSlot) page_size_ = 0;
    per_row_ = page_size_ / kSlot;
}

TexturePages::~TexturePages() {
    for (const Page& p : pages_) r_.destroy_texture(p.id);
    for (const auto& kv : entries_)
        if (kv.second.slot < 0) r_.destroy_texture(kv.second.ref.id);
    for (const auto& kv : animated_) r_.destroy_texture(kv.second);
}

TextureId TexturePages::animated(uint32_t key, const Image& img) {
    TextureId& id = animated_[key];
    if (id && r_.update_texture(id, img)) return id;
    if (id) r_.destroy_texture(id);  // andere Größe
    id = r_.create_texture(img);
    return id;
}

const TexRef* TexturePages::find(uint32_t index) {
    auto it = entries_.find(index);
    if (it == entries_.end()) return nullptr;
    it->second.last = frame_;
    if (it->second.slot >= 0) slots_[size_t(it->second.slot)].last = frame_;
    return &it->second.ref;
}

int TexturePages::add_page(bool argb4444) {
    if (!page_size_) return -1;
    if (int(slots_.size()) + per_row_ * per_row_ > max_slots_ && !slots_.empty()) return -1;
    Page p;
    p.argb4444 = argb4444;
    p.id =
        r_.create_texture(Image(page_size_, page_size_, 0u), argb4444 ? TexelFormat::Argb4444 : TexelFormat::Argb8888);
    if (!p.id) return -1;
    pages_.push_back(p);
    ++stats_.page_textures;
    const int first = int(slots_.size());
    for (int y = 0; y < per_row_; ++y)
        for (int x = 0; x < per_row_; ++x) {
            Slot s;
            s.page = int(pages_.size()) - 1;
            s.x = x * kSlot;
            s.y = y * kSlot;
            slots_.push_back(s);
        }
    return first;
}

void TexturePages::reserve(int pages_4444, int pages_8888) {
    for (int i = 0; i < pages_4444; ++i) add_page(true);
    for (int i = 0; i < pages_8888; ++i) add_page(false);
}

int TexturePages::take_slot(bool argb4444) {
    for (size_t i = 0; i < slots_.size(); ++i)
        if (!slots_[i].used && pages_[size_t(slots_[i].page)].argb4444 == argb4444) return int(i);
    const int fresh = add_page(argb4444);
    if (fresh >= 0) return fresh;
    // Voll: den am längsten unbenutzten Platz des Formats nehmen, nie einen aus diesem Bild.
    int victim = -1;
    uint64_t oldest = frame_;
    for (size_t i = 0; i < slots_.size(); ++i) {
        const Slot& s = slots_[i];
        if (pages_[size_t(s.page)].argb4444 != argb4444 || !s.used) continue;
        if (s.last < oldest) {
            oldest = s.last;
            victim = int(i);
        }
    }
    if (victim < 0) return -1;
    entries_.erase(slots_[size_t(victim)].index);
    slots_[size_t(victim)].used = false;
    ++stats_.evictions;
    return victim;
}

void TexturePages::evict_standalone(size_t need) {
    while (standalone_bytes_ + need > standalone_budget_) {
        auto victim = entries_.end();
        uint64_t oldest = frame_;
        for (auto it = entries_.begin(); it != entries_.end(); ++it)
            if (it->second.slot < 0 && it->second.last < oldest) {
                oldest = it->second.last;
                victim = it;
            }
        if (victim == entries_.end()) return;
        r_.destroy_texture(victim->second.ref.id);
        standalone_bytes_ -= victim->second.bytes;
        entries_.erase(victim);
        ++stats_.evictions;
    }
}

const TexRef* TexturePages::upload(uint32_t index, const Image& img, bool allow_page) {
    if (const TexRef* r = find(index)) return r;
    if (img.empty()) {
        failed_[index] = true;
        return nullptr;
    }
    const TextureArchive* archive = nullptr;
    uint32_t local = 0;
    const bool argb4444 = set_.resolve(index, &archive, &local) && archive->info(local).format == kTexArgb4444Zlib;
    Entry e;
    e.last = frame_;
    e.ref.width = img.width;
    e.ref.height = img.height;
    if (allow_page && page_size_ && img.width == kSlot && img.height == kSlot) {
        const int s = take_slot(argb4444);
        if (s < 0) return nullptr;
        Slot& slot = slots_[size_t(s)];
        const Page& page = pages_[size_t(slot.page)];
        if (!r_.update_texture_region(page.id, slot.x, slot.y, img)) {
            ++stats_.failures;
            return nullptr;
        }
        slot.used = true;
        slot.index = index;
        slot.last = frame_;
        e.slot = s;
        e.ref.id = page.id;
        e.ref.u0 = float(slot.x) / float(page_size_);
        e.ref.v0 = float(slot.y) / float(page_size_);
        e.ref.su = e.ref.sv = float(kSlot) / float(page_size_);
    } else {
        const size_t bytes = size_t(img.width) * size_t(img.height) * (argb4444 ? 2 : 4);
        evict_standalone(bytes);
        e.ref.id = r_.create_texture(img, argb4444 ? TexelFormat::Argb4444 : TexelFormat::Argb8888);
        if (!e.ref.id) {
            ++stats_.failures;
            failed_[index] = true;
            return nullptr;
        }
        e.bytes = bytes;
        standalone_bytes_ += bytes;
    }
    ++stats_.uploads;
    stats_.resident = entries_.size() + 1;
    stats_.standalone_bytes = standalone_bytes_;
    return &entries_.emplace(index, e).first->second.ref;
}

const TexRef* TexturePages::get(uint32_t index, bool allow_page) {
    if (const TexRef* r = find(index)) return r;
    const TextureArchive* archive = nullptr;
    uint32_t local = 0;
    if (failed_.count(index) || !set_.resolve(index, &archive, &local)) return nullptr;
    ++stats_.sync_decodes;
    try {
        return upload(index, archive->decode(local), allow_page);
    } catch (const std::exception& ex) {
        log_line("Textur %u: %s", index, ex.what());
        failed_[index] = true;
        return nullptr;
    }
}

}  // namespace sacred::scene
