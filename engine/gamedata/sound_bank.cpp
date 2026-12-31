#include "gamedata/sound_bank.h"
#include "platform/os.h"

#include <cstring>
#include <exception>

#include "assets/vfs.h"
#include "audio/stream.h"
#include "audio/wave.h"
#include "core/log.h"
#include "gamedata/music_table.h"

namespace sacred {

SoundBank::SoundBank(const Vfs& vfs)
    : vfs_(vfs), pak_(vfs.require("PAK/sound.pak")), profiles_(vfs.require("PAK/sndProfiles.pak")) {}

std::shared_ptr<const SoundClip> SoundBank::clip(uint32_t id) {
    re::LockGuard guard(lock_);
    auto it = cache_.find(id);
    if (it != cache_.end()) {
        it->second.used = ++clock_;
        return it->second.clip;
    }
    std::shared_ptr<const SoundClip> c;
    try {
        if (pak_.kind(id) == SoundKind::Empty) {
            log_line("Ton %u: nicht in sound.pak", id);
        } else {
            c = pak_.decode(id);
            if (!c) log_line("Ton %u: MP3 ohne ACM-Codec, bleibt stumm", id);
        }
    } catch (const std::exception& e) {
        log_line("Ton %u: %s", id, e.what());
    }
    const size_t bytes = c ? c->samples.size() * sizeof(int16_t) : 0;
    make_room(bytes);
    cache_[id] = Cached{c, bytes, ++clock_};
    bytes_ += bytes;
    return c;
}

void SoundBank::make_room(size_t bytes) {
    while (bytes_ && bytes_ + bytes > kBudgetBytes) {
        auto oldest = cache_.end();
        for (auto it = cache_.begin(); it != cache_.end(); ++it)
            if (it->second.bytes && (oldest == cache_.end() || it->second.used < oldest->second.used)) oldest = it;
        bytes_ -= oldest->second.bytes;
        cache_.erase(oldest);
    }
}

uint16_t SoundBank::pick(uint32_t profile, int group, uint32_t random) const {
    const SoundProfile* p = profiles_.at(profile);
    return p ? p->pick(group, random) : 0;
}

std::shared_ptr<PcmStream> SoundBank::open_music(const std::string& name) const {
    std::string file = name;
    if (file.size() < 4 || _stricmp(file.c_str() + file.size() - 4, ".mp3") != 0) file += ".mp3";
    const std::string path = vfs_.find("mp3/" + file);
    if (path.empty()) {
        log_line("Musik %s: nicht gefunden", file.c_str());
        return nullptr;
    }
    try {
        return std::make_shared<Mp3FileStream>(path);
    } catch (const std::exception& e) {
        log_line("Musik %s: %s", file.c_str(), e.what());
        return nullptr;
    }
}

std::shared_ptr<PcmStream> SoundBank::open_music(uint32_t id) const {
    const char* n = music_name(id);
    return n ? open_music(std::string(n)) : nullptr;
}

}  // namespace sacred
