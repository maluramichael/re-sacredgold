#include "flow/soundtrack.h"

#include <algorithm>

#include "audio/audio_device.h"
#include "audio/music_table.h"
#include "audio/sound_bank.h"
#include "audio/stream.h"
#include "core/log.h"
#include "flow/area_music.h"
#include "world/sectors.h"

namespace sacred::flow {
namespace {

class DeviceOutput final : public SoundOutput {
public:
    DeviceOutput(AudioDevice& device, SoundBank& bank) : device_(device), bank_(bank) {}
    SoundHandle music(const std::string& track, float volume, bool loop) override {
        std::shared_ptr<PcmStream> s = bank_.open_music(track);
        return s ? device_.play_stream(s, volume, loop) : 0;
    }
    SoundHandle sound(uint32_t id, float volume, float pan) override {
        return device_.play(bank_.clip(id), volume, false, pan);
    }
    void stop(SoundHandle h) override { device_.mixer().stop(h); }
    void set_volume(SoundHandle h, float volume) override { device_.mixer().set_volume(h, volume); }
    bool playing(SoundHandle h) override { return device_.mixer().playing(h); }

private:
    AudioDevice& device_;
    SoundBank& bank_;
};

std::string track_of(uint32_t id) {
    const char* n = id ? music_name(id) : nullptr;
    return n ? n : "";
}

}  // namespace

std::unique_ptr<SoundOutput> device_output(AudioDevice& device, SoundBank& bank) {
    return std::make_unique<DeviceOutput>(device, bank);
}

std::string music_track(const game::MusicRequest& m) {
    uint32_t id = m.id;
    if (!m.name.empty()) {
        const uint32_t by_name = music_id(m.name);
        if (by_name) id = by_name;
    }
    if (id >= kFirstMusicId && id <= kLastMusicId) {
        const char* n = music_name(id);
        return n ? n : "";
    }
    return m.name;
}

float Soundtrack::target(const std::string& track) const {
    const float level = track.compare(0, 4, "ATMO") == 0 ? effects_volume_ : music_volume_;
    return level * track_factor(music_id(track));
}

bool Soundtrack::fading() const {
    return !before_.track.empty() || (!now_.track.empty() && now_.level < target(now_.track));
}

void Soundtrack::open(Stream& s, float level) {
    s.level = level;
    s.handle = out_ && !fast_ && !s.track.empty() ? out_->music(s.track, level, true) : 0;
}

void Soundtrack::close(Stream& s) {
    if (out_ && s.handle) out_->stop(s.handle);
    s = Stream();
}

// cMSS::playMusic ohne Schnitt (0x694510): dasselbe Stück bleibt, sonst steigt das neue von 0, während das alte fällt.
// Wer gerade ausblendet, kommt zurück, ohne neu zu beginnen (0x69C8A6).
void Soundtrack::crossfade(const std::string& track) {
    if (track.empty() || track == now_.track) return;
    if (track == before_.track) {
        std::swap(now_, before_);
    } else {
        close(before_);
        before_ = now_;
        now_ = Stream();
        now_.track = track;
        open(now_, 0.0f);
    }
    log_line("Musik: %s (Gebiet %u, Natur 0x%02X)", track.c_str(), area_, nature_);
}

bool Soundtrack::to_area_music() {
    const std::string music = track_of(area_);
    if (music.empty()) return false;  // Sektor 47,63 trägt 0xFFFFFFFF: kein Stück, der Wechsel wartet
    crossfade(music);
    return true;
}

bool Soundtrack::to_ambient() {
    const std::string loop = track_of(ambient_loop(area_, nature_));
    if (loop.empty()) return false;  // der Ort hat keine: was läuft, läuft weiter
    crossfade(loop);
    return true;
}

void Soundtrack::update(double dt, const SectorKey* sector) {
    if (!in_game_) return;
    if (control_ > 0) control_ = (std::max)(0.0, control_ - dt);
    // Das Weltbild meldet den Sektor nur, wenn er wechselt (0x62AC15), und nur mit Musik (0x62691D): ohne bleibt der
    // letzte Stand. Was in diesem Augenblick nicht geht (Blende, Jingle), wird nicht nachgeholt.
    const int at = sector ? sector->y * kSectorGrid + sector->x : -1;
    if (at != sector_) {
        sector_ = at;
        if (sector && sector->music) {
            area_ = sector->music;
            nature_ = sector->nature;
            if (area_holds_ambient(area_)) ambient_ = true;
            if (control_ <= 0) {  // 0x6824A2 bis 0x68252B
                if (ambient_)
                    to_ambient();
                else if (!fading() && !(out_ && jingle_ && out_->playing(jingle_)))
                    to_area_music();
            }
        }
    }
    // Wechsel zwischen Atmosphäre und Gebietsmusik (0x69BD00 bis 0x69BDF4). Die Uhr steht im Original in der
    // Dämmerung und bei Nacht; die gibt es hier noch nicht.
    timer_ += dt;
    if (area_ && !area_holds_ambient(area_)) {
        if (timer_ > kPeaceTurnSeconds && fading()) timer_ -= kPeaceTurnInFade;
        if (timer_ > kPeaceTurnSeconds && control_ <= 0) {
            if (ambient_ ? to_area_music() : to_ambient()) {  // gelingt er nicht, im nächsten Bild noch einmal
                ambient_ = !ambient_;
                timer_ = 0;
            }
        }
    }
    // Blende, linear über 7 s (0x69C4BB bis 0x69C974).
    const float step = float(dt / kCrossfadeSeconds);
    if (!now_.track.empty()) {
        const float to = target(now_.track);
        now_.level = (std::min)(to, now_.level + to * step);
        if (out_ && now_.handle) out_->set_volume(now_.handle, now_.level);
    }
    if (!before_.track.empty()) {
        before_.level -= target(before_.track) * step;
        if (before_.level <= 0)
            close(before_);
        else if (out_ && before_.handle)
            out_->set_volume(before_.handle, before_.level);
    }
}

void Soundtrack::apply_volumes() {
    // Während einer Blende liest diese die Regler selbst (docs/module-audio.md).
    if (now_.track.empty() || !before_.track.empty()) return;
    now_.level = target(now_.track);
    if (out_ && now_.handle) out_->set_volume(now_.handle, now_.level);
}

void Soundtrack::set_music_volume(float volume) {
    music_volume_ = volume;
    apply_volumes();
}

void Soundtrack::set_effects_volume(float volume) {
    effects_volume_ = volume;
    apply_volumes();
}

void Soundtrack::play_music(const std::string& track) {
    in_game_ = false;
    close(before_);
    close(now_);
    now_.track = track;
    open(now_, target(track));
}

SoundHandle Soundtrack::keep(SoundHandle h) {
    // Ausgeklungene vergessen, damit die Liste nicht wächst.
    sounds_.erase(std::remove_if(sounds_.begin(), sounds_.end(), [this](SoundHandle s) { return !out_->playing(s); }),
                  sounds_.end());
    if (h) sounds_.push_back(h);
    return h;
}

void Soundtrack::request(const game::MusicRequest& m) {
    if (m.control >= 0) {  // SetScriptSoundControle (0x6791C0)
        log_line("Skript: Tonsteuerung %d", m.control);
        control_ = m.control ? kScriptControlSeconds : 0;
        if (m.control) {
            if (!ambient_) timer_ = kPeaceTurnNow;
        } else if (area_) {
            if (ambient_)
                to_ambient();
            else
                to_area_music();
        }
        return;
    }
    const std::string track = music_track(m);
    if (track.empty()) {
        log_line("Skript: Musik %s (%u) unbekannt", m.name.c_str(), m.id);
        return;
    }
    log_line("Skript: %s %s (%u)", m.jingle ? "Jingle" : "Musik", track.c_str(), m.id);
    if (!m.jingle) {  // PlayMusic (0x4ADAA0): Blende auf demselben Strom, die Phase bleibt
        crossfade(track);
        return;
    }
    // PlayJingle (0x694FE0): einmal, über dem Strom; läuft dort gerade Musik, weicht sie der Atmosphäre.
    if (!ambient_) timer_ = kPeaceTurnNow;
    if (!out_ || fast_) return;
    if (jingle_) out_->stop(jingle_);
    jingle_ = out_->music(track, target(track), false);
}

SoundHandle Soundtrack::sound(uint32_t id, float volume, float pan) {
    if (!out_ || fast_) return 0;
    return keep(out_->sound(id, volume, pan));
}

void Soundtrack::stop(SoundHandle h) {
    if (out_ && h) out_->stop(h);
}

// Alles verstummt, das Stück des Stroms bleibt gemerkt.
void Soundtrack::silence() {
    for (SoundHandle h : sounds_) stop(h);
    sounds_.clear();
    stop(jingle_);
    jingle_ = 0;
    close(before_);
    stop(now_.handle);
    now_.handle = 0;
}

// Zurücksetzen wie 0x676E00: Atmosphäre, Uhr 0, kein Gebiet, keine Skriptsteuerung.
void Soundtrack::reset() {
    in_game_ = false;
    ambient_ = true;
    timer_ = 0;
    control_ = 0;
    sector_ = -1;
    area_ = 0;
    nature_ = 0;
}

void Soundtrack::follow(const FlowRequest& r) {
    switch (r.kind) {
        case FlowRequest::Kind::StartLoading: {
            // Was aus dem alten Spiel klingt, verstummt; die Menümusik klingt über dem Ladebildschirm weiter.
            const bool from_game = in_game_;
            for (SoundHandle h : sounds_) stop(h);
            sounds_.clear();
            stop(jingle_);
            jingle_ = 0;
            if (from_game) {
                close(before_);
                close(now_);
            }
            reset();
            break;
        }
        case FlowRequest::Kind::EnterGame:
            log_line("Sprung: Spiel");
            if (!in_game_) {  // neues Spiel oder geladen: der Strom beginnt leer, das erste Bild blendet ein
                silence();
                now_ = Stream();
                in_game_ = true;
            } else if (!now_.track.empty() && !now_.handle) {  // nach einem Film im Spiel
                open(now_, now_.level);                        // eine angefangene Blende geht weiter
            }
            break;
        case FlowRequest::Kind::PlayMovies:  // der Film bringt seinen Ton mit
            silence();
            if (!in_game_) now_ = Stream();
            break;
        case FlowRequest::Kind::LeaveGame:  // die Menümusik fordert danach das Menü an
        case FlowRequest::Kind::Quit:
            silence();
            now_ = Stream();
            reset();
            break;
    }
}

void Soundtrack::set_fast(bool fast) {
    if (fast == fast_) return;
    fast_ = fast;
    if (fast_) {
        silence();
    } else if (!now_.track.empty()) {
        open(now_, target(now_.track));
    }
}

}  // namespace sacred::flow
