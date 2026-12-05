#include "audio/wave.h"

#include <algorithm>
#include <stdexcept>

namespace sacred {
namespace {

// Schrittweiten und Indexänderungen nach der IMA-Empfehlung (1992), Tabellen der Norm.
constexpr int16_t kImaStep[] = {
    7,     8,     9,     10,    11,    12,    13,    14,    16,    17,    19,    21,    23,    25,    28,
    31,    34,    37,    41,    45,    50,    55,    60,    66,    73,    80,    88,    97,    107,   118,
    130,   143,   157,   173,   190,   209,   230,   253,   279,   307,   337,   371,   408,   449,   494,
    544,   598,   658,   724,   796,   876,   963,   1060,  1166,  1282,  1411,  1552,  1707,  1878,  2066,
    2272,  2499,  2749,  3024,  3327,  3660,  4026,  4428,  4871,  5358,  5894,  6484,  7132,  7845,  8630,
    9493,  10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};
static_assert(sizeof(kImaStep) / sizeof(kImaStep[0]) == 89, "IMA-Schritttabelle hat 89 Einträge");
constexpr int8_t kImaIndex[8] = {-1, -1, -1, -1, 2, 4, 6, 8};

struct ImaState {
    int predictor = 0;
    int index = 0;

    int16_t next(unsigned nibble) {
        const int step = kImaStep[index];
        int diff = step >> 3;
        if (nibble & 1) diff += step >> 2;
        if (nibble & 2) diff += step >> 1;
        if (nibble & 4) diff += step;
        predictor += (nibble & 8) ? -diff : diff;
        predictor = (std::max)(-32768, (std::min)(32767, predictor));
        index = (std::max)(0, (std::min)(88, index + kImaIndex[nibble & 7]));
        return int16_t(predictor);
    }
};

// Abtastwerte eines Blocks mit n Bytes (n >= Köpfe): Startwert plus zwei je Byte und Kanal.
uint32_t ima_block_frames(size_t bytes, uint16_t channels) {
    const size_t head = size_t(4) * channels;
    if (bytes < head) return 0;
    return uint32_t(1 + (bytes - head) * 2 / channels);
}

}  // namespace

uint32_t WaveFile::frames() const {
    if (format == kWaveFormatPcm) {
        const uint32_t fb = uint32_t(channels) * (bits / 8u);
        return fb ? uint32_t(data.size / fb) : 0;
    }
    if (!block_align) return 0;
    const size_t full = data.size / block_align;
    const size_t rest = data.size % block_align;
    uint64_t n = uint64_t(full) * ima_block_frames(block_align, channels) + ima_block_frames(rest, channels);
    // Der letzte Block ist aufgefüllt, "fact" nennt die echte Länge (belegt an 1.328 Einträgen).
    if (fact_frames >= 0 && uint64_t(fact_frames) < n) n = uint64_t(fact_frames);
    return uint32_t(n);
}

WaveFile WaveFile::parse(ByteView riff) {
    if (riff.size < 12 || std::memcmp(riff.data, "RIFF", 4) != 0 || std::memcmp(riff.data + 8, "WAVE", 4) != 0)
        throw std::runtime_error("kein RIFF/WAVE");
    // RIFF-Größe + 8 ist bei allen Einträgen die Eintragsgröße (belegt); kürzere Angaben begrenzen.
    const size_t end = (std::min)(riff.size, size_t(riff.read<uint32_t>(4)) + 8);
    WaveFile w;
    bool have_fmt = false, have_data = false;
    size_t pos = 12;
    while (pos + 8 <= end) {
        const std::string id(reinterpret_cast<const char*>(riff.data + pos), 4);
        const uint32_t len = riff.read<uint32_t>(pos + 4);
        const size_t body = pos + 8;
        if (len > end - body) {
            // Abgeschnittener "data"-Block: nehmen, was da ist; andere abgeschnittene Blöcke sind ein Fehler.
            if (id != "data") throw std::runtime_error("WAV-Block " + id + " länger als die Datei");
        }
        const size_t avail = (std::min)(size_t(len), end - body);
        w.chunks.push_back(id);
        if (id == "fmt ") {
            if (avail < 16) throw std::runtime_error("fmt-Block zu kurz");
            ByteView f = riff.sub(body, avail);
            w.format = f.read<uint16_t>(0);
            w.channels = f.read<uint16_t>(2);
            w.rate = f.read<uint32_t>(4);
            w.block_align = f.read<uint16_t>(12);
            w.bits = f.read<uint16_t>(14);
            // WAVEFORMATEX: u16 cbSize, bei IMA-ADPCM folgt u16 Abtastwerte je Block.
            if (w.format == kWaveFormatImaAdpcm && avail >= 20) w.samples_per_block = f.read<uint16_t>(18);
            have_fmt = true;
        } else if (id == "fact" && avail >= 4) {
            w.fact_frames = riff.read<uint32_t>(body);
        } else if (id == "data") {
            w.data = riff.sub(body, avail);
            have_data = true;
        }
        pos = body + avail + (avail & 1);  // Blöcke sind auf gerade Längen aufgefüllt
    }
    if (!have_fmt || !have_data) throw std::runtime_error("WAV ohne fmt- oder data-Block");
    if (w.channels < 1 || w.channels > 2) throw std::runtime_error("WAV mit " + std::to_string(w.channels) + " Kanälen");
    if (w.rate < 1000 || w.rate > 192000) throw std::runtime_error("WAV mit Abtastrate " + std::to_string(w.rate));
    if (w.format == kWaveFormatPcm) {
        if (w.bits != 8 && w.bits != 16) throw std::runtime_error("PCM mit " + std::to_string(w.bits) + " Bit");
    } else if (w.format == kWaveFormatImaAdpcm) {
        if (w.bits != 4) throw std::runtime_error("IMA-ADPCM mit " + std::to_string(w.bits) + " Bit");
        if (w.block_align < 4u * w.channels) throw std::runtime_error("IMA-ADPCM-Block zu klein");
        const uint32_t spb = ima_block_frames(w.block_align, w.channels);
        if (w.samples_per_block && w.samples_per_block != spb)
            throw std::runtime_error("IMA-ADPCM: Abtastwerte je Block passen nicht zur Blockgröße");
        w.samples_per_block = uint16_t(spb);
    } else {
        throw std::runtime_error("WAV-Formatkennung " + std::to_string(w.format) + " nicht unterstützt");
    }
    return w;
}

void decode_ima_block(ByteView block, uint16_t channels, uint32_t frames, std::vector<int16_t>& out) {
    if (channels < 1 || channels > 2) throw std::runtime_error("IMA-ADPCM mit falscher Kanalzahl");
    if (block.size < size_t(4) * channels) throw std::runtime_error("IMA-ADPCM-Block ohne Kopf");
    frames = (std::min)(frames, ima_block_frames(block.size, channels));
    if (frames == 0) return;
    ImaState st[2];
    const size_t base = out.size();
    out.resize(base + size_t(frames) * channels);
    int16_t* dst = out.data() + base;
    for (uint16_t c = 0; c < channels; ++c) {
        st[c].predictor = block.read<int16_t>(size_t(c) * 4);
        st[c].index = (std::min)(88, int(block.read<uint8_t>(size_t(c) * 4 + 2)));
        dst[c] = int16_t(st[c].predictor);
    }
    const uint8_t* p = block.data + size_t(4) * channels;
    const uint8_t* end = block.data + block.size;
    if (channels == 1) {
        for (uint32_t i = 1; i < frames && p < end; ++p) {
            dst[i++] = st[0].next(*p & 0x0f);
            if (i < frames) dst[i++] = st[0].next(*p >> 4);
        }
    } else {
        // Stereo: je 4 Bytes (8 Werte) links, dann 4 Bytes rechts.
        for (uint32_t i = 1; i < frames && p + 8 <= end; p += 8) {
            for (uint16_t c = 0; c < 2; ++c) {
                const uint8_t* q = p + c * 4;
                for (uint32_t k = 0; k < 8 && i + k < frames; ++k) {
                    const unsigned nib = (k & 1) ? (q[k / 2] >> 4) : (q[k / 2] & 0x0f);
                    dst[(i + k) * 2 + c] = st[c].next(nib);
                }
            }
            i += 8;
        }
    }
}

std::shared_ptr<SoundClip> decode_wave(const WaveFile& w) {
    auto clip = std::make_shared<SoundClip>();
    clip->rate = w.rate;
    clip->channels = w.channels;
    const uint32_t frames = w.frames();
    if (w.format == kWaveFormatPcm) {
        const size_t n = size_t(frames) * w.channels;
        clip->samples.resize(n);
        if (w.bits == 8) {
            for (size_t i = 0; i < n; ++i) clip->samples[i] = int16_t((int(w.data.data[i]) - 128) * 256);
        } else {
            std::memcpy(clip->samples.data(), w.data.data, n * 2);
        }
        return clip;
    }
    clip->samples.reserve(size_t(frames) * w.channels);
    uint32_t left = frames;
    for (size_t off = 0; off < w.data.size && left > 0; off += w.block_align) {
        const size_t len = (std::min)(size_t(w.block_align), w.data.size - off);
        const size_t before = clip->samples.size();
        decode_ima_block(w.data.sub(off, len), w.channels, (std::min)(left, uint32_t(w.samples_per_block)),
                         clip->samples);
        left -= uint32_t((clip->samples.size() - before) / w.channels);
        if (clip->samples.size() == before) break;
    }
    return clip;
}

std::vector<uint8_t> encode_wav(const int16_t* samples, size_t frames, uint16_t channels, uint32_t rate) {
    const uint32_t data_bytes = uint32_t(frames * channels * 2);
    std::vector<uint8_t> out(44 + data_bytes);
    auto put32 = [&](size_t at, uint32_t v) { std::memcpy(&out[at], &v, 4); };
    auto put16 = [&](size_t at, uint16_t v) { std::memcpy(&out[at], &v, 2); };
    std::memcpy(&out[0], "RIFF", 4);
    put32(4, 36 + data_bytes);
    std::memcpy(&out[8], "WAVEfmt ", 8);
    put32(16, 16);
    put16(20, kWaveFormatPcm);
    put16(22, channels);
    put32(24, rate);
    put32(28, rate * channels * 2u);
    put16(32, uint16_t(channels * 2));
    put16(34, 16);
    std::memcpy(&out[36], "data", 4);
    put32(40, data_bytes);
    if (data_bytes) std::memcpy(&out[44], samples, data_bytes);
    return out;
}

}  // namespace sacred
