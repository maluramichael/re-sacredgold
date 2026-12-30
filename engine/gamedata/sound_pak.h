#pragma once
// PAK/sound.pak: alle Geräusche und Sprachaufnahmen, Kennung = Verzeichnisplatz.
//
// Aufbau (belegt am Datensatz GOG 2.28 durch tests/test_audio.cpp, Formatwissen aus OpenSacred
// docs/02-data-formats.md §10.2 und openheilig formats/pak-containers.md): gemeinsamer PAK-Container
// (assets/pak.h) mit Kennung "SND", Version 1, 50.000 Verzeichnisplätzen. 6.598 sind belegt (Kennungen
// 2 bis 21.616), die übrigen 43.402 sind ganz null. Die Daten liegen lückenlos ab 600.256 (= 0x100 +
// 50.000 x 12) bis zum Dateiende, size ist die Länge auf der Platte.
//   flags 32: RIFF/WAVE (3.194), PCM oder IMA-ADPCM, siehe wave.h
//   flags 33: MP3 ohne Container (3.404), siehe mp3.h
// Andere Werte kommen nicht vor (belegt). openheilig nennt für Kennung 33 Ogg Vorbis; das gilt für die
// Linux-Fassung, nicht für GOG 2.28 (belegt: alle 3.404 sind MPEG-1 Layer III, keiner beginnt mit "OggS").
// Das Original hält eine Datei offen und liest Töne bei Bedarf (OpenSacred §10.2 nach sacred-bild);
// hier ebenso über RandomAccessFile.
//
// Mods (mods/mod_set.h): sounds/<nummer>.wav oder .mp3 im aktiven ModSet ersetzt den Eintrag dieser Nummer
// (auch einen leeren Platz innerhalb der 50.000); kind(), ids(), read() und decode() sehen den Ersatz.
// Ein ID3v2-Kopf vor MP3-Daten wird abgeschnitten.
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "assets/pak.h"

namespace sacred {

struct SoundClip;

enum class SoundKind : uint8_t { Empty, Wave, Mp3, Unknown };

constexpr uint32_t kSoundFlagWave = 32;
constexpr uint32_t kSoundFlagMp3 = 33;

class SoundPak {
public:
    explicit SoundPak(const std::string& path);

    const PakFile& pak() const { return pak_; }
    uint32_t count() const { return pak_.count(); }
    SoundKind kind(uint32_t id) const;
    // Belegte Kennungen aufsteigend.
    const std::vector<uint32_t>& ids() const { return ids_; }

    // Rohdaten eines Eintrags (leer bei unbelegtem Platz). Nicht fadensicher (eine offene Datei).
    std::vector<uint8_t> read(uint32_t id) const;
    // Dekodiert WAV (eigener Dekoder) oder MP3 (ACM). nullptr bei leerem Platz oder ohne MP3-Codec;
    // wirft std::runtime_error bei kaputten Daten.
    std::shared_ptr<SoundClip> decode(uint32_t id) const;

    bool replaced(uint32_t id) const { return loose_.find(id) != loose_.end(); }

private:
    struct Loose {
        std::string path;
        bool mp3 = false;
    };
    PakFile pak_;
    std::vector<uint32_t> ids_;
    std::map<uint32_t, Loose> loose_;  // Nummer -> Ersatz aus einem Mod
};

}  // namespace sacred
