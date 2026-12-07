#pragma once
// Startposition des Helden aus dem Startskript seines Skriptbaums (Paket script, docs/module-script.md:
// Datensatz 45 StartPosition, "0B x, 0B y, optional 0B Ebene"). Führt StartCode.bin mit einem stillen Host aus,
// der nur die Startposition aufnimmt. Ohne Windows-Header.
#include <cstdint>
#include <string>

namespace sacred {
class Vfs;
struct GameData;
}  // namespace sacred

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
    uint32_t hero_class = 0;   // 1 Seraphim
    uint32_t walk_table = 0;   // Creature.pak +0x26
    uint32_t run_table = 0;    // Creature.pak +0x28
    double game_speed = 1.25;  // Balance.bin GameSpeed
    double pace = 132;         // Takt (130 plus Itemwirkung 812 der Startklinge, docs/re/movement.md)
    double run_speed = 296;    // Welteinheiten je Sekunde (0x4F75F0, game/coords.h move_speed)
    double walk_speed = 115;
    double clip_rate = 1.65;
    std::string model = "SERAPHIM";  // Granny-Modell in models.pak
    std::string script_tree = "bin/TYPE_NPC_SERAPHIM";
};
HeroSetup load_hero_setup(const Vfs& vfs, int template_index);

// Skriptbaum einer Heldenklasse (Paket flow): bin/TYPE_NPC_<NAME> für den Ancaria-Feldzug, bin/Addon/TYPE_NPC_<NAME>
// für den Unterwelt-Feldzug (das Original lädt "Bin\NetScript%s" bzw. "bin\Addon\%s", OpenSacred docs/02 §7.2).
// Namen der Verzeichnisse belegt an der GOG-Fassung: 1 SERAPHIM, 2 GLADIATOR, 3 MAGICIAN, 4 DARKELVE, 5 ELVE,
// 6 VAMPIRELADY, 8 ZWERG, 9 DAEMONIN (alle acht in beiden Feldzügen vorhanden). Leer für unbekannte Klassen.
std::string hero_script_tree(uint32_t hero_class, bool underworld);
const char* hero_tree_name(uint32_t hero_class);

// Held einer Klasse aus den geladenen Spieldaten: Vorlage mit dieser Klasse (Templates/Hero0*.ptx), Laufen aus
// Creature.pak, Modell aus Items.pak Satz = Klasse (+0x37, belegt für alle acht in docs/module-ui.md), Skriptbaum
// nach hero_script_tree. Takt 132 wie bei der Seraphim (Startklinge mit Itemwirkung 812); für die anderen
// Klassen vermutet.
HeroSetup make_hero_setup(const sacred::GameData& gd, uint32_t hero_class, bool underworld);

}  // namespace sacred::game
