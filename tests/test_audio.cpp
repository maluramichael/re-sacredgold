// Paket audio gegen die echten Spieldaten (GOG 2.28): alle Einträge von sound.pak, alle WAV dekodiert,
// MP3 über ACM in Stichproben, Musik als Strom, Tonprofile, Mischer ohne Gerät.
// Erwartete Zahlen: OpenSacred docs/02-data-formats.md §10, hier nachgeprüft (Befunde in docs/module-audio.md).
#include "platform/clock.h"
#include "platform/os.h"
#ifdef _WIN32
#include <mmsystem.h>
#include <mmreg.h>
#include <msacm.h>
#endif

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "assets/pak.h"
#include "audio/audio_device.h"
#include "audio/mixer.h"
#include "audio/mp3.h"
#include "audio/stream.h"
#include "audio/wave.h"
#include "check.h"
#include "core/file.h"
#include "gamedata/music_table.h"
#include "gamedata/sound_pak.h"
#include "gamedata/sound_profile_pick.h"

using namespace sacred;
using sacred::test::check;

namespace {

std::string fmt(const char* f, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, f);
    std::vsnprintf(buf, sizeof(buf), f, ap);
    va_end(ap);
    return buf;
}

int peak_of(const std::vector<int16_t>& s) {
    int p = 0;
    for (int16_t v : s) p = (std::max)(p, v < 0 ? -int(v) : int(v));
    return p;
}

// IMA-ADPCM über den ACM-Codec von Windows (imaadp32.acm) als Gegenprobe zum eigenen Dekoder.
// Leer, wenn der Codec fehlt (auf macOS immer: dort gibt es die Gegenprobe nicht).
#ifdef _WIN32
std::vector<int16_t> acm_ima_decode(const WaveFile& w) {
    IMAADPCMWAVEFORMAT in = {};
    in.wfx.wFormatTag = WAVE_FORMAT_IMA_ADPCM;
    in.wfx.nChannels = w.channels;
    in.wfx.nSamplesPerSec = w.rate;
    in.wfx.nBlockAlign = w.block_align;
    in.wfx.wBitsPerSample = 4;
    in.wfx.cbSize = 2;
    in.wSamplesPerBlock = w.samples_per_block;
    in.wfx.nAvgBytesPerSec = DWORD(uint64_t(w.rate) * w.block_align / w.samples_per_block);
    WAVEFORMATEX out = {};
    out.wFormatTag = WAVE_FORMAT_PCM;
    out.nChannels = w.channels;
    out.nSamplesPerSec = w.rate;
    out.wBitsPerSample = 16;
    out.nBlockAlign = WORD(2 * w.channels);
    out.nAvgBytesPerSec = w.rate * out.nBlockAlign;
    HACMSTREAM h = nullptr;
    if (acmStreamOpen(&h, nullptr, &in.wfx, &out, nullptr, 0, 0, ACM_STREAMOPENF_NONREALTIME) != 0) return {};
    std::vector<uint8_t> src(w.data.begin(), w.data.end());
    DWORD dst_len = 0;
    acmStreamSize(h, DWORD(src.size()), &dst_len, ACM_STREAMSIZEF_SOURCE);
    std::vector<uint8_t> dst(dst_len + 64);
    ACMSTREAMHEADER hdr = {};
    hdr.cbStruct = sizeof(hdr);
    hdr.pbSrc = src.data();
    hdr.cbSrcLength = DWORD(src.size());
    hdr.pbDst = dst.data();
    hdr.cbDstLength = DWORD(dst.size());
    std::vector<int16_t> pcm;
    if (acmStreamPrepareHeader(h, &hdr, 0) == 0) {
        if (acmStreamConvert(h, &hdr, ACM_STREAMCONVERTF_BLOCKALIGN) == 0) {
            pcm.resize(hdr.cbDstLengthUsed / 2);
            std::memcpy(pcm.data(), dst.data(), pcm.size() * 2);
        }
        acmStreamUnprepareHeader(h, &hdr, 0);
    }
    acmStreamClose(h, 0);
    return pcm;
}
#else
std::vector<int16_t> acm_ima_decode(const WaveFile&) {
    return {};
}
#endif

// Künstlicher Strom für den Mischer: Wert = Zeitpunkt (mono), length Zeitpunkte.
class CounterStream : public PcmStream {
public:
    explicit CounterStream(size_t length) : length_(length) {}
    uint32_t rate() const override { return 44100; }
    uint16_t channels() const override { return 1; }
    size_t read(int16_t* out, size_t frames) override {
        const size_t n = (std::min)(frames, length_ - pos_);
        for (size_t i = 0; i < n; ++i) out[i] = int16_t(pos_ + i);
        pos_ += n;
        return n;
    }
    bool rewind() override {
        pos_ = 0;
        ++rewinds;
        return true;
    }
    int rewinds = 0;

private:
    size_t length_, pos_ = 0;
};

