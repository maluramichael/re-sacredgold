#pragma once
// Der Ton der Sitzung an einer Stelle (re-playbook HANDBUCH.md Abschnitt 28, docs/architecture.md "Time and jumps").
// Alles, was klingt, geht hier durch: Dauermusik, Jingles, Stimmen, Geräusche. Der Mischer läuft nach der Uhr der
// Tonkarte und weiß nichts von Szenen; darum folgt diese Klasse den Aufträgen von SessionFlow (flow.h): jeder
// Szenenwechsel, jedes Laden und Überspringen kommt dort vorbei. Im Zeitraffer ist alles stumm, danach läuft wieder
// die Musik der Szene. Filme spielt DirectShow mit eigener Uhr und gehört nicht dazu (video/movie_screen.h).
//
// Im Spiel führt sie den Friedensstrom des Originals (docs/module-audio.md "Gebietsmusik"): Atmosphäre und Gebietsmusik
// wechseln sich ab, übergeblendet; ein neues Spiel und jedes Laden beginnen mit der Atmosphäre. Der Zustand läuft auch
// ohne Gerät (-mute) und im Zeitraffer weiter, mit dem dt der Logik.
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
struct SectorKey;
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
    // Regler 0..1. Atmosphären (ATMO...) hängen am Regler der Geräusche, alles andere an dem der Musik (0x69C572).
    void set_music_volume(float volume);
    void set_effects_volume(float volume);

    // Musik der Menüs: sofort in voller Lautstärke, in Schleife.
    void play_music(const std::string& track);
    // Wunsch eines Skripts: PlayMusic blendet auf das Stück, PlayJingle spielt einmal darüber,
    // SetScriptSoundControle hält die Gebietsmusik an bzw. gibt den Strom zurück.
    void request(const game::MusicRequest& m);
    // Ein Spielbild: Sektor des Helden (nullptr: keiner) und die Zeit der Logik.
    void update(double dt, const SectorKey* sector);
    // Stimme oder Geräusch, einmal. 0, wenn nichts klingt.
    SoundHandle sound(uint32_t id, float volume, float pan = 0.0f);
    void stop(SoundHandle h);

    // Der eine Anschluss an den Ablauf.
    void follow(const FlowRequest& r);
    // Zeitraffer: stumm, danach wieder die Musik der Szene.
    void set_fast(bool fast);

    // Das Stück, auf das der Strom steht, auch wenn er gerade stumm ist.
    const std::string& music() const { return now_.track; }
    bool ambient_phase() const { return ambient_; }

private:
    struct Stream {
        std::string track;
        SoundHandle handle = 0;
        float level = 0;
    };
    float target(const std::string& track) const;
    bool fading() const;
    void open(Stream& s, float level);
    void close(Stream& s);
    void crossfade(const std::string& track);
    bool to_area_music();
    bool to_ambient();
    void apply_volumes();
    void silence();
    void reset();
    SoundHandle keep(SoundHandle h);

    SoundOutput* out_ = nullptr;
    Stream now_, before_;  // laufendes Stück und das, das gerade ausblendet
    SoundHandle jingle_ = 0;
    std::vector<SoundHandle> sounds_;  // Stimmen und Geräusche
    float music_volume_ = 0.8f, effects_volume_ = 0.5f;
    bool fast_ = false;
    // Friedensstrom, nur im Spiel.
    bool in_game_ = false;
    bool ambient_ = true;     // Phase: Atmosphäre oder Gebietsmusik
    double timer_ = 0;        // 0xB7B8
    double control_ = 0;      // Rest der Skriptsteuerung in Sekunden, 0: keine
    int sector_ = -1;         // zuletzt gemeldeter Sektor (y * 100 + x), -1: noch keiner
    uint32_t area_ = 0;       // Musik und Natur des letzten Sektors mit Musik
    uint8_t nature_ = 0;
};

}  // namespace sacred::flow
