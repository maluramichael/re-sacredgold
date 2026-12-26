#include "record_play.h"

#include "platform/os.h"

#include <stdexcept>

#include "audio/mixer.h"
#include "core/image.h"
#include "core/log.h"

namespace sacred {

void Recorder::start(int width, int height) {
#ifdef _WIN32
    SetThreadExecutionState(ES_CONTINUOUS | ES_SYSTEM_REQUIRED | ES_DISPLAY_REQUIRED);  // Bildschirm bleibt an
#endif
    width_ = width;
    height_ = height;
    re::VideoFormat format;
    format.width = width;
    format.height = height;
    format.fps = kFps;
    format.audio_rate = Mixer::kDefaultRate;
    format.preset = "veryfast";  // x264 slow cannot keep up with a run of millions of steps; same CRF, larger file
    if (!video_.open(path_, format)) throw std::runtime_error("Aufnahme: " + video_.error());
    log_line("Aufnahme: %dx%d, %d Bilder/s nach %s", width, height, kFps, path_.c_str());
}

void Recorder::frame(const Image& image, Mixer* mixer) {
    if (image.empty()) return;
    if (!width_) start(image.width, image.height);
    if (image.width != width_ || image.height != height_) return;
    const size_t pairs = video_.samples_due();
    audio_.assign(pairs * 2, 0);
    if (mixer) mixer->render(audio_.data(), pairs);
    if (!video_.frame(image.pixels.data(), image.pixels.size() * sizeof(uint32_t), audio_.data()))
        throw std::runtime_error("Aufnahme: " + video_.error());
}

bool Recorder::finish() {
    if (!width_) return false;
    if (!video_.finish()) {
        log_line("Aufnahme: %s", video_.error().c_str());
        return false;
    }
    log_line("Aufnahme: fertig, %lld Bilder, %.1f s", video_.frames(), double(video_.frames()) / kFps);
    return true;
}

}  // namespace sacred
