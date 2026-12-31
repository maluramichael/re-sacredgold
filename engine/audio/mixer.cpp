#include "audio/mixer.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "audio/stream.h"

namespace sacred {
namespace {
constexpr size_t kStreamChunk = 2048;  // Zeitpunkte je Nachladen eines Stroms (46 ms bei 44.100 Hz)
constexpr float kFrac = 1.0f / 4294967296.0f;
}  // namespace

ChannelGains miles_gains(float volume, float pan01) {
    const float v = (std::max)(0.0f, (std::min)(1.0f, volume));
    const float p = (std::max)(0.0f, (std::min)(1.0f, pan01));
    const float lv = std::pow(v, 5.0f / 3.0f);
    return {lv * std::pow(1.0f - p, 0.3f), lv * std::pow(p, 0.3f)};
}

Mixer::Mixer(uint32_t rate) : rate_(rate ? rate : kDefaultRate) {}

void Mixer::balance(Voice& v, float volume, float pan) {
    v.volume = volume;
    v.pan = (std::max)(-1.0f, (std::min)(1.0f, pan));
    // Lineare Balance: Mitte spielt beide Seiten voll, ganz links nur links.
    v.gl = volume * (std::min)(1.0f, 1.0f - v.pan);
    v.gr = volume * (std::min)(1.0f, 1.0f + v.pan);
}

Mixer::Voice* Mixer::find(SoundHandle h) {
    for (Voice& v : voices_)
        if (v.handle == h) return &v;
    return nullptr;
}

SoundHandle Mixer::add(Voice v) {
    re::LockGuard guard(lock_);
    if (voices_.size() >= kMaxVoices) {
        // Den ältesten Ton ohne Schleife verdrängen; laufen nur Schleifen, bleibt der neue stumm.
        auto it = std::find_if(voices_.begin(), voices_.end(), [](const Voice& x) { return !x.loop; });
        if (it == voices_.end()) return 0;
        voices_.erase(it);
    }
    v.handle = next_handle_++;
    if (next_handle_ == 0) next_handle_ = 1;
    v.step = (uint64_t(v.src_rate) << 32) / rate_;
    voices_.push_back(std::move(v));
    return voices_.back().handle;
}

SoundHandle Mixer::play(std::shared_ptr<const SoundClip> clip, float volume, bool loop, float pan) {
    if (!clip || clip->frames() == 0 || clip->rate == 0 || clip->channels < 1 || clip->channels > 2) return 0;
    Voice v;
    v.channels = clip->channels;
    v.src_rate = clip->rate;
    v.clip = std::move(clip);
    v.loop = loop;
    balance(v, volume, pan);
    return add(std::move(v));
}

SoundHandle Mixer::play_stream(std::shared_ptr<PcmStream> stream, float volume, bool loop, float pan) {
    if (!stream || stream->rate() == 0 || stream->channels() < 1 || stream->channels() > 2) return 0;
    Voice v;
    v.channels = stream->channels();
    v.src_rate = stream->rate();
    v.stream = std::move(stream);
    v.loop = loop;
    balance(v, volume, pan);
    return add(std::move(v));
}

void Mixer::stop(SoundHandle h) {
    std::shared_ptr<PcmStream> keep;  // Strom erst nach dem Entsperren freigeben (schließt Datei und Codec)
    {
        re::LockGuard guard(lock_);
        for (auto it = voices_.begin(); it != voices_.end(); ++it) {
            if (it->handle != h) continue;
            keep = std::move(it->stream);
            voices_.erase(it);
            break;
        }
    }
}

void Mixer::stop_all() {
    std::vector<Voice> old;
    {
        re::LockGuard guard(lock_);
        old.swap(voices_);
    }
}

void Mixer::set_volume(SoundHandle h, float volume) {
    re::LockGuard guard(lock_);
    if (Voice* v = find(h)) balance(*v, volume, v->pan);
}

void Mixer::set_pan(SoundHandle h, float pan) {
    re::LockGuard guard(lock_);
    if (Voice* v = find(h)) balance(*v, v->volume, pan);
}

void Mixer::set_gains(SoundHandle h, ChannelGains g) {
    re::LockGuard guard(lock_);
    if (Voice* v = find(h)) {
        v->gl = g.left;
        v->gr = g.right;
    }
}

bool Mixer::playing(SoundHandle h) {
    re::LockGuard guard(lock_);
    return h != 0 && find(h) != nullptr;
}

size_t Mixer::voice_count() {
    re::LockGuard guard(lock_);
    return voices_.size();
}

void Mixer::set_master_volume(float v) {
    re::LockGuard guard(lock_);
    master_ = (std::max)(0.0f, v);
}

uint64_t Mixer::clipped() {
    re::LockGuard guard(lock_);
    return clipped_;
}

void Mixer::take_peaks(int& left, int& right) {
    re::LockGuard guard(lock_);
    left = peak_l_;
    right = peak_r_;
    peak_l_ = peak_r_ = 0;
}

bool Mixer::mix_clip(Voice& v, size_t frames) {
    const SoundClip& c = *v.clip;
    const size_t n = c.frames();
    const uint64_t end = uint64_t(n) << 32;
    const int ch = c.channels;
    for (size_t i = 0; i < frames; ++i) {
        if (v.pos >= end) {
            if (!v.loop) return false;
            // NOLINTNEXTLINE(clang-analyzer-core.DivideZero): play() lehnt leere Töne ab, end ist nie 0.
            v.pos %= end;
        }
        const size_t a = size_t(v.pos >> 32);
        // Nachbarpunkt für die lineare Zwischenrechnung; am Ende einer Schleife der Anfang.
        const size_t b = a + 1 < n ? a + 1 : (v.loop ? 0 : a);
        const float t = float(uint32_t(v.pos)) * kFrac;
        const int16_t* pa = &c.samples[a * ch];
        const int16_t* pb = &c.samples[b * ch];
        const float l = pa[0] + (pb[0] - pa[0]) * t;
        const float r = ch == 2 ? pa[1] + (pb[1] - pa[1]) * t : l;
        mix_[i * 2] += l * v.gl;
        mix_[i * 2 + 1] += r * v.gr;
        v.pos += v.step;
    }
    return !(v.pos >= end && !v.loop);
}

bool Mixer::stream_ensure(Voice& v, size_t a) {
    const size_t ch = v.channels;
    size_t have = v.buf.size() / ch;
    if (a + 1 < have) return true;
    if (v.stream_end) return a < have;
    // Gelesene Zeitpunkte vor a verwerfen, damit buf klein bleibt.
    const size_t drop = (std::min)(a, have);
    if (drop) {
        v.buf.erase(v.buf.begin(), v.buf.begin() + std::ptrdiff_t(drop * ch));
        v.pos -= uint64_t(drop) << 32;
        a -= drop;
    }
    bool rewound = false;
    while (v.buf.size() / ch < a + 2 && !v.stream_end) {
        const size_t old = v.buf.size();
        v.buf.resize(old + kStreamChunk * ch);
        const size_t got = v.stream->read(v.buf.data() + old, kStreamChunk);
        v.buf.resize(old + got * ch);
        if (got) {
            rewound = false;
            continue;
        }
        // Ende: in der Schleife zurückspulen, sonst ausklingen lassen. Liefert der Strom auch nach dem
        // Zurückspulen nichts, ist er leer (z. B. ohne MP3-Codec).
        if (v.loop && !rewound && v.stream->rewind()) {
            rewound = true;
        } else {
            v.stream_end = true;
        }
    }
    have = v.buf.size() / ch;
    return a < have;
}

bool Mixer::mix_stream(Voice& v, size_t frames) {
    const size_t ch = v.channels;
    for (size_t i = 0; i < frames; ++i) {
        if (!stream_ensure(v, size_t(v.pos >> 32))) return false;
        const size_t a = size_t(v.pos >> 32);
        const size_t have = v.buf.size() / ch;
        const size_t b = a + 1 < have ? a + 1 : a;
        const float t = float(uint32_t(v.pos)) * kFrac;
        const int16_t* pa = &v.buf[a * ch];
        const int16_t* pb = &v.buf[b * ch];
        const float l = pa[0] + (pb[0] - pa[0]) * t;
        const float r = ch == 2 ? pa[1] + (pb[1] - pa[1]) * t : l;
        mix_[i * 2] += l * v.gl;
        mix_[i * 2 + 1] += r * v.gr;
        v.pos += v.step;
    }
    return stream_ensure(v, size_t(v.pos >> 32));
}

bool Mixer::mix_voice(Voice& v, size_t frames) {
    return v.stream ? mix_stream(v, frames) : mix_clip(v, frames);
}

void Mixer::render(int16_t* out, size_t frames) {
    std::vector<Voice> finished;  // Ströme außerhalb der Sperre freigeben
    {
        re::LockGuard guard(lock_);
        mix_.assign(frames * 2, 0.0f);
        for (size_t i = 0; i < voices_.size();) {
            if (mix_voice(voices_[i], frames)) {
                ++i;
            } else {
                finished.push_back(std::move(voices_[i]));
                voices_.erase(voices_.begin() + std::ptrdiff_t(i));
            }
        }
        for (size_t i = 0; i < frames * 2; ++i) {
            const float s = std::floor(mix_[i] * master_ + 0.5f);
            int16_t o;
            if (s > 32767.0f) {
                o = 32767;
                ++clipped_;
            } else if (s < -32768.0f) {
                o = -32768;
                ++clipped_;
            } else {
                o = int16_t(s);
            }
            out[i] = o;
            const int mag = o < 0 ? -int(o) : int(o);
            int& peak = (i & 1) ? peak_r_ : peak_l_;
            if (mag > peak) peak = (std::min)(mag, 32767);
        }
    }
}

}  // namespace sacred
