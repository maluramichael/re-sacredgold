#pragma once
// Spielstände der Anwendung (wie net_play für den Mehrspieler): verbindet die Dateien (flow/save_store.h), den Zustand
// der Sitzung (game/savegame.h, interact/interact_save.h) und das Fenster der Spielstände (ui/frontend.h). Dateien im
// Ordner save neben der Exe. Die Übergänge des Ablaufs (Laden anstoßen, Hauptmenü) bleiben bei der Sitzung.
// Dazu die Spielstände des Originals (Save/GAMEnn.PAK im Spielordner, gamedata/original_save.h): sie stehen in der
// Liste mit, werden nur gelesen und beim Laden auf die Sitzung angewendet (game/original_load.h).
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "flow/save_store.h"
#include "game/session.h"
#include "gamedata/original_save.h"
#include "hud/achievement_toast.h"
#include "ui/frontend.h"

namespace sacred {

namespace interact {
class Interaction;
}

// Why the last save() wrote nothing.
struct SaveFailure {
    enum class Why : uint8_t { NoSession, NoFreeSlot, Write };
    Why why = Why::Write;
    int error = 0;  // errno of a failed write, 0 unknown
};

// The message for the player (the toast of the achievements shows it).
hud::Toast save_failure_toast(const SaveFailure& f, bool german);

class SavePlay {
public:
    SavePlay();

    // Liste für das Fenster der Spielstände (Name, Dateiname, Datumszeile, Bild).
    std::vector<SaveInfo> list(const Frontend& fe) const;
    // Eigener Ordner statt save neben der Exe (Autopilot).
    void set_dir(std::string dir) { store_ = SaveStore(std::move(dir)); }
    // Ordner der Spielstände des Originals; ohne Aufruf werden keine gezeigt.
    void set_original_dir(std::string dir) { original_dir_ = std::move(dir); }
    // Spielbild für den nächsten Spielstand (flow/save_store.h).
    SavePicture& picture() { return picture_; }
    // Neben jedem eigenen Spielstand einen im Format des Originals schreiben (save/original/GAMEnn.PAK, Einstellung
    // export_original_saves). Das geht nur, solange die Sitzung aus einem Stand des Originals geladen wurde: dessen
    // Bytes sind der Grundstand (gamedata/original_save_write.h). Nie in den Ordner Save des Spiels: wer einen Stand
    // dort haben will, kopiert ihn selbst.
    void set_export(bool on) { export_ = on; }
    std::string export_dir() const;
    // Eine andere Sitzung beginnt (neues Spiel, eigener Stand): der Grundstand gehört zur alten. Ein Stand des
    // Originals, der gerade geladen werden soll, behält ihn.
    void leave_session() {
        if (!original_) base_.clear();
    }
    // slot -1: erster freier Platz. Ohne geladene Sitzung passiert nichts. Stände des Originals werden nie
    // geschrieben oder gelöscht. true: die Datei steht.
    bool save(int slot, const std::string& name, const game::GameSession* s, interact::Interaction* in);
    // The slot the next auto-save of this session's hero takes (flow/autosave.h), count slots per hero.
    int auto_slot(const game::GameSession& s, int count) const;
    // The failure of the last save() that wrote nothing, once.
    std::optional<SaveFailure> take_failure() { return std::exchange(failure_, std::nullopt); }
    // Zahl der geschriebenen Stände seit dem Start: der Auto-Save setzt seinen Zeitgeber nach jeder anderen zurück.
    unsigned writes() const { return writes_; }
    void erase(int slot);
    // Liest den Spielstand und merkt ihn zum Zurückspielen; hero bekommt die Wahl, mit der die Sitzung zu laden ist.
    bool begin_load(int slot, game::HeroChoice* hero);
    bool pending() const { return !pending_.empty() || original_ != nullptr; }
    void cancel_pending() { pending_.clear(), original_.reset(); }  // das Laden der Sitzung ist gescheitert
    uint32_t pending_seed() const { return seed_; }
    // Nach dem Laden der Sitzung: Zustand zurückspielen. false bei Fehler (Meldung im Log); danach ist nichts offen.
    bool apply_pending(game::GameSession& s, interact::Interaction& in);

private:
    bool begin_load_original(int number, game::HeroChoice* hero);
    void export_original(int slot, const std::string& name, int64_t time, const game::GameSession& s);

    unsigned writes_ = 0;
    std::optional<SaveFailure> failure_;
    bool export_ = true;
    std::vector<uint8_t> base_;  // Datei des Originals, aus der die laufende Sitzung geladen wurde
    SaveStore store_;
    std::string original_dir_;
    std::unique_ptr<OriginalSave> original_;  // gemerkter Stand des Originals
    SavePicture picture_;
    std::vector<uint8_t> pending_;
    uint32_t seed_ = 1;
};

}  // namespace sacred
