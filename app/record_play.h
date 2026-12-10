#pragma once
// Videoaufnahme des Autopiloten (-autopilot-record <datei.mp4>, docs/durchspielen.md): je Logikschritt von 1/60 s ein
// Bild (rohes BGRA per Pipe an ffmpeg) und dazu 735 Zeitpunkte aus dem Mischer in eine PCM-Datei, am Ende legt
// ffmpeg beides zusammen. Bild und Ton hängen so am selben Zähler, unabhängig davon, wie schnell der Rechner ist.
// Ausgabe 1920x1080; ein anderes Seitenverhältnis des Bildes bekommt Balken. ffmpeg muss im PATH liegen.
#include <windows.h>

#include <cstdint>
#include <fstream>
#include <string>
#include <vector>

namespace sacred {

class Mixer;
struct Image;

class Recorder {
public:
    static constexpr int kFps = 60;

    // tempo: Logikschritte je Videobild (ab 1.0). Der Ton läuft je Videobild weiter, also in normaler Tonhöhe.
    Recorder(std::string path, double tempo) : path_(std::move(path)), tempo_(tempo) {}
    ~Recorder();
    Recorder(const Recorder&) = delete;
    Recorder& operator=(const Recorder&) = delete;
    Recorder(Recorder&&) = delete;
    Recorder& operator=(Recorder&&) = delete;

    // Je Logikschritt einmal: true, wenn dieser Schritt ein Videobild liefert.
    bool step() {
        due_ += 1.0;
        if (due_ < tempo_) return false;
        due_ -= tempo_;
        return true;
    }
    // Ein Bild des Videos. Das erste legt die Größe fest und startet ffmpeg; leere Bilder zählen nicht. mixer darf
    // nullptr sein (ohne Ton). Wirft, wenn ffmpeg nicht startet oder die Pipe abbricht.
    void frame(const Image& image, Mixer* mixer);
    // Schließt das Bild ab und legt Bild und Ton nach path zusammen; false, wenn das nicht klappt.
    bool finish();
    uint64_t frames() const { return frames_; }

private:
    void start(int width, int height);
    void close_video();

    std::string path_;
    double tempo_ = 1.0, due_ = 0;
    HANDLE pipe_ = nullptr;
    HANDLE process_ = nullptr;
    std::ofstream pcm_;
    int width_ = 0, height_ = 0;
    uint64_t frames_ = 0;
    std::vector<int16_t> audio_;
};

}  // namespace sacred
