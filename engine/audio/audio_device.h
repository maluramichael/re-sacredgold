#pragma once
// Tonausgabe über DirectSound 8 (dsound.dll, auf XP SP3 immer vorhanden), ohne Miles (mss32.dll bleibt
// unbenutzt). Ein Ringpuffer von 500 ms, den ein eigener Faden alle 10 ms rund 100 ms vor dem
// Abspielzeiger aus dem Mischer füllt. Bauweise wie re-gruntz engine/audio/audio_device.
//
// Ohne Soundkarte (oder wenn DirectSound fehlschlägt) bricht nichts ab: das Gerät läuft still weiter, der
// Faden mischt dann in einen Wegwerfpuffer im Takt der Uhr, damit Töne trotzdem enden und playing()
// dasselbe meldet wie mit Ausgabe.
//
// macOS: ein Adapter auf re::sdl::AudioOutput aus anvil (audio_device_sdl.cpp), der Rückruf zieht 16-Bit-Stereo aus dem
// Mischer. Umsetzung je Plattform: audio_device_dsound.cpp (Windows), audio_device_sdl.cpp.
#include <atomic>
#include <cstdint>
#include <memory>

#include "audio/mixer.h"
#include "platform/os.h"

#ifdef _WIN32
#include "re/com_ptr.h"

struct IDirectSound8;
struct IDirectSoundBuffer;
#else
namespace re::sdl {
class AudioOutput;
}
#endif

namespace sacred {

class AudioDevice {
public:
    // window: Fenster für SetCooperativeLevel (nullptr: Desktop). Der Puffer spielt mit DSBCAPS_GLOBALFOCUS
    // auch ohne Fokus. silent = true öffnet gar kein Gerät (Tests). Wirft nie wegen fehlender Hardware.
    // pumped = true: weder Gerät noch Faden, wer aufruft, holt den Ton selbst aus mixer() (Videoaufnahme).
    explicit AudioDevice(HWND window, uint32_t rate = Mixer::kDefaultRate, bool silent = false, bool pumped = false);
    ~AudioDevice();
    AudioDevice(const AudioDevice&) = delete;
    AudioDevice& operator=(const AudioDevice&) = delete;

    // false: keine Ausgabe (still), alles andere funktioniert weiter.
    bool has_output() const { return output_; }
    Mixer& mixer() { return mixer_; }

    SoundHandle play(std::shared_ptr<const SoundClip> clip, float volume = 1.0f, bool loop = false, float pan = 0.0f) {
        return mixer_.play(std::move(clip), volume, loop, pan);
    }
    SoundHandle play_stream(std::shared_ptr<PcmStream> s, float volume = 1.0f, bool loop = false, float pan = 0.0f) {
        return mixer_.play_stream(std::move(s), volume, loop, pan);
    }

    uint64_t frames_written() const;
    uint32_t underruns() const { return underruns_; }

private:
    Mixer mixer_;
#ifdef _WIN32
    void open_direct_sound(HWND window);
    void start_thread();
    static unsigned __stdcall thread_main(void* self);
    void run();
    void service();
    void service_silent();
    void fill(uint32_t offset, uint32_t bytes);

    re::ComPtr<IDirectSound8> ds_;
    re::ComPtr<IDirectSoundBuffer> primary_;
    re::ComPtr<IDirectSoundBuffer> buffer_;
    uint32_t buffer_bytes_ = 0;
    uint32_t ahead_bytes_ = 0;
    uint32_t write_pos_ = 0;

    HANDLE stop_event_ = nullptr;
    HANDLE thread_ = nullptr;
    LARGE_INTEGER silent_start_ = {}, qpc_freq_ = {};
    uint64_t silent_frames_ = 0;
    std::atomic<uint64_t> frames_written_{0};
#else
    std::unique_ptr<re::sdl::AudioOutput> out_;
#endif
    std::atomic<bool> output_{false};
    std::atomic<uint32_t> underruns_{0};
};

}  // namespace sacred
