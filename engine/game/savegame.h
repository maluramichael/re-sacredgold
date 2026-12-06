#pragma once
// Spielstand einer laufenden Sitzung (Schritt S7, docs/module-savegame.md): schreibt den veränderlichen Zustand von
// game::GameSession in einen Byte-Puffer und spielt ihn in eine frisch geladene Sitzung derselben Heldenwahl zurück.
// Eigenes, versioniertes Format ("RSG1"), kein Format des Originals. Ohne Windows-Header, ohne Datei: das Schreiben
// auf die Platte ist Sache des Aufrufers.
//
// Ablauf beim Laden: die neue Sitzung wird wie immer aus der Heldenwahl geladen (Spieldaten, Skriptbaum, Startskript,
// Sektoren um den Start); load_session_state ersetzt dann alles, was sich im Spiel verändert (Held, Inventar,
// Population mit ihren Kennungen, Kampf, Skriptzustand, Sektorläufer, Spielzeit). Der Puffer wird erst ganz gelesen
// und geprüft (Prüfsumme, Längen, Aufzählungen, Passung zur Sitzung); bei einem Fehler bleibt die Sitzung unberührt.
//
// Erweiterungen: Abschnitte mit unbekannter Kennung werden übersprungen oder, wenn der Aufrufer es verlangt, in
// "extra" zurückgegeben; so hängt das Paket interact seinen Zustand an (interact/interact_save.h).
#include <cstdint>
#include <string>
#include <vector>

#include "core/bytes.h"

namespace sacred::game {

class GameSession;

constexpr uint32_t save_tag(char a, char b, char c, char d) {
    return uint32_t(uint8_t(a)) | (uint32_t(uint8_t(b)) << 8) | (uint32_t(uint8_t(c)) << 16) |
           (uint32_t(uint8_t(d)) << 24);
}

constexpr uint32_t kSaveMagic = save_tag('R', 'S', 'G', '1');
constexpr uint32_t kSaveVersion = 1;

// Kopf für die Liste der Spielstände (ohne die Sitzung zu laden).
struct SaveHeader {
    bool valid = false;
    std::string error;       // bei !valid
    uint32_t version = 0;
    uint32_t hero_class = 0;  // Creature.pak-Kennung wie HeroChoice::hero_class
    uint32_t world_class = 0;
    bool underworld = false;  // Feldzug: false Ancaria, true Unterwelt
    int difficulty = 0;       // 0 Bronze ... 4 Niob
    uint32_t seed = 0;
    int level = 0;
    double play_time = 0;     // Spielzeit in Sekunden
    std::string name;
};

// Ein Abschnitt mit Kennung und Nutzlast (Erweiterungen anderer Pakete).
struct SaveSection {
    uint32_t tag = 0;
    std::vector<uint8_t> data;
};

// Liest nur den Kopf; prüft Kennung, Version und Länge, nicht die Prüfsumme.
SaveHeader read_save_header(ByteView data);

// Kopf, Länge und Prüfsumme, ohne eine Sitzung zu brauchen: leer, wenn der Spielstand heil ist, sonst die Meldung.
std::string verify_save(ByteView data);

// Nutzlast des ersten Abschnitts mit dieser Kennung (leer, wenn es keinen gibt oder der Aufbau nicht stimmt). Prüft
// die Prüfsumme nicht; load_session_state tut das. Damit lassen sich Erweiterungen vor dem Laden prüfen.
ByteView find_save_section(ByteView data, uint32_t tag);

// Schreibt den Zustand der geladenen Sitzung; extra: weitere Abschnitte (Kennungen der Pakete, nicht die des Kerns).
std::vector<uint8_t> save_session(const GameSession& s, const std::vector<SaveSection>& extra = {});

// Spielt den Zustand in eine frisch geladene Sitzung zurück (dieselbe Heldenwahl: Klasse, Feldzug, Schwierigkeit,
// Startwert). false mit deutscher Meldung in *error; die Sitzung bleibt dann unverändert. extra: unbekannte
// Abschnitte, die der Aufrufer weiter auswertet (nur bei Erfolg gefüllt).
bool load_session_state(GameSession& s, ByteView data, std::string* error, std::vector<SaveSection>* extra = nullptr);

}  // namespace sacred::game
