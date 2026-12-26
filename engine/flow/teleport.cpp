#include "flow/teleport.h"

#include <string>

#include "core/file.h"
#include "game/arts.h"
#include "game/combat.h"
#include "game/hero_character.h"
#include "game/start.h"
#include "rules/character.h"
#include "script/defpos.h"
#include "world/sectors.h"

namespace sacred::flow {
namespace {

constexpr uint32_t kHeroClasses[] = {1, 2, 3, 4, 5, 6, 8, 9};  // Creature.pak ids
constexpr int kTopLevel = 50;
constexpr uint32_t kGold = 1000000;

}  // namespace

std::vector<Place> load_places(const Vfs& vfs) {
    const SectorArchive archive(vfs.require("World/sectors.keyx"), vfs.require("World/sectors.wldx"));
    std::vector<SectorPoint> sectors;
    sectors.reserve(archive.count());
    for (uint32_t i = 0; i < archive.count(); ++i) {
        const SectorKey& k = archive.key(i);
        sectors.push_back({k.x, k.y, k.area});
    }
    std::vector<NamedPosition> positions;
    for (const uint32_t hero : kHeroClasses)
        for (const bool underworld : {false, true}) {
            const std::string path = vfs.find(game::hero_script_tree(hero, underworld) + "/DefPos.bin");
            if (path.empty()) continue;
            const std::vector<uint8_t> bytes = read_file(path);
            const script::DefPosFile file = script::parse_defpos(ByteView(bytes.data(), bytes.size()));
            for (const script::DefPosFile::Position& p : file.positions) positions.push_back({p.name, p.x, p.y});
        }
    return build_places(sectors, positions);
}

bool arrive(game::GameSession& s, int x, int y) {
    if (!free_spot([&s](int cx, int cy) { return s.terrain().walkable(cx, cy, 0); }, x, y)) return false;
    s.game().place_hero(game::CellPos{x, y, 0});
    return true;
}

void give_everything(game::GameSession& s) {
    if (!s.has_character() || !s.has_combat()) return;
    game::HeroCharacter& hero = s.character();
    s.combat().arts().learn_all();
    while (hero.level() < kTopLevel) {
        const uint32_t need = rules::experience_to_next_level(hero.experience());
        if (need == 0) break;
        s.combat().add_experience(need);
    }
    hero.inventory().add_gold(kGold);
    if (!s.combat().hero_dead()) s.combat().script_health(0, 100);
    s.mark_cheated();
}

}  // namespace sacred::flow
