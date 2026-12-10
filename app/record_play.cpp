#include "record_play.h"

#include <stdexcept>

#include "audio/mixer.h"
#include "core/image.h"
#include "core/log.h"

namespace sacred {
namespace {

// Ohne Rest, sonst liefen Bild und Ton auseinander.
static_assert(Mixer::kDefaultRate % Recorder::kFps == 0, "Tonblock je Bild nicht ganzzahlig");
constexpr size_t kAudioPerFrame = Mixer::kDefaultRate / Recorder::kFps;

// ffmpeg ohne Konsolenfenster starten; input != nullptr: dessen Leseende wird die Standardeingabe.
HANDLE run_ffmpeg(const std::string& args, HANDLE input) {
    std::string cmd = "ffmpeg -y -hide_banner -loglevel error " + args;
    STARTUPINFOA si = {};
    si.cb = sizeof(si);
    if (input) {
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdInput = input;
    }
    PROCESS_INFORMATION pi = {};
    if (!CreateProcessA(nullptr, &cmd[0], nullptr, nullptr, input != nullptr,
                        CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, nullptr, nullptr, &si, &pi))
        throw std::runtime_error("Aufnahme: ffmpeg lässt sich nicht starten (liegt es im PATH?)");
    CloseHandle(pi.hThread);
    return pi.hProcess;
}

bool wait_ok(HANDLE process) {
    DWORD code = 1;
    WaitForSingleObject(process, INFINITE);
    GetExitCodeProcess(process, &code);
    CloseHandle(process);
    return code == 0;
}

std::string quoted(const std::string& path) {
    return "\"" + path + "\"";
}

}  // namespace

Recorder::~Recorder() {
    close_video();
}

void Recorder::start(int width, int height) {
    SetThreadExecutionState(ES_CONTINUOUS | ES_SYSTEM_REQUIRED | ES_DISPLAY_REQUIRED);  // Bildschirm bleibt an
    width_ = width;
    height_ = height;
    SECURITY_ATTRIBUTES sa = {sizeof(sa), nullptr, TRUE};
    HANDLE read = nullptr;
    if (!CreatePipe(&read, &pipe_, &sa, 1 << 22)) throw std::runtime_error("Aufnahme: keine Pipe");
    SetHandleInformation(pipe_, HANDLE_FLAG_INHERIT, 0);  // sonst sieht ffmpeg nie das Ende
    pcm_.open(path_ + ".pcm", std::ios::binary);
    if (!pcm_) throw std::runtime_error("Aufnahme: Datei nicht anlegbar: " + path_ + ".pcm");
    process_ = run_ffmpeg("-f rawvideo -pix_fmt bgra -s " + std::to_string(width) + "x" + std::to_string(height) +
                              " -r " + std::to_string(kFps) +
                              " -i - -vf scale=1920:1080:force_original_aspect_ratio=decrease,"
                              "pad=1920:1080:(ow-iw)/2:(oh-ih)/2 -c:v libx264 -preset veryfast -crf 18 "
                              "-pix_fmt yuv420p " +
                              quoted(path_ + ".video.mp4"),
                          read);
    CloseHandle(read);
    log_line("Aufnahme: %dx%d, %d Bilder/s nach %s", width, height, kFps, path_.c_str());
}

void Recorder::frame(const Image& image, Mixer* mixer) {
    if (image.empty()) return;
    if (!process_) start(image.width, image.height);
    if (image.width != width_ || image.height != height_) return;
    const char* p = reinterpret_cast<const char*>(image.pixels.data());
    size_t left = image.pixels.size() * sizeof(uint32_t);
    while (left) {
        DWORD n = 0;
        if (!WriteFile(pipe_, p, DWORD(left), &n, nullptr)) throw std::runtime_error("Aufnahme: ffmpeg abgebrochen");
        p += n;
        left -= n;
    }
    audio_.assign(kAudioPerFrame * 2, 0);
    if (mixer) mixer->render(audio_.data(), kAudioPerFrame);
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): PCM als Bytes in die Datei.
    pcm_.write(reinterpret_cast<const char*>(audio_.data()),
               std::streamsize(audio_.size()) * std::streamsize(sizeof(int16_t)));
    ++frames_;
}

void Recorder::close_video() {
    if (pipe_) CloseHandle(pipe_);
    pipe_ = nullptr;
}

bool Recorder::finish() {
    if (!process_) return false;
    close_video();
    const bool video = wait_ok(process_);
    process_ = nullptr;
    pcm_.close();
    if (!video) return false;
    const bool ok = wait_ok(run_ffmpeg("-i " + quoted(path_ + ".video.mp4") + " -f s16le -ar " +
                                           std::to_string(Mixer::kDefaultRate) + " -ac 2 -i " + quoted(path_ + ".pcm") +
                                           " -c:v copy -c:a aac -b:a 192k -movflags +faststart " + quoted(path_),
                                       nullptr));
    if (ok) {
        DeleteFileA((path_ + ".video.mp4").c_str());
        DeleteFileA((path_ + ".pcm").c_str());
        log_line("Aufnahme: fertig, %llu Bilder, %.1f s", static_cast<unsigned long long>(frames_),
                 double(frames_) / kFps);
    }
    return ok;
}

}  // namespace sacred