std::shared_ptr<SoundClip> make_clip(uint32_t rate, uint16_t channels, std::vector<int16_t> s) {
    auto c = std::make_shared<SoundClip>();
    c->rate = rate;
    c->channels = channels;
    c->samples = std::move(s);
    return c;
}

std::vector<int16_t> render(Mixer& m, size_t frames) {
    std::vector<int16_t> out(frames * 2);
    m.render(out.data(), frames);
    return out;
}

}  // namespace

SACRED_TEST_DATA(audio_sound_pak_entries) {
    SoundPak snd(path_join(game_dir, "PAK/sound.pak"));
    std::map<SoundKind, uint32_t> kinds;
    uint32_t min_id = UINT32_MAX, max_id = 0;
    uint64_t data_start = UINT64_MAX, data_bytes = 0;
    for (uint32_t i = 0; i < snd.count(); ++i) {
        const SoundKind k = snd.kind(i);
        ++kinds[k];
        if (k == SoundKind::Empty) {
            const PakEntry& e = snd.pak().entry(i);
            if (e.flags || e.offset || e.size) ++kinds[SoundKind::Unknown];  // unbelegt muss ganz null sein
            continue;
        }
        min_id = (std::min)(min_id, i);
        max_id = (std::max)(max_id, i);
        data_start = (std::min)(data_start, uint64_t(snd.pak().entry(i).offset));
        data_bytes += snd.pak().entry(i).size;
    }
    std::printf("     belegt %zu: WAV %u, MP3 %u, unbekannt %u, leer %u; Kennungen %u bis %u\n", snd.ids().size(),
                kinds[SoundKind::Wave], kinds[SoundKind::Mp3], kinds[SoundKind::Unknown], kinds[SoundKind::Empty],
                min_id, max_id);
    check(snd.count() == 50000 && snd.ids().size() == 6598, "sound.pak: 50.000 Plätze, 6.598 belegt");
    check(kinds[SoundKind::Wave] == 3194 && kinds[SoundKind::Mp3] == 3404 && kinds[SoundKind::Unknown] == 0,
          "alle 6.598 erkannt: 3.194 WAV (Kennung 32), 3.404 MP3 (Kennung 33), keine andere Kennung");
    check(min_id == 2 && max_id == 21616, "Kennungen 2 bis 21.616");
    check(data_start == PakFile::kHeaderSize + 50000ull * 12 && data_start + data_bytes == snd.pak().file_size(),
          "Daten lückenlos von 600.256 bis zum Dateiende");

    // MP3: Rahmen, Nullbytes vor dem ersten Rahmen, Ende.
    uint32_t direct = 0, zero_lead = 0, zero_lead_frame = 0, bad = 0, trailing_bad = 0, mono44 = 0;
    std::map<uint32_t, uint32_t> bitrates;
    uint64_t frames_total = 0;
    for (uint32_t id : snd.ids()) {
        if (snd.kind(id) != SoundKind::Mp3) continue;
        const std::vector<uint8_t> raw = snd.read(id);
        const ByteView v(raw.data(), raw.size());
        const ptrdiff_t first = find_first_mp3_frame(v);
        if (first < 0) {
            ++bad;
            continue;
        }
        Mp3Header h;
        parse_mp3_header(raw.data() + first, raw.size() - size_t(first), h);
        if (first == 0) {
            ++direct;
        } else {
            ++zero_lead;
            const bool all_zero = std::all_of(raw.begin(), raw.begin() + first, [](uint8_t b) { return b == 0; });
            if (all_zero && uint32_t(first) == h.frame_bytes) ++zero_lead_frame;
        }
        if (h.rate == 44100 && h.channels == 1) ++mono44;
        ++bitrates[h.bitrate / 1000];
        size_t trailing = 0;
        frames_total += count_mp3_frames(v, size_t(first), &trailing);
        if (trailing) ++trailing_bad;
    }
    std::printf("     MP3: %u direkt, %u mit Nullbytes; Bitraten 48:%u 64:%u 96:%u 128:%u; %.0f s\n", direct, zero_lead,
                bitrates[48], bitrates[64], bitrates[96], bitrates[128],
                double(frames_total) * Mp3Header::kSamplesPerFrame / 44100.0);
    check(bad == 0 && direct == 3331 && zero_lead == 73, "MP3: 3.331 beginnen mit dem Sync-Wort, 73 mit Nullbytes");
    check(zero_lead_frame == 73, "die 73 Nullbereiche sind genau so lang wie der erste Rahmen danach");
    check(mono44 == 3404 && trailing_bad == 0, "alle MP3 mono 44.100 Hz, jeder Eintrag endet mit einem ganzen Rahmen");
    check(bitrates[48] == 2546 && bitrates[64] == 766 && bitrates[96] == 20 && bitrates[128] == 72,
          "Bitraten 48/64/96/128 kbit/s: 2.546/766/20/72");
}

