#pragma once
// Software-Mischer: gleichzeitige Töne (Geräusche, Stimmen, Schleifen) und gestreamte Musik, jeder mit
// eigener Lautstärke, Panorama und Abtastrate, gemischt zu 16 Bit Stereo in der Ausgaberate. Kennt kein
// DirectSound: Tests mischen ohne Gerät in einen Puffer, AudioDevice (audio_device.h) pumpt denselben
// Mischer in den DirectSound-Puffer. Alle öffentlichen Aufrufe sind fadensicher.
//
// Eigener Entwurf, Bauweise wie re-gruntz engine/audio/mixer. Das Original mischt über Miles (mss32.dll,
// 28 Kanäle, 44.100 Hz 16 Bit Stereo, OpenSacred docs/re/sound.md "From the manager's level to the sound
// card"); das wird nicht nachgebaut. Die Lautstärkekurve von Miles steht als miles_gains bereit, damit die
// Spiellogik dieselben Pegel erreichen kann.
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "audio/lock.h"
#include "audio/wave.h"

namespace sacred {

class PcmStream;

// Kennung eines laufenden Tons. 0 heißt "kein Ton". Kennungen werden nicht wiederverwendet.
using SoundHandle = uint32_t;

struct ChannelGains {
    float left = 0, right = 0;
};

// Pegel je Kanal wie Miles 6.6 (AIL_set_sample_volume_pan): links = v^(5/3) * (1 - pan)^0.3,
// rechts = v^(5/3) * pan^0.3, v und pan von 0 bis 1 (pan 0.5 = Mitte, dort je 0.8122 bei v = 1).
// Herkunft: OpenSacred docs/re/sound.md "From the manager's level to the sound card", "Miles' law".
ChannelGains miles_gains(float volume, float pan01);

class Mixer {
public:
    // 44.100 Hz: Abtastrate fast aller Töne (alle MP3, 1.807 von 1.825 PCM, 1.365 von 1.369 ADPCM, belegt)
    // und der Miles-Treiber des Originals (OpenSacred docs/re/sound.md, "seen" 44.100 Hz 16 Bit Stereo).
    static constexpr uint32_t kDefaultRate = 44100;
    // Höchstzahl gleichzeitiger Töne (Miles im Original: 28 Kanäle); wird sie erreicht, weicht der älteste
    // Ton ohne Schleife.
    static constexpr size_t kMaxVoices = 32;

    explicit Mixer(uint32_t rate = kDefaultRate);
    Mixer(const Mixer&) = delete;
    Mixer& operator=(const Mixer&) = delete;

    uint32_t rate() const { return rate_; }

    // volume 0..1 (darüber verstärkt, das Ergebnis wird begrenzt), pan -1 links .. 0 Mitte .. 1 rechts
    // (lineare Balance: Mitte spielt beide Seiten voll). Für Miles-Pegel set_gains benutzen.
    SoundHandle play(std::shared_ptr<const SoundClip> clip, float volume = 1.0f, bool loop = false, float pan = 0.0f);
    // Gestreamte Quelle (Musik). loop = true spult am Ende zurück (nahtlos).
    SoundHandle play_stream(std::shared_ptr<PcmStream> stream, float volume = 1.0f, bool loop = false,
                            float pan = 0.0f);
    void stop(SoundHandle h);
    void stop_all();
    void set_volume(SoundHandle h, float volume);
    void set_pan(SoundHandle h, float pan);
    // Pegel je Kanal direkt (z. B. aus miles_gains), ersetzt Lautstärke und Panorama.
    void set_gains(SoundHandle h, ChannelGains g);
    bool playing(SoundHandle h);
    size_t voice_count();
    void set_master_volume(float v);

    // Mischt frames Zeitpunkte 16 Bit Stereo (verschränkt L R) nach out und rückt alle Töne vor.
    void render(int16_t* out, size_t frames);
    // Zahl der Ausgabewerte, die bisher auf den 16-Bit-Bereich begrenzt werden mussten.
    uint64_t clipped();
    // Spitzenpegel (0..32767) links/rechts seit dem letzten Aufruf, für Pegelanzeigen; setzt zurück.
    void take_peaks(int& left, int& right);

private:
    struct Voice {
        SoundHandle handle = 0;
        std::shared_ptr<const SoundClip> clip;
        std::shared_ptr<PcmStream> stream;
        std::vector<int16_t> buf;  // nur Strom: dekodierte Zeitpunkte ab buf-Anfang
        bool stream_end = false;
        uint16_t channels = 0;
        uint32_t src_rate = 0;
        uint64_t pos = 0;   // Leseposition in Eingabe-Zeitpunkten, Festkomma 32.32 (Strom: ab buf-Anfang)
        uint64_t step = 0;  // Vorschub je Ausgabe-Zeitpunkt, Festkomma 32.32
        float volume = 1, pan = 0;
        float gl = 1, gr = 1;
        bool loop = false;
    };
    SoundHandle add(Voice v);
    Voice* find(SoundHandle h);
    bool mix_voice(Voice& v, size_t frames);
    bool mix_clip(Voice& v, size_t frames);
    bool mix_stream(Voice& v, size_t frames);
    // Strom: sorgt dafür, dass buf Zeitpunkt a und a+1 enthält; false, wenn a hinter dem Ende liegt.
    bool stream_ensure(Voice& v, size_t a);
    static void balance(Voice& v, float volume, float pan);

    uint32_t rate_;
    float master_ = 1.0f;
    SoundHandle next_handle_ = 1;
    CriticalSection lock_;
    std::vector<Voice> voices_;
    std::vector<float> mix_;
    uint64_t clipped_ = 0;
    int peak_l_ = 0, peak_r_ = 0;
};

}  // namespace sacred
