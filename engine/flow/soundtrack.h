#pragma once
// Der Ton der Sitzung an einer Stelle (re-playbook HANDBUCH.md Abschnitt 28, docs/architecture.md "Time and jumps").
// Alles, was klingt, geht hier durch: Dauermusik, Jingles, Stimmen, Geräusche. Der Mischer läuft nach der Uhr der
// Tonkarte und weiß nichts von Szenen; darum folgt diese Klasse den Aufträgen von SessionFlow (flow.h): jeder
// Szenenwechsel, jedes Laden und Überspringen kommt dort vorbei. Im Zeitraffer ist alles stumm, danach läuft wieder
// die Musik der Szene. Filme spielt DirectShow mit eigener Uhr und gehört nicht dazu (video/movie_screen.h).
//
// Im Spiel führt sie die Musik des Originals (docs/module-audio.md "Gebietsmusik"): Atmosphäre und Gebietsmusik
// wechseln sich ab, übergeblendet, nachts bleibt es bei der Atmosphäre; Friedhof und Außenarena legen ihre Schleife
// darüber; im Kampf kommen Jingles und Kampfmusik (fight_music.cpp), beim Tod MUSIC_DEATH. Ein neues Spiel und jedes
// Laden beginnen mit der Atmosphäre. Der Zustand läuft auch ohne Gerät (-mute) und im Zeitraffer weiter, mit dem dt
// der Logik. tests/test_timeline.cpp prüft sie mit einem Ton-Doppel.
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "audio/mixer.h"
#include "flow/fight_music.h"
#include "flow/flow.h"
#include "game/script_host.h"
#include "rules/random.h"

namespace sacred {
class AudioDevice;
class SoundBank;
struct SectorKey;
namespace game {
struct CombatEvent;
}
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

struct SoundLevels {
    float music = 0.8f, effects = 0.5f, voice = 0.5f;
    bool enabled = true;
};

class Soundtrack {
public:
    // nullptr (ohne Ton, -mute): es klingt nichts, alle Aufrufe bleiben erlaubt.
    void set_output(SoundOutput* out) { out_ = out; }
    void set_levels(SoundLevels levels);
    // -showcase-nomusic: every streamed piece but the atmospheres (ATMO...) stays at volume 0. The streams still run,
    // so the order of the pieces is the same as with music.
    void mute_music() { music_muted_ = true; }

    // Musik der Menüs: sofort in voller Lautstärke, in Schleife.
    void play_music(const std::string& track);
    // Wunsch eines Skripts: PlayMusic blendet auf das Stück, PlayJingle spielt einmal darüber,
    // SetScriptSoundControle hält die Gebietsmusik an bzw. gibt den Strom zurück.
    void request(const game::MusicRequest& m);
    // Ein Spielbild: Sektor des Helden (nullptr: keiner), die Zeit der Logik, Tageszeit und Kampflage.
    void update(double dt, const SectorKey* sector, const MusicScene& scene = MusicScene());
    // Was der Kampf in diesem Bild getan hat: ein Treffer nimmt die Ruhe, der Tod des Helden bringt MUSIC_DEATH.
    void combat(const std::vector<game::CombatEvent>& events);
    void strike() { calm_ = false; }
    void hero_death();
    SoundHandle sound(uint32_t id, float volume, float pan = 0.0f);
    SoundHandle voice(uint32_t id, float volume, float pan = 0.0f);
    // Ein Geräusch als Dauerton mit veränderlicher Lautstärke (der Regen, #3713): läuft es noch, wird nur die
    // Lautstärke gesetzt, sonst beginnt es von vorn; volume 0 hält es an. Gibt die Kennung für den nächsten Aufruf
    // zurück.
    SoundHandle loop_sound(SoundHandle current, uint32_t id, float volume);
    void stop(SoundHandle h);
    bool playing(SoundHandle h) const { return out_ && h && out_->playing(h); }