SACRED_TEST_DATA(audio_wav_all) {
    const auto t0 = std::chrono::steady_clock::now();
    SoundPak snd(path_join(game_dir, "PAK/sound.pak"));
    uint32_t pcm = 0, adpcm = 0, failed = 0, implausible = 0, frames_mismatch = 0, adpcm_1024_mono44 = 0;
    std::map<std::string, uint32_t> formats;
    double sec_pcm = 0, sec_adpcm = 0, longest = 0;
    uint32_t longest_id = 0;
    uint32_t acm_compared = 0, acm_equal = 0;
    for (uint32_t id : snd.ids()) {
        if (snd.kind(id) != SoundKind::Wave) continue;
        try {
            const std::vector<uint8_t> raw = snd.read(id);
            const WaveFile w = WaveFile::parse(ByteView(raw.data(), raw.size()));
            const auto clip = decode_wave(w);
            const bool is_pcm = w.format == kWaveFormatPcm;
            (is_pcm ? pcm : adpcm)++;
            if (!is_pcm && w.channels == 1 && w.rate == 44100 && w.block_align == 1024) ++adpcm_1024_mono44;
            ++formats[fmt("%s %u Bit %s %u Hz", is_pcm ? "PCM" : "IMA-ADPCM", w.bits,
                          w.channels == 1 ? "mono" : "stereo", w.rate)];
            if (clip->frames() != w.frames() || clip->channels != w.channels || clip->rate != w.rate) ++frames_mismatch;
            const double s = clip->seconds();
            const bool rate_ok = w.rate == 11025 || w.rate == 16000 || w.rate == 22050 || w.rate == 44100;
            if (!rate_ok || s < 0.005 || s > 600) ++implausible;
            (is_pcm ? sec_pcm : sec_adpcm) += s;
            if (s > longest) {
                longest = s;
                longest_id = id;
            }
            // Gegenprobe mit dem IMA-ADPCM-Codec von Windows an den ersten 40 ADPCM-Einträgen.
            if (!is_pcm && acm_compared < 40) {
                const std::vector<int16_t> ref = acm_ima_decode(w);
                if (!ref.empty()) {
                    ++acm_compared;
                    if (ref.size() >= clip->samples.size() &&
                        std::equal(clip->samples.begin(), clip->samples.end(), ref.begin()))
                        ++acm_equal;
                    else if (acm_compared - acm_equal <= 3)
                        std::printf("     Ton %u: weicht vom ACM-IMA-Codec ab\n", id);
                }
            }
        } catch (const std::exception& e) {
            if (failed < 5) std::printf("     Ton %u: %s\n", id, e.what());
            ++failed;
        }
    }
    for (const auto& f : formats) std::printf("     %5u x %s\n", f.second, f.first.c_str());
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("     PCM %.2f h, IMA-ADPCM %.2f h, längster Ton %u mit %.1f s; %.1f s\n", sec_pcm / 3600,
                sec_adpcm / 3600, longest_id, longest, secs);
    check(failed == 0, fmt("alle 3.194 WAV dekodiert (%u Fehler)", failed));
    check(pcm == 1825 && adpcm == 1369, fmt("1.825 PCM und 1.369 IMA-ADPCM (%u/%u)", pcm, adpcm));
    check(frames_mismatch == 0 && implausible == 0, "Länge und Abtastrate aller WAV plausibel (11.025 bis 44.100 Hz)");
    check(formats["PCM 16 Bit mono 44100 Hz"] == 1772 && formats["IMA-ADPCM 4 Bit mono 44100 Hz"] == 1352 &&
              adpcm_1024_mono44 == 1342,
          "1.772 x PCM 16 Bit mono 44.100 Hz, 1.352 x IMA-ADPCM mono 44.100 Hz (1.342 davon mit Blockgröße 1.024)");
    if (acm_compared == 0) {
        std::printf("     IMA-ADPCM-Codec von Windows fehlt, Gegenprobe übersprungen\n");
    } else {
        check(acm_equal == acm_compared,
              fmt("eigener IMA-ADPCM-Dekoder gleich dem Windows-Codec (%u von %u Einträgen bitgleich)", acm_equal,
                  acm_compared));
    }
}

