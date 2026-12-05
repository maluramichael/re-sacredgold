#pragma once
// Startposition des Helden aus dem Startskript seines Skriptbaums (Paket script, docs/module-script.md:
// Datensatz 45 StartPosition, "0B x, 0B y, optional 0B Ebene"). Führt StartCode.bin mit einem stillen Host aus,
// der nur die Startposition aufnimmt. Ohne Windows-Header.
#include <cstdint>
#include <string>

namespace sacred {
class Vfs;
}

namespace sacred::game {

struct StartPosition {
    bool found = false;
    int x = 0, y = 0, floor = 0;
    double seconds = 0;  // Laufzeit des Startskripts
};

// tree_dir: Verzeichnis des Skriptbaums, z. B. <spiel>/bin/TYPE_NPC_SERAPHIM.
StartPosition read_start_position(const std::string& tree_dir);

// Held aus seiner Vorlage Templates/Hero0<n>.ptx (Hero01 ist die Seraphim): Klasse (= Kreaturtyp,
// docs/module-gamedata.md), Laufen aus Creature.pak +0x28, GameSpeed aus Balance.bin, daraus Tempo und Takt der
// Bewegung (game.h, HeroConfig).
struct HeroSetup {
    bool ok = false;
    uint32_t hero_class = 0;       // 1 Seraphim
    uint32_t run_table = 0;        // Creature.pak +0x28
    double game_speed = 1.25;      // Balance.bin GameSpeed
    double pace = 132;             // Takt (130 plus Itemwirkung 812 der Startklinge, docs/re/movement.md)
    double run_speed = 297;        // Welteinheiten je Sekunde
    double clip_rate = 1.65;
    std::string model = "SERAPHIM";  // Granny-Modell in models.pak
    std::string script_tree = "bin/TYPE_NPC_SERAPHIM";
};
HeroSetup load_hero_setup(const Vfs& vfs, int template_index);

}  // namespace sacred::game
