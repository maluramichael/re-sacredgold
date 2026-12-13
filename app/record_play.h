#pragma once
// Videoaufnahme des Autopiloten (-showcase-record <datei.mp4>, docs/durchspielen.md) über re::VideoRecorder aus anvil:
// je Videobild das Bild und der Ton aus dem Mischer ohne Tongerät. Bild und Ton hängen so am selben Zähler,
// unabhängig davon, wie schnell der Rechner ist. Hier bleiben die Bildgröße (erstes Bild), der Mischer und dass der
// Bildschirm an bleibt. ffmpeg muss im PATH liegen.
#include <re/video_recorder.h>

#include <cstdint>
#include <string>
#include <vector>

namespace sacred {

class Mixer;
struct Image;

class Recorder {
public:
    static constexpr int kFps = 60;

    // tempo: Logikschritte je Videobild (ab 1.0). Der Ton läuft je Videobild weiter, also in normaler Tonhöhe.
    Recorder(std::string path, double tempo) : path_(std::move(path)), pacer_(tempo) {}

    // Je Logikschritt einmal: true, wenn dieser Schritt ein Videobild liefert.
    bool step() { return pacer_.step(); }
    // Ein Bild des Videos. Das erste legt die Größe fest und startet ffmpeg; leere Bilder zählen nicht. mixer darf
    // nullptr sein (ohne Ton). Wirft, wenn ffmpeg nicht startet oder die Pipe abbricht.
    void frame(const Image& image, Mixer* mixer);
    // Legt Bild und Ton nach path zusammen; false, wenn das nicht klappt.
    bool finish();

private:
    void start(int width, int height);

    std::string path_;
    re::VideoPacer pacer_;
    re::VideoRecorder video_;
    int width_ = 0, height_ = 0;
    std::vector<int16_t> audio_;
};

}  // namespace sacred