    // Der eine Anschluss an den Ablauf.
    void follow(const FlowRequest& r);
    // Zeitraffer: stumm, danach wieder die Musik der Szene.
    void set_fast(bool fast);

    // Das Stück, auf das der Strom steht, auch wenn er gerade stumm ist.
    const std::string& music() const { return now_.track; }
    bool ambient_phase() const { return ambient_; }
    bool fighting() const { return fight_; }

private:
    struct Stream {
        std::string track;
        SoundHandle handle = 0;
        float level = 0;  // Fade position, independent of slider gain.
    };
    float target(const std::string& track) const;
    bool fading() const;
    void open(Stream& s, float level);
    void close(Stream& s);
    void crossfade(const std::string& track);
    void cut(const std::string& track);
    bool to_area_music();
    bool to_ambient();
    bool night() const;
    void place_spot();
    void fade_spot(float step);
    void refresh(const Stream& stream);
    void silence();
    void resume();
    void reset();
    enum class Channel { Effect, Voice };
    struct Sample {
        SoundHandle handle;
        float volume;
        Channel channel;
    };
    float gain(Channel channel) const;
    SoundHandle sample(uint32_t id, float volume, float pan, Channel channel);
    void stop_samples();

    // fight_music.cpp
    bool once_playing();
    void once(const std::string& track, bool forced, bool passes_control);
    bool jingle_free();
    void jingle(uint32_t first, double& timer, double seconds);
    void make_way_for_danger(double again);
    void weigh(double dt, const FoeSurvey& foes);
    void weigh_numbers(const FoeSurvey& foes);
    void level_test(const FoeSurvey& foes);
    void start_fight(int kind);
    void end_fight();

    SoundOutput* out_ = nullptr;
    Stream now_, before_;  // laufendes Stück und das, das gerade ausblendet
    Stream spot_;          // Dauerschleife von Friedhof und Außenarena, +0x628
    bool spot_leaving_ = false;
    SoundHandle jingle_ = 0;  // Einmal-Strom +0x60C: Jingles und MUSIC_DEATH
    std::string jingle_track_;
    std::vector<Sample> sounds_;
    SoundLevels levels_;
    bool fast_ = false;
    bool music_muted_ = false;
    // Friedensstrom, nur im Spiel.
    bool in_game_ = false;
    bool ambient_ = true;  // Phase: Atmosphäre oder Gebietsmusik
    double timer_ = 0;     // +0xB7B8
    double control_ = 0;   // Rest der Skriptsteuerung in Sekunden, 0: keine
    int sector_ = -1;      // zuletzt gemeldeter Sektor (y * 100 + x), -1: noch keiner
    uint32_t area_ = 0;    // Musik und Natur des letzten Sektors mit Musik
    uint8_t nature_ = 0;
    game::DayPhase day_ = game::DayPhase::Day;  // +0xA34
    // Kampf (fight_music.cpp), Felder des Tonmanagers.
    bool fight_ = false;                         // Kampfmusik läuft, +0xAF4A
    bool held_ = false;                          // sie wurde hart eingesetzt: kein Wechsel (+0xAF28 = 0)
    bool ending_ = false;                        // Blende nach dem Kampf, +0x6A4
    bool calm_ = true;                           // seit dem letzten Verlassen des Kampfs kein Schlag, +0xAF24
    bool watch_ = false;                         // nach der Gefahr in der Musikphase, +0xAF80
    double watch_timer_ = 0;                     // +0xAF78
    double danger_ = 0, normal_ = 0, hard_ = 0;  // Sperren der Jingles, +0xAF58, +0xAF60, +0xAF68
    double hold_off_ = 0;                        // Sperre der Kampfmusik, +0xAF70
    double quiet_ = 0;                           // Zeit ohne beteiligte Gegner, +0xB7C0
    double weigh_ = 0;                           // Takt der Wägung, +0xD68
    rules::Random random_{1};                    // eigener Zufall, der Kampf behält seine Folge
};

}  // namespace sacred::flow
