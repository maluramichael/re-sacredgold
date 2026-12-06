#include "flow/soundtrack.h"

#include <algorithm>

#include "audio/audio_device.h"
#include "audio/music_table.h"
#include "audio/sound_bank.h"
#include "audio/stream.h"
#include "core/log.h"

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

void Soundtrack::set_music_volume(float volume) {
    volume_ = volume;
    if (out_ && music_) out_->set_volume(music_, volume_);
}

void Soundtrack::stop_music() {
    if (out_ && music_) out_->stop(music_);
    music_ = 0;
}

void Soundtrack::start_music() {
    if (!out_ || fast_ || track_.empty()) return;
    music_ = out_->music(track_, volume_, true);
}

void Soundtrack::play_music(const std::string& track) {
    stop_music();
    track_ = track;
    start_music();
}

SoundHandle Soundtrack::keep(SoundHandle h) {
    // Ausgeklungene vergessen, damit die Liste nicht wächst.
    sounds_.erase(std::remove_if(sounds_.begin(), sounds_.end(), [this](SoundHandle s) { return !out_->playing(s); }),
                  sounds_.end());
    if (h) sounds_.push_back(h);
    return h;
}

void Soundtrack::request(const game::MusicRequest& m) {
    const std::string track = music_track(m);
    if (track.empty()) {
        log_line("Skript: Musik %s (%u) unbekannt", m.name.c_str(), m.id);
        return;
    }
    log_line("Skript: %s %s (%u)", m.jingle ? "Jingle" : "Musik", track.c_str(), m.id);
    if (!m.jingle) play_music(track);
    else if (out_ && !fast_) keep(out_->music(track, volume_, false));
}

SoundHandle Soundtrack::sound(uint32_t id, float volume, float pan) {
    if (!out_ || fast_) return 0;
    return keep(out_->sound(id, volume, pan));
}

void Soundtrack::stop(SoundHandle h) {
    if (out_ && h) out_->stop(h);
}

void Soundtrack::stop_sounds() {
    for (SoundHandle h : sounds_) stop(h);
    sounds_.clear();
}

void Soundtrack::jump() { stop_sounds(); }

void Soundtrack::jump(const std::string& music) {
    stop_sounds();
    // Läuft das Stück schon, bleibt es: ein Sprung in dieselbe Musik setzt sie nicht zurück.
    if (music == track_ && out_ && music_ && out_->playing(music_)) return;
    play_music(music);
}

void Soundtrack::follow(const FlowRequest& r, const std::string& scene_music) {
    switch (r.kind) {
    case FlowRequest::Kind::StartLoading: jump(); break;
    case FlowRequest::Kind::EnterGame:
        log_line("Sprung: Spiel, Musik %s", scene_music.empty() ? "keine" : scene_music.c_str());
        jump(scene_music);
        break;
    case FlowRequest::Kind::PlayMovies:  // der Film bringt seinen Ton mit
    case FlowRequest::Kind::LeaveGame:   // die Menümusik fordert danach das Menü an
    case FlowRequest::Kind::Quit: jump(std::string()); break;
    }
}

void Soundtrack::set_fast(bool fast) {
    if (fast == fast_) return;
    fast_ = fast;
    if (fast_) {
        stop_sounds();
        stop_music();
    } else {
        start_music();
    }
}

}  // namespace sacred::flow
