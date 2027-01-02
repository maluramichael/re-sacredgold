#include "flow/soundtrack.h"

#include <algorithm>

#include "audio/audio_device.h"
#include "audio/stream.h"
#include "core/log.h"
#include "flow/area_music.h"
#include "gamedata/music_table.h"
#include "gamedata/sound_bank.h"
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
    const bool atmosphere = track.compare(0, 4, "ATMO") == 0;
    if (!levels_.enabled || (music_muted_ && !atmosphere)) return 0.0f;
    return (atmosphere ? levels_.effects : levels_.music) * track_factor(music_id(track));
}

bool Soundtrack::fading() const {
    return !before_.track.empty() || (!now_.track.empty() && now_.level < 1.0f && target(now_.track) > 0);
}

void Soundtrack::open(Stream& s, float level) {
    s.level = level;
    s.handle = out_ && !fast_ && !s.track.empty() ? out_->music(s.track, level * target(s.track), true) : 0;
}

void Soundtrack::close(Stream& s) {
    if (out_ && s.handle) out_->stop(s.handle);
    s = Stream();
}

// cMSS::playMusic ohne Schnitt (0x694510): dasselbe Stück bleibt, sonst steigt das neue von 0, während das alte fällt.
// Wer gerade ausblendet, kommt zurück, ohne neu zu beginnen (0x69C8A6).
void Soundtrack::crossfade(const std::string& track) {
    if (track.empty() || track == now_.track) return;
    held_ = false;  // jede Blende gibt den Wechsel wieder frei (0x69C66C)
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

// playMusic mit Schnitt (Kampfmusik): was läuft, verstummt sofort, das neue steht gleich auf seinem Regler.
void Soundtrack::cut(const std::string& track) {
    close(before_);
    close(now_);
    now_.track = track;
    open(now_, 1.0f);
    held_ = true;
    log_line("Musik: %s hart (Gebiet %u)", track.c_str(), area_);
}

bool Soundtrack::night() const {
    return day_ == game::DayPhase::Dusk || day_ == game::DayPhase::Night;
}

bool Soundtrack::to_area_music() {
    const std::string music = track_of(area_);
    if (music.empty()) return false;  // Sektor 47,63 trägt 0xFFFFFFFF: kein Stück, der Wechsel wartet
    crossfade(music);
    return true;
}

bool Soundtrack::to_ambient() {
    const std::string loop = track_of(ambient_loop(area_, nature_, night()));
    if (loop.empty()) return false;  // der Ort hat keine: was läuft, läuft weiter
    crossfade(loop);
    return true;
}

// Friedhof und Außenarena: die Schleife des Gebiets über der Atmosphäre, auf eigenem Strom, ein- und ausgeblendet.
void Soundtrack::place_spot() {
    const std::string track = track_of(spot_loop(area_));
    if (area_holds_ambient(area_)) {
        if (!ambient_) timer_ = kPeaceTurnNow;
        ambient_ = true;
    }
    if (track.empty()) {
        if (spot_.track.empty()) return;
        spot_leaving_ = true;
        ambient_ = true;  // 0x6824BD: solange der eigene Strom noch klingt, gilt die Atmosphäre
        return;
    }
    spot_leaving_ = false;
    if (spot_.track == track) return;  // das Original öffnet sie je Sektor neu; hier läuft sie weiter
    close(spot_);
    spot_.track = track;
    open(spot_, 0.0f);
    log_line("Musik: %s darüber", track.c_str());
}

// 0x69BF10 bis 0x69C148: Schritt wie bei der Blende des Friedensstroms.
void Soundtrack::fade_spot(float step) {
    if (spot_.track.empty()) return;
    spot_.level = spot_leaving_ ? spot_.level - step : (std::min)(1.0f, spot_.level + step);
    if (spot_.level <= 0 && spot_leaving_)
        close(spot_);
    else
        refresh(spot_);
}

void Soundtrack::update(double dt, const SectorKey* sector, const MusicScene& scene) {
    if (!in_game_) return;
    if (control_ > 0) control_ = (std::max)(0.0, control_ - dt);
    // Ereignis (3, Tageszeit): Abend und Nacht verlangen die Atmosphäre (0x682580, 0x682599).
    const game::DayPhase day = game::day_phase(scene.day_minute % game::kMinutesPerDay);
    if (day != day_) {
        day_ = day;
        if (night() && !ambient_) timer_ = kPeaceTurnNow;
    }
    // Das Weltbild meldet den Sektor nur, wenn er wechselt (0x62AC15), und nur mit Musik (0x62691D): ohne bleibt der
    // letzte Stand. Was in diesem Augenblick nicht geht (Blende, Jingle), wird nicht nachgeholt.
    const int at = sector ? sector->y * kSectorGrid + sector->x : -1;
    if (at != sector_) {
        sector_ = at;
        if (sector && sector->music) {
            area_ = sector->music;
            nature_ = sector->nature;
            if (!fight_) place_spot();       // unter Kampfmusik merkt sich der Tonmanager nur den Ort (0x6822A2)
            if (!fight_ && control_ <= 0) {  // 0x6824A2 bis 0x68252B
                if (ambient_)
                    to_ambient();
                else if (!fading() && !(out_ && jingle_ && out_->playing(jingle_)))
                    to_area_music();
            }
        }
    }
    weigh(dt, scene.foes);
    if (ending_ && !fading()) ending_ = false;  // 0x69BCE0
    // Wechsel zwischen Atmosphäre und Gebietsmusik (0x69BCF6 bis 0x69BDF4). Am Abend und in der Nacht steht die Uhr.
    if (!night()) timer_ += dt;
    if (area_ && !held_ && spot_.track.empty() && !area_holds_ambient(area_)) {
        if (timer_ > kPeaceTurnSeconds && fading()) timer_ -= kPeaceTurnInFade;
        if (timer_ > kPeaceTurnSeconds && control_ <= 0) {
            // 0x69BDBE: only the timed turn substitutes ambience for silent music.
            if (ambient_ && levels_.music >= 0.001f ? to_area_music() : to_ambient()) {
                ambient_ = !ambient_;
                timer_ = 0;
            }
        }
    }
    // Blende, linear über 7 s (0x69C4BB bis 0x69C974).
    const float step = float(dt / kCrossfadeSeconds);
    fade_spot(step);
    if (!now_.track.empty()) {
        now_.level = (std::min)(1.0f, now_.level + step);
        refresh(now_);
    }
    if (!before_.track.empty()) {
        // Fade in fractions of the target so a zero slider cannot freeze the outgoing stream (0x69C624).
        before_.level -= step;
        if (before_.level <= 0 || (target(before_.track) == 0 && target(now_.track) == 0))
            close(before_);
        else
            refresh(before_);
    }
}

void Soundtrack::refresh(const Stream& stream) {
    if (out_ && stream.handle) out_->set_volume(stream.handle, stream.level * target(stream.track));
}

void Soundtrack::set_levels(SoundLevels levels) {
    levels_ = levels;
    if (!out_) return;
    refresh(now_);
    refresh(before_);
    refresh(spot_);
    if (jingle_) out_->set_volume(jingle_, target(jingle_track_));
    if (!levels_.enabled) stop_samples();
    for (const Sample& s : sounds_) out_->set_volume(s.handle, s.volume * gain(s.channel));
}

void Soundtrack::play_music(const std::string& track) {
    in_game_ = false;
    close(before_);
    close(now_);
    close(spot_);
    now_.track = track;
    open(now_, 1.0f);
}

void Soundtrack::request(const game::MusicRequest& m) {
    if (m.control >= 0) {  // SetScriptSoundControle (0x6791C0)
        log_line("Skript: Tonsteuerung %d", m.control);
        if (m.control && area_ != kMusicArenaIndoor) end_fight();  // 0x679229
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
    once(track, true, true);
}

float Soundtrack::gain(Channel channel) const {
    return channel == Channel::Voice ? levels_.voice : levels_.effects;
}

SoundHandle Soundtrack::sample(uint32_t id, float volume, float pan, Channel channel) {
    if (!out_ || fast_ || !levels_.enabled) return 0;
    sounds_.erase(
        std::remove_if(sounds_.begin(), sounds_.end(), [this](const Sample& s) { return !playing(s.handle); }),
        sounds_.end());
    const SoundHandle h = out_->sound(id, volume * gain(channel), pan);
    if (h) sounds_.push_back({h, volume, channel});
    return h;
}

SoundHandle Soundtrack::sound(uint32_t id, float volume, float pan) {
    return sample(id, volume, pan, Channel::Effect);
}

SoundHandle Soundtrack::voice(uint32_t id, float volume, float pan) {
    return sample(id, volume, pan, Channel::Voice);
}

SoundHandle Soundtrack::loop_sound(SoundHandle current, uint32_t id, float volume) {
    if (!out_) return 0;
    if (volume <= 0.0f || fast_) {
        stop(current);
        return 0;
    }
    if (current && out_->playing(current)) {
        for (Sample& s : sounds_)
            if (s.handle == current) s.volume = volume;
        out_->set_volume(current, volume * levels_.effects);
        return current;
    }
    return sound(id, volume);
}

void Soundtrack::stop(SoundHandle h) {
    if (out_ && h) out_->stop(h);
}

void Soundtrack::stop_samples() {
    for (const Sample& s : sounds_) stop(s.handle);
    sounds_.clear();
}

void Soundtrack::silence() {
    stop_samples();
    stop(jingle_);
    jingle_ = 0;
    close(before_);
    stop(now_.handle);
    now_.handle = 0;
    stop(spot_.handle);
    spot_.handle = 0;
}

// Nach Film oder Zeitraffer: dieselben Stücke wieder.
void Soundtrack::resume() {
    if (!now_.track.empty() && !now_.handle) open(now_, now_.level);
    if (!spot_.track.empty() && !spot_.handle) open(spot_, spot_.level);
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
    day_ = game::DayPhase::Day;
    fight_ = held_ = ending_ = watch_ = spot_leaving_ = false;
    calm_ = true;
    watch_timer_ = danger_ = normal_ = hard_ = hold_off_ = quiet_ = weigh_ = 0;
}

void Soundtrack::follow(const FlowRequest& r) {
    switch (r.kind) {
        case FlowRequest::Kind::StartLoading: {
            // Was aus dem alten Spiel klingt, verstummt; die Menümusik klingt über dem Ladebildschirm weiter.
            const bool from_game = in_game_;
            stop_samples();
            stop(jingle_);
            jingle_ = 0;
            if (from_game) {
                close(before_);
                close(now_);
                close(spot_);
            }
            reset();
            break;
        }
        case FlowRequest::Kind::EnterGame:
            log_line("Sprung: Spiel");
            if (!in_game_) {  // neues Spiel oder geladen: der Strom beginnt leer, das erste Bild blendet ein
                silence();
                now_ = spot_ = Stream();
                in_game_ = true;
            } else {
                resume();  // nach einem Film im Spiel: eine angefangene Blende geht weiter
            }
            break;
        case FlowRequest::Kind::PlayMovies:  // der Film bringt seinen Ton mit
            silence();
            if (!in_game_) now_ = spot_ = Stream();
            break;
        case FlowRequest::Kind::LeaveGame:  // die Menümusik fordert danach das Menü an
        case FlowRequest::Kind::Quit:
            silence();
            now_ = spot_ = Stream();
            reset();
            break;
    }
}

void Soundtrack::set_fast(bool fast) {
    if (fast == fast_) return;
    fast_ = fast;
    if (fast_) {
        silence();
    } else {
        if (!now_.track.empty()) open(now_, 1.0f);
        if (!spot_.track.empty()) open(spot_, spot_.level);
    }
}

}  // namespace sacred::flow