SACRED_TEST(audio_ima_block) {
    // Handgerechneter Block nach der IMA-Empfehlung: Start 0, Index 0, Halbbytes 7, 7, F, 0.
    const uint8_t block[] = {0, 0, 0, 0, 0x77, 0x0f};
    std::vector<int16_t> out;
    decode_ima_block(ByteView(block, sizeof(block)), 1, 5, out);
    check(out == std::vector<int16_t>({0, 11, 41, -22, -13}), "IMA-ADPCM-Block von Hand: 0, 11, 41, -22, -13");
    // Kaputte WAV wird abgelehnt.
    const uint8_t junk[] = {'R', 'I', 'F', 'F', 4, 0, 0, 0, 'W', 'A', 'V', 'E'};
    bool threw = false;
    try {
        WaveFile::parse(ByteView(junk, sizeof(junk)));
    } catch (const std::exception&) {
        threw = true;
    }
    check(threw, "WAV ohne fmt/data wird abgelehnt");
}

SACRED_TEST_DATA(audio_mp3_acm) {
    if (!acm_mp3_available()) {
        std::printf("     kein ACM-Codec für MPEG Layer-3 auf diesem Rechner: MP3-Stichproben übersprungen\n");
        check(true, "MP3 über ACM übersprungen (kein Codec)");
        return;
    }
    SoundPak snd(path_join(game_dir, "PAK/sound.pak"));
    // Stichprobe: jedes 50. MP3 und alle mit Nullbytes vor dem ersten Rahmen.
    std::vector<uint32_t> sample;
    uint32_t nth = 0;
    for (uint32_t id : snd.ids()) {
        if (snd.kind(id) != SoundKind::Mp3) continue;
        const std::vector<uint8_t> head = snd.pak().read(snd.pak().entry(id).offset, 4);
        if ((nth++ % 50) == 0 || head[0] == 0) sample.push_back(id);
    }
    // Belegt: diese 8 MP3 sind bytegleich (10.008 Bytes, 417 Nullbytes, dann 23 Rahmen LAME 3.92 mit
    // aufgefülltem Hauptteil) und dekodieren zu reiner Stille. Alle 8 haben Nullbytes vorn, sind also in der
    // Stichprobe.
    const uint32_t kSilentMp3[] = {17550, 17964, 19000, 19078, 19079, 19162, 19353, 20549};
    uint32_t ok = 0, silent = 0, silent_known = 0, failed = 0;
    int64_t min_diff = INT64_MAX, max_diff = INT64_MIN;
    const auto t0 = std::chrono::steady_clock::now();
    double decoded_secs = 0;
    for (uint32_t id : sample) {
        try {
            const std::vector<uint8_t> raw = snd.read(id);
            const ByteView v(raw.data(), raw.size());
            const ptrdiff_t first = find_first_mp3_frame(v);
            const uint32_t frames = count_mp3_frames(v, size_t(first));
            const auto clip = decode_mp3(v);
            if (!clip || clip->rate != 44100 || clip->channels != 1) {
                ++failed;
                continue;
            }
            const int64_t diff = int64_t(clip->frames()) - int64_t(frames) * Mp3Header::kSamplesPerFrame;
            min_diff = (std::min)(min_diff, diff);
            max_diff = (std::max)(max_diff, diff);
            decoded_secs += clip->seconds();
            if (peak_of(clip->samples) < 64) {
                ++silent;
                if (std::find(std::begin(kSilentMp3), std::end(kSilentMp3), id) != std::end(kSilentMp3))
                    ++silent_known;
                else
                    std::printf("     Ton %u: still (Spitze %d)\n", id, peak_of(clip->samples));
            }
            if (std::abs(diff) <= int64_t(2) * Mp3Header::kSamplesPerFrame) ++ok;
        } catch (const std::exception& e) {
            if (failed < 5) std::printf("     Ton %u: %s\n", id, e.what());
            ++failed;
        }
    }
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("     %zu MP3 dekodiert (%.0f s Ton in %.2f s); Länge minus Rahmen x 1.152: %lld bis %lld; %u still\n",
                sample.size(), decoded_secs, secs, (long long)min_diff, (long long)max_diff, silent);
    check(failed == 0,
          fmt("Stichprobe von %zu MP3 über ACM dekodiert, mono 44.100 Hz (%u Fehler)", sample.size(), failed));
    check(ok == sample.size(), "Länge je MP3 = Rahmen x 1.152 Zeitpunkte, höchstens 2 Rahmen Abweichung");
    check(silent == 8 && silent_known == 8,
          "still sind nur die 8 bytegleichen Platzhalter (LAME 3.92, 23 Rahmen digitale Stille), alle übrigen hörbar");
}

