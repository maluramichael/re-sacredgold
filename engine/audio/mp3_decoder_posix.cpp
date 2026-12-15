// MP3-Dekoder auf macOS über dr_mp3 (third_party/dr_libs, gemeinfrei oder MIT-0, nur den Einzelrahmen-Dekoder von
// minimp3). Gegenstück für Windows: mp3_decoder_win32.cpp (ACM-Codec von Windows). Rahmenkopf, Suche und die Schleife
// über einen ganzen Eintrag liegen in mp3.cpp, hier nur das Dekodieren Rahmen für Rahmen.
#include <cstring>

#include "audio/mp3.h"

#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_STDIO
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Weverything"
#endif
#include "../../third_party/dr_libs/dr_mp3.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

namespace sacred {

bool acm_mp3_available() {
    return true;  // eingebauter Dekoder, kein Systemcodec nötig
}

Mp3Decoder::Mp3Decoder() = default;

Mp3Decoder::~Mp3Decoder() {
    close();
}

void Mp3Decoder::close() {
    delete static_cast<drmp3dec*>(stream_);
    stream_ = nullptr;
}

bool Mp3Decoder::open(const Mp3Header& first) {
    close();
    header_ = first;
    if (!first.rate) return false;  // reset() ohne open: Rate 0
    drmp3dec* dec = new drmp3dec;
    drmp3dec_init(dec);
    stream_ = dec;
    return true;
}

bool Mp3Decoder::reset() {
    return open(header_);
}

size_t Mp3Decoder::decode(const uint8_t* src, size_t n, bool, std::vector<int16_t>& out) {
    if (!stream_) return n;  // ohne Dekoder alles verwerfen
    drmp3dec* dec = static_cast<drmp3dec*>(stream_);
    size_t used = 0;
    drmp3d_sample_t pcm[DRMP3_MAX_SAMPLES_PER_FRAME];
    while (used < n) {
        drmp3dec_frame_info info = {};
        const int samples = drmp3dec_decode_frame(dec, src + used, int(n - used), pcm, &info);
        if (info.frame_bytes <= 0) break;  // halber Rahmen: beim nächsten Aufruf mit mehr Daten erneut
        used += size_t(info.frame_bytes);
        if (samples <= 0) {
            // Gültiger Rahmen, aber der Bit-Vorrat fehlt (Anfang des Stroms): wie der ACM-Codec Stille ausgeben,
            // damit Länge und Takt zur Rahmenzahl passen.
            out.insert(out.end(), size_t(Mp3Header::kSamplesPerFrame) * size_t(header_.channels), int16_t(0));
            continue;
        }
        const size_t count = size_t(samples) * size_t(info.channels);
        if (info.channels == header_.channels) {
            out.insert(out.end(), pcm, pcm + count);
        } else {
            // Der Strom wechselt die Kanalzahl mitten drin: auf die des ersten Rahmens bringen.
            for (int i = 0; i < samples; ++i) {
                const int16_t l = pcm[i * info.channels];
                const int16_t r = pcm[i * info.channels + (info.channels > 1 ? 1 : 0)];
                if (header_.channels == 1)
                    out.push_back(int16_t((int(l) + int(r)) / 2));
                else {
                    out.push_back(l);
                    out.push_back(r);
                }
            }
        }
    }
    return used;
}

}  // namespace sacred
