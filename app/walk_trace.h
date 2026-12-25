#pragma once
// Testskript-Befehl trace: Lage und Gang des Helden (und der Kreaturen eines Typs) in eine Textdatei, je Änderung eine
// Zeile im Format der S8-Messung am Original (docs/module-game.md), damit Läufe der Engine und des Originals gleich
// ausgewertet werden.
#include <cstdint>
#include <cstdio>
#include <map>
#include <memory>
#include <string>

#include "game/session.h"

namespace sacred {

class WalkTrace {
public:
    // type < 0: nur der Held. false, wenn die Datei nicht aufgeht.
    bool open(const std::string& path, int type);
    void close();
    bool on() const { return file_ != nullptr; }
    void frame(game::GameSession& s, int64_t ms, int weapon_class, double cam_x, double cam_y);

private:
    void line(int64_t ms, uint32_t id, const std::string& text);

    std::unique_ptr<std::FILE, int (*)(std::FILE*)> file_{nullptr, &std::fclose};
    int type_ = -1;
    int64_t frames_ = 0;
    std::map<uint32_t, std::string> last_;
};

}  // namespace sacred