SACRED_TEST_DATA(audio_music_files) {
    // Alle Musikdateien: erster Rahmen, Rahmenkette bis zum Ende, Zuordnung zur Musiktabelle.
    std::vector<std::string> files;
    for (const std::string& name : re::list_dir(re::native_path(path_join(game_dir, "mp3")), kOnlyFiles))
        if (name.size() > 4 && _stricmp(name.c_str() + name.size() - 4, ".mp3") == 0) files.push_back(name);
    uint32_t lead_zero_frame = 0, lead_other = 0, direct = 0, broken = 0, in_table = 0, tail_nonzero = 0;
    double total = 0;
    for (const std::string& name : files) {
        const std::vector<uint8_t> raw = read_file(path_join(game_dir, "mp3/" + name));
        const ByteView v(raw.data(), raw.size());
        const ptrdiff_t first = find_first_mp3_frame(v);
        if (first < 0) {
            ++broken;
            continue;
        }
        Mp3Header h;
        parse_mp3_header(raw.data() + first, raw.size() - size_t(first), h);
        if (first == 0)
            ++direct;
        else if (std::all_of(raw.begin(), raw.begin() + first, [](uint8_t b) { return b == 0; }) &&
                 uint32_t(first) == h.frame_bytes)
            ++lead_zero_frame;
        else
            ++lead_other;
        size_t trailing = 0;
        const uint32_t frames = count_mp3_frames(v, size_t(first), &trailing);
        if (trailing) ++tail_nonzero;
        total += double(frames) * Mp3Header::kSamplesPerFrame / h.rate;
        if (music_id(name)) ++in_table;
    }
    std::printf(
        "     %zu Dateien, %.0f s: %u direkt, %u mit einem Rahmen Nullen, %u mit anderem Vorspann, %u mit Rest am "
        "Ende\n",
        files.size(), total, direct, lead_zero_frame, lead_other, tail_nonzero);
    check(files.size() == 173 && broken == 0, "173 Musikdateien, alle mit gültigem ersten Rahmen");
    check(direct == 19 && lead_zero_frame == 152 && lead_other == 2,
          "19 beginnen mit dem Sync-Wort, 152 mit einem Rahmen voller Nullen, 2 mit anderem Vorspann");
    check(in_table == 171 && music_table_size() == 171,
          "171 Dateien in der Musiktabelle (ohne ATMOSPOT_WATERFALL, "
          "ATMO_VILLAGE_SIEGE_MILITARY)");
    uint32_t table_files = 0;
    for (uint32_t id = kFirstMusicId; id <= kLastMusicId; ++id)
        if (music_name(id) && file_exists(path_join(game_dir, music_path(id)))) ++table_files;
    check(table_files == 171, "jede Kennung der Musiktabelle hat ihre Datei unter mp3/");

    if (!acm_mp3_available()) {
        std::printf("     kein ACM-Codec für MPEG Layer-3: Musikstrom übersprungen\n");
        return;
    }
    // Strom: MUSIC_WOOD01 (Nullrahmen davor), JINGLE_FIGHT_EASY14 (Rest der vorigen Datei davor).
    for (const char* name : {"MUSIC_WOOD01", "JINGLE_FIGHT_EASY14", "ATMO_WOOD"}) {
        Mp3FileStream s(path_join(game_dir, std::string("mp3/") + name + ".mp3"));
        std::vector<int16_t> a(44100 * 2 * size_t(s.channels())), b(a.size());
        const size_t got = s.read(a.data(), 44100 * 2);
        s.rewind();
        const size_t got2 = s.read(b.data(), 44100 * 2);
        check(got == 88200 && got2 == got && a == b && peak_of(a) > 256 && s.rate() == 44100,
              fmt("%s als Strom: 2 s gelesen, %u Kanäle, nicht still, nach Zurückspulen gleich", name,
                  unsigned(s.channels())));
    }
    // Ein ganzer Jingle bis zum Ende: Länge passt zur Rahmenzahl.
    {
        const std::string p = path_join(game_dir, "mp3/JINGLE_DANGER01.mp3");
        const std::vector<uint8_t> raw = read_file(p);
        const ByteView v(raw.data(), raw.size());
        const uint32_t frames = count_mp3_frames(v, size_t(find_first_mp3_frame(v)));
        Mp3FileStream s(p);
        std::vector<int16_t> buf(4096 * 2);
        uint64_t total_frames = 0;
        for (size_t n; (n = s.read(buf.data(), 4096)) > 0;) total_frames += n;
        const int64_t diff = int64_t(total_frames) - int64_t(frames) * Mp3Header::kSamplesPerFrame;
        check(std::abs(diff) <= int64_t(2) * Mp3Header::kSamplesPerFrame,
              fmt("JINGLE_DANGER01 ganz gestreamt: %llu Zeitpunkte für %u Rahmen", (unsigned long long)total_frames,
                  frames));
    }
}

