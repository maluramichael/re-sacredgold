#pragma once
// Filmwiedergabe über DirectShow (Windows Media Video 9 / WMV3 in ASF, Ton WMA 2 oder WMA Pro).
//
// Filtergraph (alles per CoCreateInstance, keine statische Abhängigkeit von Codec-DLLs):
//   WM ASF Reader (qasf.dll) --Video--> [WMVideo Decoder DMO im DMO Wrapper] --> Sample Grabber (RGB32)
//                                       --> Null Renderer
//                            --Ton----> [WMAudio Decoder DMO] --> Standard-Audio-Renderer (DirectSound)
// Die Decoder setzt der Graph selbst ein (Intelligent Connect). Der Null Renderer hält die Bilder bis zu
// ihrer Zeit auf der Uhr des Graphen zurück; die Uhr liefert der Audio-Renderer, Bild und Ton laufen
// so auf derselben Uhr. Der Sample Grabber kopiert jedes Bild in eine kleine Warteschlange, take_frame
// gibt das jüngste Bild, dessen Zeit erreicht ist.
//
// macOS: dieselbe Schnittstelle über die FFmpeg-Bibliotheken des Systems (movie_player_libav.cpp, docs/macos.md), ohne
// sie beim Bauen der Stub movie_player_posix.cpp.
//
// Fehlt etwas (kein DirectShow, kein ASF-Leser, kein WMV3-Decoder), gibt open false mit Grund zurück;
// der Aufrufer überspringt den Film. Fehlt nur der Tondecoder oder das Tongerät, läuft der Film stumm
// (Grund in audio_note).
#include <memory>
#include <string>

#include "core/image.h"

namespace sacred {

enum class MovieAudio : unsigned char {
    Off,     // Tonstrom nicht verbinden
    Device,  // Ton über den Standard-Audio-Renderer von DirectShow (Wiedergabe)
    Decode,  // Ton nur dekodieren (PCM in einen zweiten Sample Grabber, gezählt und verworfen); so im Hintergrundmodus
};

struct MovieOpenOptions {
    MovieAudio audio = MovieAudio::Device;
    // true: Bilder nach der Uhr des Graphen. false: ohne Uhr so schnell wie möglich (Tests, grab_frame).
    bool realtime = true;
};

struct MovieInfo {
    double duration = 0;  // Sekunden (IMediaSeeking::GetDuration)
    int width = 0;        // Bildgröße nach dem Decoder
    int height = 0;
    double fps = 0;      // aus AvgTimePerFrame des Videostroms, 0 wenn unbekannt
    bool audio = false;  // Tonstrom verbunden (Device oder Decode)
    int audio_rate = 0;  // nur bei MovieAudio::Decode: Abtastrate und Kanäle des PCM nach dem Decoder
    int audio_channels = 0;
    std::string audio_note;  // warum kein Ton (leer, wenn verbunden oder Off)
};

// Sound of the movie that has reached the output since open, also in background mode, where the output is silent
// (Windows: the PCM behind the decoder, a buffer or so ahead of the picture).
struct MovieSoundStats {
    bool measured = false;  // false: this player cannot tell (Windows with a device: DirectShow plays the sound itself)
    double seconds = 0;
    int peak = 0;  // largest sample, 0 to 32768; 0 is silence
};

class MoviePlayer {
public:
    MoviePlayer();
    ~MoviePlayer();
    MoviePlayer(const MoviePlayer&) = delete;
    MoviePlayer& operator=(const MoviePlayer&) = delete;

    // Baut den Graphen für eine Datei. false mit Grund in error (Film überspringen).
    bool open(const std::string& path, const MovieOpenOptions& opt, std::string* error);
    void close();
    bool is_open() const;
    const MovieInfo& info() const;
    MovieSoundStats sound_stats() const;

    bool play();
    bool pause();
    // Spult an eine Stelle (Sekunden), die Warteschlange wird geleert.
    bool seek(double seconds);
    // Stelle des Films nach der Uhr des Graphen in Sekunden.
    double position() const;
    // true nach EC_COMPLETE oder einem Abbruch des Graphen (Grund in error()).
    bool finished();
    const std::string& error() const;

    // Jüngstes Bild, dessen Zeit erreicht ist (bei realtime = false: jüngstes überhaupt), nach out.
    // true, wenn seit dem letzten Aufruf ein neues Bild kam. time: Filmzeit des Bildes in Sekunden.
    bool take_frame(Image& out, double* time = nullptr);

    // Nur ohne Uhr (realtime = false): dekodiert ab seconds und liefert das erste Bild mit Filmzeit
    // >= seconds (minus einer halben Bilddauer). Wartet höchstens timeout_ms. Der Graph steht danach.
    bool grab_frame_at(double seconds, Image& out, double* frame_time, std::string* error, int timeout_ms = 10000);

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

// Prüft ohne Datei, ob Filme abspielbar sind: Windows, ob DirectShow und der Sample Grabber angelegt werden können,
// sonst ob die FFmpeg-Bibliotheken da sind. false mit Grund.
bool movies_available(std::string* why);

}  // namespace sacred
