#include "game/original_export.h"

#include <algorithm>
#include <ctime>

#include "game/hero_character.h"
#include "game/session.h"
#include "script/interpreter.h"

namespace sacred::game {

OriginalSaveEdit make_original_edit(const GameSession& s, ByteView base, const std::string& name, int64_t unix_time,
                                    const Image& picture) {
    OriginalSaveEdit e;
    e.name = name;
    e.picture = picture;

    const time_t tt = time_t(unix_time);
    tm lt = {};
    localtime_s(&lt, &tt);
    e.written = OriginalSaveDate{lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday, lt.tm_hour, lt.tm_min, lt.tm_sec};

    // Uhr: die Sitzung beginnt um 08:00 und zählt 24 Spielsekunden je Sekunde (wie original_load.cpp); Tag, Monat und
    // Jahr bleiben die des Grundstands.
    OriginalGameDate cal = read_original_save_info(base).calendar;
    const int64_t minutes = (480 + int64_t(s.time() * 24.0 / 60.0)) % 1440;
    cal.hour = int(minutes / 60);
    cal.minute = int(minutes % 60);
    e.calendar = cal;

    const Hero& h = s.game().hero();
    e.hero.x = h.x;
    e.hero.y = h.y;
    e.hero.floor = h.floor;
    e.hero.dir_x = h.dir_x;
    e.hero.dir_y = h.dir_y;
    if (const SectorKey* k = s.store().archive().find(h.cell_x() >> 6, h.cell_y() >> 6)) e.hero.sector = k->id;

    if (s.has_character()) {
        const HeroCharacter& c = s.character();
        e.hero.health = c.health();
        e.hero.max_health = c.max_health();
        e.hero.level = c.level();
        e.hero.experience = c.experience();
        e.hero.gold = c.inventory().gold();
        e.hero.attribute_points = c.attribute_points();
        e.hero.skill_points = c.skill_points();
        e.hero.skills_to_learn = c.skills_to_learn();
        std::array<uint8_t, 6> spent{};
        for (size_t i = 0; i < spent.size(); ++i) spent[i] = uint8_t(std::clamp(c.sheet().stats.spent[i], 0, 255));
        e.hero.attribute_spent = spent;
    }

    for (const script::ScriptVariable& v : s.interpreter().variables()) e.variables[v.name] = v.value;
    const script::Interpreter::StateSnapshot snap = s.interpreter().snapshot();
    for (size_t i = 0; i < snap.quest_flags.size(); ++i) e.quest_flags.push_back({uint32_t(i), snap.quest_flags[i]});
    for (size_t i = 0; i < snap.done.size(); ++i)
        if (snap.done[i]) e.functions_done.push_back(uint32_t(i));

    // Aufgedeckte Karte nach Sektorkennung (die Engine führt sie nach Rasterstelle, y * 100 + x).
    for (const auto& [key, sector] : s.explored().sectors()) {
        const SectorKey* k = s.store().archive().find(key % 100, key / 100);
        if (!k) continue;
        OriginalSectorMap m;
        m.id = k->id;
        m.entered = sector.entered;
        m.bits = sector.bits;
        e.maps.push_back(m);
    }
    return e;
}

}  // namespace sacred::game