SACRED_TEST_DATA(audio_profiles) {
    const std::string path = path_join(game_dir, "PAK/sndProfiles.pak");
    {
        // Rohaufbau: flags 35, size 184, Datensätze der Reihe nach, u32 1 und zehn Nullwörter.
        PakFile pak(path);
        uint32_t bad = 0, used = 0;
        for (uint32_t i = 0; i < pak.count(); ++i) {
            const PakEntry& e = pak.entry(i);
            if (e.flags != 35 || e.size != 184 || e.offset != PakFile::kHeaderSize + 8192u * 12 + i * 184) ++bad;
            const std::vector<uint8_t> r = pak.read(e.offset, 184);
            if (r[0] == 0) {
                if (std::any_of(r.begin(), r.end(), [](uint8_t b) { return b != 0; })) ++bad;
                continue;
            }
            ++used;
            const ByteView v(r.data(), r.size());
            if (v.read<uint32_t>(0x20) != 1) ++bad;
            for (size_t k = 0x24; k < 0x38; ++k)
                if (r[k]) ++bad;
        }
        check(pak.count() == 8192 && used == 175 && bad == 0 &&
                  pak.file_size() == PakFile::kHeaderSize + 8192ull * (12 + 184),
              "sndProfiles.pak: 8.192 Plätze x 184 Bytes, 175 belegt, Kopf jedes Datensatzes wie beschrieben");
    }
    SoundProfiles prof(path);
    SoundPak snd(path_join(game_dir, "PAK/sound.pak"));
    std::set<uint32_t> ids;
    uint32_t partial = 0, not_periodic = 0;
    for (const SoundProfile& p : prof.profiles()) {
        for (int g = 0; g < kProfileGroups; ++g) {
            if (p.group_empty(g)) continue;
            const auto& slots = p.ids[size_t(g)];
            if (std::find(slots.begin(), slots.end(), uint16_t(0)) != slots.end()) ++partial;
            const std::vector<uint16_t> var = p.variants(g);
            bool periodic = true;
            for (int s = 0; s < kProfileSlots; ++s)
                if (slots[size_t(s)] != var[size_t(s) % var.size()]) periodic = false;
            // Einzige Ausnahme (belegt): zombie02_snd (2017) Gruppe 1 = 11025 11025 11026 11027 11028 11025 11025
            // 11026, Variante 11025 steht vierfach.
            if (!periodic && !(p.index == 2017 && g == 1)) {
                ++not_periodic;
                std::printf("     Profil %u \"%s\" Gruppe %d: %u %u %u %u %u %u %u %u\n", p.index, p.name.c_str(), g,
                            slots[0], slots[1], slots[2], slots[3], slots[4], slots[5], slots[6], slots[7]);
            }
            for (uint16_t id : var) ids.insert(id);
        }
    }
    uint32_t in_pak = 0, in_pak_wav = 0, music = 0, music_files = 0;
    std::vector<uint32_t> missing;
    for (uint32_t id : ids) {
        if (snd.kind(id) != SoundKind::Empty) {
            ++in_pak;
            if (snd.kind(id) == SoundKind::Wave) ++in_pak_wav;
        } else if (music_name(id)) {
            ++music;
            if (file_exists(path_join(game_dir, music_path(id)))) ++music_files;
        } else {
            missing.push_back(id);
        }
    }
    std::printf("     %zu Profile, %zu Kennungen (%u bis %u): %u in sound.pak, %u Musik, %zu fehlen\n",
                prof.profiles().size(), ids.size(), *ids.begin(), *ids.rbegin(), in_pak, music, missing.size());
    check(prof.profiles().size() == 175 && ids.size() == 2355 && *ids.begin() == 100 && *ids.rbegin() == 21613,
          "175 Profile, 2.355 verschiedene Kennungen von 100 bis 21.613");
    check(partial == 0 && not_periodic == 0,
          "jede Gruppe leer oder voll, Varianten wiederholen sich der Reihe nach (außer zombie02_snd Gruppe 1)");
    check(in_pak == 2253 && in_pak_wav == 2253, "2.253 Kennungen liegen in sound.pak, alle WAV");
    check(music == 88 && music_files == 88, "88 Kennungen sind Musik, alle als Datei unter mp3/");
    bool thief = missing.size() == 14;
    for (uint32_t id : missing) thief = thief && id >= 11189 && id <= 11202;
    check(thief, "14 fehlen ganz: 11.189 bis 11.202 (THIEF_FLEE/FOLLOW aus soldier_snd)");

    const SoundProfile* m = prof.at(1);
    check(m && m->name == "music" && profile_kind(1) == ProfileKind::Music, "Platz 1 ist \"music\"");
    if (m) {
        const std::vector<uint16_t> peace = m->variants(0);
        check(peace.size() == 3 && std::string(music_name(peace[0])) == "MUSIC_WOOD01" &&
                  std::string(music_name(peace[2])) == "MUSIC_WOOD03",
              "music/PEACE: MUSIC_WOOD01 bis 03");
        check(std::string(music_name(m->pick(2, 3))) == "MUSIC_FIGHT04" &&
                  std::string(profile_group_name(ProfileKind::Music, 2)) == "FIGHT",
              "music/FIGHT Platz 3: MUSIC_FIGHT04");
    }
    const SoundProfile* steps = prof.find("footsteps_hero_male");
    check(steps && steps->index == 102 && steps->pick(1, 0) == 1020 && steps->pick(1, 3) == 1020 &&
              steps->pick(1, 9) == 1021 && std::string(profile_group_name(profile_kind(102), 1)) == "FOOTSTEP_GRASS",
          "footsteps_hero_male (102): FOOTSTEP_GRASS, Platz rand & 7 wählt 1020/1021/1022");
}

