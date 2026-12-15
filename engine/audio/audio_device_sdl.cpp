// Ausgabe des Tongeräts über SDL2 (macOS; audio_device.h): ein dünner Adapter auf re::sdl::AudioOutput aus anvil
// (anvil::sdl). Das Gerät dort zieht 16-Bit-Stereo aus dem Mischer des Spiels (mixer_.render); ohne Gerät oder im
// Hintergrundmodus (SACRED_BACKGROUND) mischt ein Faden im Takt der Uhr in einen Wegwerfpuffer, damit Töne trotzdem
// enden und playing() dasselbe meldet wie mit Ausgabe. Gegenstück für Windows: audio_device_dsound.cpp.
#include "audio/audio_device.h"
#include "core/log.h"
#include "platform/args.h"
#include "re/sdl/audio_output.h"

namespace sacred {

AudioDevice::AudioDevice(HWND, uint32_t rate, bool silent, bool pumped) : mixer_(rate) {
    if (pumped) {
        log_line("Ton: ohne Gerät, im Takt der Aufnahme");
        return;
    }
    // "still" (Tests) ist für anvil derselbe Fall wie der Hintergrundmodus: kein Gerät, der Faden mischt im Takt der
    // Uhr weiter. Die Umgebungsvariable gilt nur für diese eine Abfrage in AudioOutput.
    if (silent) {
        log_line("Ton: ohne Gerät (still)");
        set_process_env("SACRED_AUDIO_SILENT", "1");
    }
    out_.reset(new re::sdl::AudioOutput(
        mixer_.rate(), [this](int16_t* stereo_frames, size_t frames) { mixer_.render(stereo_frames, frames); },
        silent ? "SACRED_AUDIO_SILENT" : "SACRED_BACKGROUND"));
    output_ = out_->has_output();
    log_line(
        output_ ? "Ton: SDL2 %u Hz 16 Bit Stereo" : "Ton: ohne Gerät (still, kein Ausgabegerät oder Hintergrundmodus)",
        mixer_.rate());
}

AudioDevice::~AudioDevice() {
    const uint64_t frames = frames_written();
    out_.reset();  // wartet, bis der Mischer nicht mehr gerufen wird
    mixer_.stop_all();
    log_line("Ton: %.1f s ausgegeben, %u Aussetzer", double(frames) / mixer_.rate(), unsigned(underruns_));
}

uint64_t AudioDevice::frames_written() const {
    return out_ ? out_->frames_written() : 0;
}

}  // namespace sacred
