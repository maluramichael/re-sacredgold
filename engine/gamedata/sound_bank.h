#pragma once
// Zwischenspeicher für dekodierte Töne aus sound.pak und Zugang zu Profilen und Musik, fadensicher.
// Ein Ton wird beim ersten Abruf gelesen und dekodiert (WAV eigener Dekoder, MP3 über ACM) und bleibt
// danach im Speicher, bis neuere den Platz brauchen (kBudgetBytes, die am längsten unbenutzten gehen zuerst).
// Laufende Stimmen behalten ihren Ton. Fehlt er oder ist er unlesbar, steht das einmal im Log, und clip() gibt nullptr.
#include <cstdint>
#include <map>
#include <memory>
#include <string>

#include "audio/lock.h"
#include "gamedata/sound_pak.h"
#include "gamedata/sound_profile_pick.h"

namespace sacred {

class Vfs;
class PcmStream;
struct SoundClip;

class SoundBank {
public:
    // Liest PAK/sound.pak und PAK/sndProfiles.pak über das Vfs (Mods dürfen beide ersetzen).
    explicit SoundBank(const Vfs& vfs);

    const SoundPak& pak() const { return pak_; }
    const SoundProfiles& profiles() const { return profiles_; }

    // Dekodierter Ton nach Kennung, nullptr wenn er fehlt (einmal ins Log).
    std::shared_ptr<const SoundClip> clip(uint32_t id);
    // Variante einer Profilgruppe wie das Original (Platz random & 7), 0 wenn leer.
    uint16_t pick(uint32_t profile, int group, uint32_t random) const;

    // Musik als Strom (mp3/<Name>.mp3 über das Vfs), nullptr mit Logzeile, wenn die Datei fehlt.
    // name: Dateiname mit oder ohne ".mp3".
    std::shared_ptr<PcmStream> open_music(const std::string& name) const;
    // Musik nach Kennung (music_table.h), nullptr wenn die Kennung keine Musik ist.
    std::shared_ptr<PcmStream> open_music(uint32_t id) const;

    static constexpr size_t kBudgetBytes = 48u << 20;
    size_t cached_bytes() const {
        const ScopedLock guard(lock_);
        return bytes_;
    }
    size_t cached() const {
        ScopedLock guard(lock_);
        return cache_.size();
    }

private:
    const Vfs& vfs_;
    SoundPak pak_;
    SoundProfiles profiles_;
    mutable CriticalSection lock_;
    struct Cached {
        std::shared_ptr<const SoundClip> clip;  // nullptr = fehlt (schon gemeldet)
        size_t bytes = 0;
        uint64_t used = 0;
    };
    void make_room(size_t bytes);
    std::map<uint32_t, Cached> cache_;
    size_t bytes_ = 0;
    uint64_t clock_ = 0;
};

}  // namespace sacred