SACRED_TEST(audio_mp3_reset_unopened) {
    Mp3Decoder d;
    check(!d.reset(), "reset ohne open meldet Fehler statt durch die Rate 0 zu teilen");
}

SACRED_TEST(audio_mixer) {
    {
        Mixer m(44100);
        const SoundHandle h = m.play(make_clip(44100, 1, {1000, 2000, -3000, 4000}));
        const auto out = render(m, 6);
        check(out == std::vector<int16_t>({1000, 1000, 2000, 2000, -3000, -3000, 4000, 4000, 0, 0, 0, 0}) &&
                  !m.playing(h) && m.voice_count() == 0,
              "Mischer: mono Ton auf beide Seiten, danach still und beendet");
    }
    {
        Mixer m(44100);
        m.play(make_clip(44100, 1, {1000, 2000}));
        m.play(make_clip(44100, 2, {100, -100, 200, -200}));
        check(render(m, 2) == std::vector<int16_t>({1100, 900, 2200, 1800}), "zwei Töne: Ausgabe = Summe");
    }
    {
        Mixer m(44100);
        const SoundHandle h = m.play(make_clip(44100, 1, {1000, 1000, 1000}), 1.0f, false, -1.0f);
        auto a = render(m, 1);
        m.set_pan(h, 0.5f);
        auto b = render(m, 1);
        m.set_volume(h, 0.25f);
        auto c = render(m, 1);
        check(a == std::vector<int16_t>({1000, 0}) && b == std::vector<int16_t>({500, 1000}) &&
                  c == std::vector<int16_t>({125, 250}),
              "Panorama links / halb rechts, Lautstärke 0,25");
        m.set_gains(h, miles_gains(1.0f, 0.5f));
    }
    {
        Mixer m(44100);
        m.play(make_clip(22050, 1, {0, 1000, 2000, 3000}));
        const auto out = render(m, 10);
        std::vector<int16_t> left;
        for (size_t i = 0; i < out.size(); i += 2) left.push_back(out[i]);
        check(left == std::vector<int16_t>({0, 500, 1000, 1500, 2000, 2500, 3000, 3000, 0, 0}),
              "22.050 Hz auf 44.100 Hz linear umgerechnet, doppelt so lang");
    }
    {
        Mixer m(44100);
        const SoundHandle h = m.play(make_clip(44100, 1, {1, 2, 3}), 1.0f, true);
        const auto out = render(m, 7);
        std::vector<int16_t> left;
        for (size_t i = 0; i < out.size(); i += 2) left.push_back(out[i]);
        check(left == std::vector<int16_t>({1, 2, 3, 1, 2, 3, 1}) && m.playing(h), "Schleife nahtlos, läuft weiter");
        m.stop(h);
        check(!m.playing(h) && render(m, 1) == std::vector<int16_t>({0, 0}), "stop beendet sofort");
    }
    {
        Mixer m(44100);
        m.play(make_clip(44100, 1, {30000, -30000}));
        m.play(make_clip(44100, 1, {30000, -30000}));
        check(render(m, 2) == std::vector<int16_t>({32767, 32767, -32768, -32768}) && m.clipped() == 4,
              "Begrenzung auf 16 Bit, 4 begrenzte Werte gezählt");
        m.play(make_clip(44100, 1, {10000}));
        m.set_master_volume(0.5f);
        int pl = 0, pr = 0;
        m.take_peaks(pl, pr);
        check(render(m, 1) == std::vector<int16_t>({5000, 5000}), "Gesamtlautstärke 0,5");
        m.take_peaks(pl, pr);
        check(pl == 5000 && pr == 5000, "Spitzenpegel für die Anzeige");
    }
    {
        Mixer m(44100);
        auto loop = make_clip(44100, 1, {1});
        for (size_t i = 0; i + 1 < Mixer::kMaxVoices; ++i) m.play(loop, 0.0f, true);
        const SoundHandle once = m.play(make_clip(44100, 1, {1, 1}), 0.0f);
        const SoundHandle extra = m.play(loop, 0.0f, true);
        const SoundHandle refused = m.play(loop, 0.0f, true);
        check(extra != 0 && !m.playing(once) && refused == 0 && m.voice_count() == Mixer::kMaxVoices,
              "32 Stimmen: ein neuer Ton verdrängt den ältesten ohne Schleife, nur Schleifen: neuer bleibt stumm");
    }
    {
        Mixer m(44100);
        auto s = std::make_shared<CounterStream>(5000);
        const SoundHandle h = m.play_stream(s);
        std::vector<int16_t> left;
        for (int k = 0; k < 14; ++k) {
            const auto out = render(m, 441);
            for (size_t i = 0; i < out.size(); i += 2) left.push_back(out[i]);
        }
        bool ok = true;
        for (size_t i = 0; i < left.size(); ++i) ok = ok && left[i] == (i < 5000 ? int16_t(i) : 0);
        check(ok && !m.playing(h), "Strom: Zeitpunkte lückenlos in Stücken zu 441, danach beendet");
    }
    {
        Mixer m(44100);
        auto s = std::make_shared<CounterStream>(5000);
        const SoundHandle h = m.play_stream(s, 1.0f, true);
        std::vector<int16_t> left;
        for (int k = 0; k < 25; ++k) {
            const auto out = render(m, 441);
            for (size_t i = 0; i < out.size(); i += 2) left.push_back(out[i]);
        }
        bool ok = true;
        for (size_t i = 0; i < left.size(); ++i) ok = ok && left[i] == int16_t(i % 5000);
        check(ok && m.playing(h) && s->rewinds == 2, "Strom in Schleife: nahtlos zurückgespult (2 Durchläufe)");
    }
    {
        const ChannelGains mid = miles_gains(1.0f, 0.5f), half = miles_gains(0.5f, 0.5f),
                           left = miles_gains(1.0f, 0.0f);
        check(std::fabs(mid.left - 0.8122522f) < 1e-4f && std::fabs(mid.right - mid.left) < 1e-6f &&
                  std::fabs(half.left - 0.2559f) < 1e-3f && left.left == 1.0f && left.right == 0.0f,
              "Miles-Pegel: Mitte 0,8122, Lautstärke 0,5 in der Mitte 0,256, ganz links 1/0");
    }
    // Gerät ohne Ausgabe: der Faden mischt im Takt der Uhr weiter, Töne enden.
    {
        AudioDevice dev(nullptr, 44100, true);
        const SoundHandle h = dev.play(make_clip(44100, 1, std::vector<int16_t>(4410, 100)));
        const bool started = dev.mixer().playing(h);
        sleep_ms(400);
        check(!dev.has_output() && started && !dev.mixer().playing(h), "Gerät still: 0,1-s-Ton endet nach der Uhr");
    }
}

SACRED_TEST_DATA(audio_mixer_sound_pak) {
    // Echter Ton: gemischt = dekodierte Proben (mono 44.100 Hz, Lautstärke 1).
    {
        SoundPak snd(path_join(game_dir, "PAK/sound.pak"));
        const auto clip = snd.decode(1020);  // FOOTSTEP_HEROMALE_GRASS01 (Profil 102, Gruppe 1)
        Mixer m(44100);
        m.play(clip);
        const auto out = render(m, clip->frames());
        bool same = clip->channels == 1 && clip->rate == 44100;
        for (size_t i = 0; same && i < clip->frames(); ++i)
            same = out[i * 2] == clip->samples[i] && out[i * 2 + 1] == clip->samples[i];
        check(same, fmt("Ton 1020 (%.2f s) unverändert durch den Mischer", clip->seconds()));
    }
}
