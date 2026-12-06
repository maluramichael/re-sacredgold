#pragma once
// Der Ton der Sitzung an einer Stelle (re-playbook HANDBUCH.md Abschnitt 28, docs/architecture.md "Time and jumps").
// Alles, was klingt, geht hier durch: Dauermusik, Jingles, Stimmen, Geräusche. Der Mischer läuft nach der Uhr der
// Tonkarte und weiß nichts von Szenen; darum folgt diese Klasse den Aufträgen von SessionFlow (flow.h): jeder
// Szenenwechsel, jedes Laden und Überspringen kommt dort vorbei. Im Zeitraffer ist alles stumm, danach läuft wieder
// die Musik des Stands. Filme spielt DirectShow mit eigener Uhr und gehört nicht dazu (video/movie_screen.h).
// tests/test_timeline.cpp prüft sie mit einem Ton-Doppel.
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "audio/mixer.h"
#include "flow/flow.h"
#include "game/script_host.h"

namespace sacred {
class AudioDevice;
class SoundBank;
}  // namespace sacred

namespace sacred::flow {

// Wohin der Ton geht: das Gerät mit der Tonbank (device_output) oder im Test ein Doppel.
class SoundOutput {
public:
    virtual ~SoundOutput() = default;
    virtual SoundHandle music(const std::string& track, float volume, bool loop) = 0;  // 0: nicht gefunden
    virtual SoundHandle sound(uint32_t id, float volume, float pan) = 0;
    virtual void stop(SoundHandle h) = 0;
    virtual void set_volume(SoundHandle h, float volume) = 0;
    virtual bool playing(SoundHandle h) = 0;
};

std::unique_ptr<SoundOutput> device_output(AudioDevice& device, SoundBank& bank);

// Dateiname unter mp3/ zu einem Musikwunsch der Skripte (Name über die Musiktabelle, sonst Kennung); leer: keine.
std::string music_track(const game::MusicRequest& m);

class Soundtrack {
public:
    // nullptr (ohne Ton, -mute): es klingt nichts, alle Aufrufe bleiben erlaubt.
    void set_output(SoundOutput* out) { out_ = out; }
    void set_music_volume(float volume);

    // Dauermusik in Schleife; beginnt immer von vorn.
    void play_music(const std::string& track);
    // Musikwunsch eines Skripts: Jingle einmal über der Musik, sonst Dauermusik.
    void request(const game::MusicRequest& m);
    // Stimme oder Geräusch, einmal. 0, wenn nichts klingt.
    SoundHandle sound(uint32_t id, float volume, float pan = 0.0f);
    void stop(SoundHandle h);

    // Der Sprung: was aus der alten Szene klingt, verstummt.
    void jump();                          // die Musik klingt weiter (Ladebildschirm)
    void jump(const std::string& music);  // dazu die Musik der neuen Szene, leer: Stille
    // Der eine Anschluss an den Ablauf; scene_music: Musik des Spielstands bzw. der Sitzung (nur bei EnterGame).
    void follow(const FlowRequest& r, const std::string& scene_music);
    // Zeitraffer: stumm, danach wieder die Musik der Szene.
    void set_fast(bool fast);

    const std::string& music() const { return track_; }

private:
    void stop_music();
    void start_music();
    void stop_sounds();
    SoundHandle keep(SoundHandle h);

    SoundOutput* out_ = nullptr;
    std::string track_;  // Dauermusik der Szene, auch wenn sie gerade stumm ist
    SoundHandle music_ = 0;
    std::vector<SoundHandle> sounds_;  // Jingles, Stimmen, Geräusche
    float volume_ = 0.8f;
    bool fast_ = false;
};

}  // namespace sacred::flow
