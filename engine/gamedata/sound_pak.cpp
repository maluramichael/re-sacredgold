#include "gamedata/sound_pak.h"

#include <algorithm>
#include <stdexcept>

#include "audio/mp3.h"
#include "audio/wave.h"
#include "core/file.h"
#include "core/log.h"
#include "mods/mod_set.h"

namespace sacred {

SoundPak::SoundPak(const std::string& path) : pak_(path) {
    if (pak_.magic() != "SND") throw std::runtime_error("kein SND-Archiv: " + path);
    for (uint32_t i = 0; i < pak_.count(); ++i)
        if (kind(i) != SoundKind::Empty) ids_.push_back(i);
    // Ersatz aus Mods (sounds/<nummer>.wav|.mp3), nur Nummern innerhalb des Verzeichnisses.
    const std::shared_ptr<const ModSet> mods = active_mods();
    for (uint32_t id : mods->sound_ids()) {
        bool mp3 = false;
        const ModFile* f = mods->sound(id, &mp3);
        if (id >= pak_.count()) {
            log_line("Mod-Ton %s: Nummer %u liegt hinter den %u Plätzen von sound.pak, übergangen", f->path.c_str(), id,
                     pak_.count());
            continue;
        }
        loose_[id] = {f->path, mp3};
        if (!std::binary_search(ids_.begin(), ids_.end(), id))
            ids_.insert(std::lower_bound(ids_.begin(), ids_.end(), id), id);
    }
    if (!loose_.empty()) log_line("Mods: %zu Töne in %s ersetzt", loose_.size(), path.c_str());
}

SoundKind SoundPak::kind(uint32_t id) const {
    auto loose = loose_.find(id);
    if (loose != loose_.end()) return loose->second.mp3 ? SoundKind::Mp3 : SoundKind::Wave;
    if (id >= pak_.count()) return SoundKind::Empty;
    const PakEntry& e = pak_.entry(id);
    if (e.offset == 0 || e.size == 0) return SoundKind::Empty;
    if (e.flags == kSoundFlagWave) return SoundKind::Wave;
    if (e.flags == kSoundFlagMp3) return SoundKind::Mp3;
    return SoundKind::Unknown;
}

std::vector<uint8_t> SoundPak::read(uint32_t id) const {
    auto loose = loose_.find(id);
    if (loose != loose_.end()) {
        std::vector<uint8_t> data = read_file(loose->second.path);
        // ID3v2: "ID3", Version, Flags, Größe in 4 x 7 Bit (synchsicher), danach die Frames.
        if (loose->second.mp3 && data.size() >= 10 && data[0] == 'I' && data[1] == 'D' && data[2] == '3') {
            const size_t tag = 10 + (size_t(data[6] & 0x7F) << 21 | size_t(data[7] & 0x7F) << 14 |
                                     size_t(data[8] & 0x7F) << 7 | size_t(data[9] & 0x7F));
            data.erase(data.begin(), data.begin() + std::ptrdiff_t((std::min)(tag, data.size())));
        }
        return data;
    }
    if (kind(id) == SoundKind::Empty) return {};
    const PakEntry& e = pak_.entry(id);
    if (uint64_t(e.offset) + e.size > pak_.file_size())
        throw std::runtime_error("Ton " + std::to_string(id) + " reicht über das Dateiende");
    return pak_.read(e.offset, e.size);
}

std::shared_ptr<SoundClip> SoundPak::decode(uint32_t id) const {
    const SoundKind k = kind(id);
    if (k == SoundKind::Empty) return nullptr;
    const std::vector<uint8_t> raw = read(id);
    const ByteView v(raw.data(), raw.size());
    if (k == SoundKind::Wave) return decode_wave(WaveFile::parse(v));
    if (k == SoundKind::Mp3) return decode_mp3(v);
    if (replaced(id)) throw std::runtime_error("Ton " + std::to_string(id) + ": Ersatzdatei unbekannt");
    throw std::runtime_error("Ton " + std::to_string(id) + ": unbekannte Kennung " +
                             std::to_string(pak_.entry(id).flags));
}

}  // namespace sacred
