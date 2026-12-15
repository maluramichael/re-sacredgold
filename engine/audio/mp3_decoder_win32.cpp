// MP3-Dekoder über den ACM-Codec von Windows (msacm32.dll, "MPEG Layer-3" ist auf XP und Windows 11 dabei). Gegenstück
// für macOS: mp3_decoder_posix.cpp (dr_mp3). Rahmenkopf, Suche und die Schleife über einen ganzen Eintrag liegen in
// mp3.cpp.
#include <windows.h>
#include <mmsystem.h>
#include <mmreg.h>
#include <msacm.h>

#include <algorithm>
#include <cstring>

#include "audio/mp3.h"
#include "core/log.h"

namespace sacred {
namespace {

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

}  // namespace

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

}  // namespace sacred
