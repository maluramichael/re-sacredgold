#pragma once
// WAV-Einträge aus PAK/sound.pak (Kennung 32 im Verzeichnis, siehe sound_pak.h).
//
// Befund am Datensatz (alle 3.194 WAV der GOG 2.28, gezählt in tests/test_audio.cpp, deckt sich mit
// OpenSacred docs/02-data-formats.md §10.2): RIFF/WAVE, RIFF-Größe + 8 = Eintragsgröße, 1.825 PCM
// (16 Bit mono/stereo 44.100, 22.050 und 16.000 Hz, einmal 8 Bit 11.025 Hz) und 1.369 IMA-ADPCM
// (Formatkennung 0x11, 4 Bit, Blockgröße 256, 512, 1.024 oder 2.048). Außer "fmt " und "data" kommen
// "fact", "PAD ", "LIST", "INFO" (auf oberster Ebene), "smpl" und "inst" vor; unbekannte Blöcke werden
// übersprungen. Bei IMA-ADPCM ist die Länge von "data" immer ein Vielfaches der Blockgröße, der letzte
// Block ist aufgefüllt; "fact" nennt dann die echte Zahl der Abtastwerte (1.328 Einträge kürzer als die
// Blöcke, 17 gleich, 24 ohne "fact").
//
// Aufbau RIFF/WAVE nach der öffentlichen Microsoft-Beschreibung (Multimedia Programming Interface and Data
// Specifications 1.0, 1991), IMA-ADPCM nach "Recommended Practices for Enhancing Digital Audio Compatibility
// in Multimedia Systems" (IMA, 1992) und der Microsoft-Ablage für WAVE_FORMAT_IMA_ADPCM (Multimedia
// Standards Update, 1994): je Block und Kanal ein Kopf aus i16 Startwert, u8 Schrittindex, u8 Reserve,
// danach 4-Bit-Werte, unteres Halbbyte zuerst, bei stereo abwechselnd 4 Bytes links und 4 Bytes rechts.
// Eigene Umsetzung.
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "core/bytes.h"

namespace sacred {

constexpr uint16_t kWaveFormatPcm = 1;
constexpr uint16_t kWaveFormatImaAdpcm = 0x11;

// Sicht auf eine WAV-Datei (keine Kopie der Daten).
struct WaveFile {
    uint16_t format = 0;  // kWaveFormatPcm oder kWaveFormatImaAdpcm
    uint16_t channels = 0;
    uint32_t rate = 0;
    uint16_t bits = 0;            // 8/16 bei PCM, 4 bei IMA-ADPCM
    uint16_t block_align = 0;
    uint16_t samples_per_block = 0;  // nur IMA-ADPCM (aus dem Zusatzfeld von "fmt ")
    int64_t fact_frames = -1;        // Inhalt von "fact", -1 wenn der Block fehlt
    ByteView data;                   // Inhalt von "data"
    std::vector<std::string> chunks;  // Blocknamen in Dateireihenfolge

    // Zahl der Abtastzeitpunkte nach dem Entpacken.
    uint32_t frames() const;
    double seconds() const { return rate ? double(frames()) / rate : 0.0; }

    // Wirft std::runtime_error bei allem außer PCM 8/16 Bit und IMA-ADPCM 4 Bit mit 1 oder 2 Kanälen.
    static WaveFile parse(ByteView riff);
};

// Proben als 16 Bit mit Vorzeichen, verschränkt (L R L R bei stereo). So mischt der Mischer.
struct SoundClip {
    uint32_t rate = 0;
    uint16_t channels = 0;
    std::vector<int16_t> samples;

    size_t frames() const { return channels ? samples.size() / channels : 0; }
    double seconds() const { return rate ? double(frames()) / rate : 0.0; }
};

// Entpackt PCM oder IMA-ADPCM nach 16 Bit.
std::shared_ptr<SoundClip> decode_wave(const WaveFile& wave);

// Ein IMA-ADPCM-Block (block_align Bytes, auch kürzer am Ende) nach 16 Bit; hängt an out an.
void decode_ima_block(ByteView block, uint16_t channels, uint32_t frames, std::vector<int16_t>& out);

// Baut eine WAV-Datei (PCM 16 Bit) aus verschränkten Proben, z. B. für Prüfdateien nach .local/.
std::vector<uint8_t> encode_wav(const int16_t* samples, size_t frames, uint16_t channels, uint32_t rate);

}  // namespace sacred
