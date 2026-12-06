#pragma once
// Spielstände auf der Platte: Ordner mit GAMEnn.RSG, je Platz eine Datei (Platz 0 der Schnellspeicher, wie im Original
// GAME00.PAK). Die Dateien der Engine tragen eine andere Endung als die des Originals (GAMEnn.PAK), damit sich beide
// nicht überschreiben; das Format des Originals liest Paket savegame später.
//
// Aufbau der Datei: "RSGF", u32 Version 1, i64 Zeitpunkt (Unix-Sekunden), u16 Länge und Name (UTF-8), u32 Länge und
// Bild (128 x 96 Pixel 0xAARRGGBB roh, Länge 0 ohne Bild), u32 Länge und Zustand (opak, game/savegame.h).
#include <cstdint>
#include <string>
#include <vector>

#include "core/image.h"

namespace sacred {

struct SaveFileData {
    int slot = 0;
    std::string name;
    int64_t time = 0;      // Unix-Sekunden
    Image picture;         // 128 x 96, leer: keins
    std::vector<uint8_t> state;
};

class SaveStore {
public:
    explicit SaveStore(std::string dir) : dir_(std::move(dir)) {}
    const std::string& dir() const { return dir_; }

    static std::string file_name(int slot);  // "GAME05.RSG"
    // Alle lesbaren Dateien (Zustand nicht geladen, nur Kopf), nach Platz sortiert.
    std::vector<SaveFileData> list() const;
    // Erster freier Platz ab 1, -1 wenn keiner.
    int free_slot() const;
    bool write(const SaveFileData& s) const;
    bool read(int slot, SaveFileData* out) const;
    bool remove(int slot) const;

    // Bild auf 128 x 96 verkleinern (Mittelwert über die Quellpixel).
    static Image thumbnail(const Image& full);

private:
    std::string dir_;
};

}  // namespace sacred
