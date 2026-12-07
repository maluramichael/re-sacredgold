#include "audio/mp3.h"

#include <windows.h>
#include <mmsystem.h>
#include <mmreg.h>
#include <msacm.h>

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

// Puffergröße für einen Konvertierungsaufruf: 16 Rahmen mit 320 kbit/s bei 32 kHz (je 1.441 Bytes).
constexpr size_t kSrcChunk = 16 * 1441;

void fill_formats(const Mp3Header& h, MPEGLAYER3WAVEFORMAT& in, WAVEFORMATEX& out) {
    std::memset(&in, 0, sizeof(in));
    in.wfx.wFormatTag = WAVE_FORMAT_MPEGLAYER3;
    in.wfx.nChannels = h.channels;
    in.wfx.nSamplesPerSec = h.rate;
    in.wfx.nAvgBytesPerSec = h.bitrate / 8;
    in.wfx.nBlockAlign = 1;  // Rahmen verschieden lang (Auffüllbit), der Codec sucht sie selbst
    in.wfx.wBitsPerSample = 0;
    in.wfx.cbSize = MPEGLAYER3_WFX_EXTRA_BYTES;
    in.wID = MPEGLAYER3_ID_MPEG;
    in.fdwFlags = MPEGLAYER3_FLAG_PADDING_ISO;
    in.nBlockSize = WORD(144 * h.bitrate / h.rate);
    in.nFramesPerBlock = 1;
    in.nCodecDelay = 0;
    std::memset(&out, 0, sizeof(out));
    out.wFormatTag = WAVE_FORMAT_PCM;
    out.nChannels = h.channels;
    out.nSamplesPerSec = h.rate;
    out.wBitsPerSample = 16;
    out.nBlockAlign = WORD(2 * h.channels);
    out.nAvgBytesPerSec = h.rate * out.nBlockAlign;
}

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

bool acm_mp3_available() {
    static int state = -1;  // -1 unbekannt, 0 nein, 1 ja (Abfrage ist billig, Wettlauf harmlos)
    if (state < 0) {
        Mp3Header h;
        h.bitrate = 128000;
        h.rate = 44100;
        h.channels = 2;
        MPEGLAYER3WAVEFORMAT in;
        WAVEFORMATEX out;
        fill_formats(h, in, out);
        const MMRESULT r = acmStreamOpen(nullptr, nullptr, &in.wfx, &out, nullptr, 0, 0, ACM_STREAMOPENF_QUERY);
        state = r == 0 ? 1 : 0;
        if (!state) log_line("Ton: kein ACM-Codec für MPEG Layer-3 (MMRESULT %u), MP3 bleibt stumm", unsigned(r));
    }
    return state == 1;
}

Mp3Decoder::Mp3Decoder() = default;

Mp3Decoder::~Mp3Decoder() {
    close();
}

void Mp3Decoder::close() {
    if (stream_) acmStreamClose(static_cast<HACMSTREAM>(stream_), 0);
    stream_ = nullptr;
}

bool Mp3Decoder::open(const Mp3Header& first) {
    close();
    header_ = first;
    if (!first.rate || !acm_mp3_available()) return false;  // reset() ohne open: Rate 0
    MPEGLAYER3WAVEFORMAT in;
    WAVEFORMATEX out;
    fill_formats(first, in, out);
    HACMSTREAM h = nullptr;
    const MMRESULT r = acmStreamOpen(&h, nullptr, &in.wfx, &out, nullptr, 0, 0, ACM_STREAMOPENF_NONREALTIME);
    if (r != 0) {
        log_line("Ton: acmStreamOpen für MP3 %u Hz, %u Kanäle fehlgeschlagen (MMRESULT %u)", first.rate,
                 unsigned(first.channels), unsigned(r));
        return false;
    }
    DWORD dst = 0;
    if (acmStreamSize(h, DWORD(kSrcChunk), &dst, ACM_STREAMSIZEF_SOURCE) != 0 || dst == 0)
        dst = DWORD(kSrcChunk / 32 + 2) * Mp3Header::kSamplesPerFrame * 4;  // großzügig: 4 Bytes je Zeitpunkt
    src_buf_.assign(kSrcChunk, 0);
    // Reserve für den Inhalt, den der Codec intern hält (Bit-Reservoir, Verzögerung).
    dst_buf_.assign(size_t(dst) + 8 * Mp3Header::kSamplesPerFrame * 4, 0);
    stream_ = h;
    return true;
}

bool Mp3Decoder::reset() {
    return open(header_);
}

size_t Mp3Decoder::decode(const uint8_t* src, size_t n, bool end, std::vector<int16_t>& out) {
    if (!stream_) return n;  // ohne Codec alles verwerfen
    const HACMSTREAM h = static_cast<HACMSTREAM>(stream_);
    size_t used = 0;
    for (int guard = 0; guard < 100000; ++guard) {
        const size_t chunk = (std::min)(n - used, src_buf_.size());
        const bool last = end && chunk == n - used;
        if (chunk == 0 && !last) break;
        if (chunk) std::memcpy(src_buf_.data(), src + used, chunk);
        ACMSTREAMHEADER hdr;
        std::memset(&hdr, 0, sizeof(hdr));
        hdr.cbStruct = sizeof(hdr);
        hdr.pbSrc = src_buf_.data();
        hdr.cbSrcLength = DWORD(src_buf_.size());  // beim Vorbereiten die volle Länge
        hdr.pbDst = dst_buf_.data();
        hdr.cbDstLength = DWORD(dst_buf_.size());
        if (acmStreamPrepareHeader(h, &hdr, 0) != 0) {
            log_line("Ton: acmStreamPrepareHeader fehlgeschlagen");
            return n;
        }
        hdr.cbSrcLength = DWORD(chunk);
        const MMRESULT r = acmStreamConvert(h, &hdr, last ? ACM_STREAMCONVERTF_END : ACM_STREAMCONVERTF_BLOCKALIGN);
        const DWORD src_used = hdr.cbSrcLengthUsed, dst_used = hdr.cbDstLengthUsed;
        hdr.cbSrcLength = DWORD(src_buf_.size());  // vor dem Freigeben wie vorbereitet
        acmStreamUnprepareHeader(h, &hdr, 0);
        if (r != 0) {
            log_line("Ton: acmStreamConvert fehlgeschlagen (MMRESULT %u)", unsigned(r));
            return n;
        }
        if (dst_used) {
            const size_t base = out.size();
            out.resize(base + dst_used / 2);
            std::memcpy(out.data() + base, dst_buf_.data(), dst_used & ~1u);
        }
        used += (std::min)(size_t(src_used), chunk);
        if (src_used == 0 && dst_used == 0) break;  // nichts mehr zu holen (halber Rahmen oder leer)
        if (last && src_used >= chunk && dst_used == 0) break;
    }
    return used;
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
    clip->samples.resize(clip->samples.size() - clip->samples.size() % h.channels);
    return clip;
}

}  // namespace sacred
