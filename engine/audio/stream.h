#pragma once
// Gestreamte Tonquellen: der Mischer holt PCM stückweise, statt den ganzen Ton im Speicher zu halten.
// Gebraucht für die Musik unter mp3/ (173 Dateien, 382 MB MP3, entpackt wären es rund 2,5 GB).
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "audio/mp3.h"

namespace sacred {

class RandomAccessFile;

class PcmStream {
public:
    virtual ~PcmStream() = default;
    virtual uint32_t rate() const = 0;
    virtual uint16_t channels() const = 0;
    // Schreibt bis zu frames Zeitpunkte (16 Bit verschränkt) nach out und gibt die Zahl zurück.
    // 0 heißt Ende des Stroms.
    virtual size_t read(int16_t* out, size_t frames) = 0;
    // Zurück an den Anfang (für Schleifen). false, wenn das nicht geht.
    virtual bool rewind() = 0;
};

// MP3-Datei von der Platte, gelesen in Stücken zu 32 KB und über ACM dekodiert (mp3.h). Nullbytes und
// Reste vor dem ersten gültigen Rahmen werden übersprungen (Befund in mp3.h).
class Mp3FileStream : public PcmStream {
public:
    // Wirft std::runtime_error, wenn die Datei fehlt oder keinen MP3-Rahmen enthält. Ohne ACM-Codec liefert
    // der Strom sofort sein Ende (still).
    explicit Mp3FileStream(const std::string& path);
    ~Mp3FileStream() override;

    uint32_t rate() const override { return header_.rate; }
    uint16_t channels() const override { return header_.channels; }
    size_t read(int16_t* out, size_t frames) override;
    bool rewind() override;

    const Mp3Header& header() const { return header_; }
    // Länge nach Rahmenzahl (aus der Dateigröße und der ersten Bitrate geschätzt).
    double estimated_seconds() const;

private:
    bool refill();

    std::unique_ptr<RandomAccessFile> file_;
    Mp3Header header_;
    uint64_t first_frame_ = 0;
    uint64_t file_pos_ = 0;
    std::vector<uint8_t> pending_;  // gelesene, noch nicht verbrauchte MP3-Bytes
    std::vector<int16_t> pcm_;      // dekodiert, noch nicht abgeholt
    size_t pcm_pos_ = 0;            // in Werten
    bool flushed_ = false;
    Mp3Decoder decoder_;
};

}  // namespace sacred
