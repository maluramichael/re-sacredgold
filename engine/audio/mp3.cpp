#include "audio/mp3.h"

#include <algorithm>
#include <cstring>
#include <stdexcept>

#include "audio/wave.h"
#include "core/log.h"

namespace sacred {
namespace {

// ISO/IEC 11172-3, Tabelle der Bitraten für Layer III (kbit/s) und Abtastraten von MPEG-1.
constexpr uint16_t kBitrateL3[16] = {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0};
constexpr uint32_t kRateMpeg1[4] = {44100, 48000, 32000, 0};

bool header_matches(const Mp3Header& a, const Mp3Header& b) {
    return a.rate == b.rate && a.channels == b.channels;
}

}  // namespace

bool parse_mp3_header(const uint8_t* p, size_t n, Mp3Header& out) {
    if (n < 4 || p[0] != 0xff || (p[1] & 0xe0) != 0xe0) return false;
    const unsigned version = (p[1] >> 3) & 3;  // 3 = MPEG-1
    const unsigned layer = (p[1] >> 1) & 3;    // 1 = Layer III
    if (version != 3 || layer != 1) return false;
    const unsigned br = p[2] >> 4, sr = (p[2] >> 2) & 3;
    if (kBitrateL3[br] == 0 || kRateMpeg1[sr] == 0) return false;
    if ((p[3] & 3) == 2) return false;  // Emphasis 2 ist reserviert
    out.bitrate = kBitrateL3[br] * 1000u;
    out.rate = kRateMpeg1[sr];
    out.padding = ((p[2] >> 1) & 1) != 0;
    out.channels = (p[3] >> 6) == 3 ? 1 : 2;
    out.frame_bytes = 144 * out.bitrate / out.rate + (out.padding ? 1 : 0);
    return true;
}

ptrdiff_t find_first_mp3_frame(ByteView data) {
    for (size_t i = 0; i + 4 <= data.size; ++i) {
        if (data.data[i] != 0xff) continue;
        Mp3Header h;
        if (!parse_mp3_header(data.data + i, data.size - i, h)) continue;
        const size_t next = i + h.frame_bytes;
        if (next == data.size) return ptrdiff_t(i);
        Mp3Header h2;
        if (next < data.size && parse_mp3_header(data.data + next, data.size - next, h2) && header_matches(h, h2))
            return ptrdiff_t(i);
    }
    return -1;
}

uint32_t count_mp3_frames(ByteView data, size_t first, size_t* trailing) {
    uint32_t frames = 0;
    size_t pos = first;
    Mp3Header h;
    while (pos < data.size && parse_mp3_header(data.data + pos, data.size - pos, h) &&
           h.frame_bytes <= data.size - pos) {
        pos += h.frame_bytes;
        ++frames;
    }
    if (trailing) *trailing = data.size - pos;
    return frames;
}

std::shared_ptr<SoundClip> decode_mp3(ByteView data) {
    const ptrdiff_t first = find_first_mp3_frame(data);
    if (first < 0) throw std::runtime_error("kein MP3-Rahmen gefunden");
    Mp3Header h;
    parse_mp3_header(data.data + first, data.size - size_t(first), h);
    Mp3Decoder dec;
    if (!dec.open(h)) return nullptr;
    auto clip = std::make_shared<SoundClip>();
    clip->rate = h.rate;
    clip->channels = h.channels;
    const uint32_t frames = count_mp3_frames(data, size_t(first));
    clip->samples.reserve(size_t(frames) * Mp3Header::kSamplesPerFrame * h.channels + 4096);
    const ByteView body = data.from(size_t(first));
    size_t pos = 0;
    while (pos < body.size) {
        const size_t used = dec.decode(body.data + pos, body.size - pos, false, clip->samples);
        if (used == 0) break;
        pos += used;
    }
    dec.decode(body.data + pos, body.size - pos, true, clip->samples);
    // Ungerade Zahl von Werten bei stereo kann nicht vorkommen, sicherheitshalber auf ganze Zeitpunkte kürzen.
    if (h.channels > 1) clip->samples.resize(clip->samples.size() - clip->samples.size() % h.channels);
    return clip;
}

}  // namespace sacred
