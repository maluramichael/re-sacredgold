#include "audio/sound_pak.h"

#include <stdexcept>

#include "audio/mp3.h"
#include "audio/wave.h"

namespace sacred {

SoundPak::SoundPak(const std::string& path) : pak_(path) {
    if (pak_.magic() != "SND") throw std::runtime_error("kein SND-Archiv: " + path);
    for (uint32_t i = 0; i < pak_.count(); ++i)
        if (kind(i) != SoundKind::Empty) ids_.push_back(i);
}

SoundKind SoundPak::kind(uint32_t id) const {
    if (id >= pak_.count()) return SoundKind::Empty;
    const PakEntry& e = pak_.entry(id);
    if (e.offset == 0 || e.size == 0) return SoundKind::Empty;
    if (e.flags == kSoundFlagWave) return SoundKind::Wave;
    if (e.flags == kSoundFlagMp3) return SoundKind::Mp3;
    return SoundKind::Unknown;
}

std::vector<uint8_t> SoundPak::read(uint32_t id) const {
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
    throw std::runtime_error("Ton " + std::to_string(id) + ": unbekannte Kennung " +
                             std::to_string(pak_.entry(id).flags));
}

}  // namespace sacred
