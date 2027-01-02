#pragma once
// Spielstände auf der Platte: Ordner mit GAMEnn.RSG, je Platz eine Datei (Platz 0 der Schnellspeicher, wie im Original
// GAME00.PAK). Die Dateien der Engine tragen eine andere Endung als die des Originals (GAMEnn.PAK), damit sich beide
// nicht überschreiben. Die Spielstände des Originals liest gamedata/original_save.h; hier nur ihre Plätze und Namen.
//
// Aufbau der Datei: "RSGF", u32 Version 1, i64 Zeitpunkt (Unix-Sekunden), u16 Länge und Name (UTF-8), u32 Länge und
// Bild (128 x 96 Pixel 0xAARRGGBB roh, Länge 0 ohne Bild), u32 Länge und Zustand (opak, game/savegame.h).
#include <cstdint>
#include <string>
#include <vector>

#include "core/image.h"
#include "flow/flow.h"

namespace sacred {

// Plätze der Liste ab kOriginalSaveSlots sind Spielstände des Originals: Platz - kOriginalSaveSlots ist die Nummer
// in GAMEnn.PAK (0 der Schnellspeicher, höchstens 511; OpenSacred saves.md "When it saves", 0x619B80).
constexpr int kOriginalSaveSlots = 1000;
constexpr int kOriginalSaveCount = 512;

// Eigene Plätze 0 bis 999. Platz 0 ist der Schnellspeicher, manuelle Stände und der erste freie Platz (free_slot)
// liegen in 1 bis 89, alles ab 90 gehört dem Auto-Save (flow/autosave.h): je Held seine eigenen Plätze.
constexpr int kAutoSaveFirstSlot = 90;
constexpr int kAutoSaveMaxSlots = 10;  // je Held; 90 bis 99 zuerst, dann ab 100

std::string original_save_name(int number);  // "GAME05.PAK"
// Nummern der vorhandenen GAMEnn.PAK im Ordner, aufsteigend.
std::vector<int> original_save_numbers(const std::string& dir);

struct SaveFileData {
    int slot = 0;
    std::string name;
    int64_t time = 0;  // Unix-Sekunden
    Image picture;     // 128 x 96, leer: keins
    std::vector<uint8_t> state;
    std::string hero;  // auto-save heads only (flow::auto_save_heads): whose it is, "" if the state does not say
};

class SaveStore {
public:
    explicit SaveStore(std::string dir) : dir_(std::move(dir)) {}
    const std::string& dir() const { return dir_; }

    static std::string file_name(int slot);  // "GAME05.RSG"
    // Alle lesbaren Dateien (Zustand nicht geladen, nur Kopf), nach Platz sortiert.
    std::vector<SaveFileData> list() const;
    // Erster freier Platz ab 1 unterhalb der Plätze des Auto-Saves (kAutoSaveFirstSlot), -1 wenn keiner.
    int free_slot() const;
    // error (optional): errno of the failed write, 0 if the system gave none.
    bool write(const SaveFileData& s, int* error = nullptr) const;
    bool read(int slot, SaveFileData* out) const;
    bool remove(int slot) const;

    // Bild auf 128 x 96 verkleinern (Mittelwert über die Quellpixel).
    static Image thumbnail(const Image& full);

private:
    std::string dir_;
};

// Das Bild für den nächsten Spielstand: höchstens einmal je Sekunde ein Spielbild, verkleinert. Nie ein Bild mit Menü
// darüber: begin_frame bekommt den Zustand, in dem das Bild gezeichnet wird. Der Zustand nach dem Zeichnen taugt dafür
// nicht, weil das Fenster der Spielstände noch im selben Bild, in dem es speichert, ins Spiel zurückschaltet. Das
// Original nimmt sein Bild entsprechend, bevor das Menü steht (OpenSacred menus.md, 0x6BBBD0, vermutet).
class SavePicture {
public:
    void begin_frame(flow::State drawn) { clean_ = drawn == flow::State::Playing; }
    bool wants(double now) const { return clean_ && now - time_ > 1.0; }
    // frame: das fertige Bild; ohne wants() bleibt das gemerkte stehen.
    void take(double now, const Image& frame);
    // Beim Sprung in eine andere Sitzung: das gemerkte Bild gehört zur alten.
    void forget();
    const Image& image() const { return image_; }  // 128 x 96, leer: keins

private:
    Image image_;
    double time_ = -10;
    bool clean_ = false;
};

}  // namespace sacred
