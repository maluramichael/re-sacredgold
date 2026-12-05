#pragma once
// MP3 ohne Container: Einträge mit Kennung 33 in PAK/sound.pak und die Musik unter mp3/*.mp3.
//
// Befund am Datensatz (GOG 2.28, tests/test_audio.cpp):
// - sound.pak: 3.404 Einträge, alle MPEG-1 Layer III mono 44.100 Hz, 48/64/96/128 kbit/s, ohne ID3.
//   3.331 beginnen direkt mit dem Sync-Wort FF FB. 73 beginnen mit Nullbytes, und zwar genau so vielen,
//   wie der folgende erste Rahmen lang ist (72 x 417 Bytes vor 128-kbit/s-Rahmen, 1 x 208 Bytes vor
//   64 kbit/s). Alle 72 Einträge mit 128 kbit/s gehören zu diesen 73. Jeder Eintrag endet genau mit dem
//   Ende eines Rahmens. Deckt sich mit OpenSacred docs/02-data-formats.md §10.2.
// - mp3/: 173 Dateien, MPEG-1 Layer III 44.100 Hz, meist Joint Stereo (128 bis 256 kbit/s, 4 Dateien mono
//   mit 192 kbit/s). 152 beginnen mit einem Rahmen voller Nullen (835, 417 oder 522 Bytes), zwei Jingles
//   mit Resten der vorigen Datei; 19 beginnen mit dem Sync-Wort (deckt sich mit OpenSacred §10.3).
// Vermutet: die Nullen sind ein gelöschter erster Rahmen (z. B. ein Xing/LAME-Infokopf, den ein Werkzeug
// genullt hat). Umgang: vor dem Dekodieren den ersten gültigen Rahmen suchen (Kopf gültig und der nächste
// Rahmen folgt direkt oder die Datei endet), alles davor auslassen. Ein Rahmen aus Nullen ist ohnehin
// Stille, es geht nichts Hörbares verloren.
//
// Rahmenkopf nach ISO/IEC 11172-3 (MPEG-1 Audio): 11 Bit Sync, Version, Layer, Bitrate, Abtastrate,
// Auffüllbit, Kanalmodus; Rahmenlänge Layer III = 144 * Bitrate / Abtastrate + Auffüllbit. Nur MPEG-1
// Layer III wird angenommen, das sind alle Daten des Spiels.
//
// Dekodieren über den ACM-Codec von Windows (msacm32.dll, "MPEG Layer-3"-Codec ist auf XP und Windows 11
// dabei): acmStreamOpen von MPEGLAYER3WAVEFORMAT nach PCM 16 Bit. Kein eigener MP3-Dekoder, keine
// fremde Bibliothek. Fehlt der Codec, liefert der Dekoder nichts und meldet das einmal im Log.
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "core/bytes.h"

namespace sacred {

struct SoundClip;
class RandomAccessFile;

struct Mp3Header {
    uint32_t bitrate = 0;  // bit/s
    uint32_t rate = 0;     // Hz
    uint16_t channels = 0;
    bool padding = false;
    uint32_t frame_bytes = 0;

    static constexpr uint32_t kSamplesPerFrame = 1152;  // MPEG-1 Layer III
};

// Liest einen Rahmenkopf (4 Bytes). false, wenn es kein MPEG-1-Layer-III-Kopf ist.
bool parse_mp3_header(const uint8_t* p, size_t n, Mp3Header& out);

// Stelle des ersten gültigen Rahmens: Kopf gültig, und direkt dahinter folgt ein weiterer gültiger Kopf
// gleicher Abtastrate und Kanalzahl oder das Ende der Daten. -1, wenn keiner da ist.
ptrdiff_t find_first_mp3_frame(ByteView data);

// Rahmen ab first bis zum Ende zählen. Gibt die Zahl der Rahmen zurück; trailing = Bytes nach dem letzten
// vollständigen Rahmen.
uint32_t count_mp3_frames(ByteView data, size_t first, size_t* trailing = nullptr);

// true, wenn Windows einen ACM-Codec für MPEG Layer-3 nach PCM hat (Ergebnis wird einmal ermittelt).
bool acm_mp3_available();

// Push-Dekoder über ACM für einen Datenstrom fester Abtastrate und Kanalzahl.
class Mp3Decoder {
public:
    Mp3Decoder();
    ~Mp3Decoder();
    Mp3Decoder(const Mp3Decoder&) = delete;
    Mp3Decoder& operator=(const Mp3Decoder&) = delete;

    // Öffnet den ACM-Strom für das Format des ersten Rahmens. false (mit Logzeile) ohne Codec.
    bool open(const Mp3Header& first);
    bool is_open() const { return stream_ != nullptr; }
    void close();
    // Setzt den Dekoder für einen Neuanfang zurück (Schleife): schließt und öffnet neu.
    bool reset();

    // Dekodiert so viel von src wie möglich, hängt PCM (16 Bit verschränkt) an out an und gibt die
    // verbrauchten Bytes zurück. Nicht verbrauchte Bytes (halber Rahmen) beim nächsten Aufruf erneut
    // übergeben. end = true leert den Dekoder am Ende des Stroms.
    size_t decode(const uint8_t* src, size_t n, bool end, std::vector<int16_t>& out);

    uint32_t rate() const { return header_.rate; }
    uint16_t channels() const { return header_.channels; }

private:
    Mp3Header header_;
    void* stream_ = nullptr;  // HACMSTREAM
    std::vector<uint8_t> src_buf_;
    std::vector<uint8_t> dst_buf_;
};

// Dekodiert einen ganzen MP3-Eintrag (Nullbytes am Anfang werden übersprungen). nullptr ohne Codec.
// Wirft std::runtime_error, wenn kein gültiger Rahmen da ist.
std::shared_ptr<SoundClip> decode_mp3(ByteView data);

}  // namespace sacred
