// Flight of the Daemon (art 1094, engine/game/arts_flight.cpp): which cells she may cross, how the flight ends, and the
// quest that needs it, Pirate Treasure (9513).
#include <climits>
#include <deque>

#include "art_fixture.h"
#include "game/save_io.h"
#include "game/savegame.h"
#include "interact/triggers.h"
#include "re/inflate.h"
#include "script/interpreter.h"

namespace {

constexpr int kDaemon = 9;
constexpr int kTreasureQuest = 9513;
constexpr uint16_t kFlight = 1094;
constexpr game::CellPos kHarbour{3165, 4505, 0};       // Pirate Island, before the house of the quest giver
constexpr game::CellPos kIslandCave{2919, 4752, 0};    // Treasure Island, tp_SCHATZSUCHE_rein
constexpr game::CellPos kFirstCave{5234, 6297, 0};     // where it leads
constexpr game::CellPos kFirstCaveEnd{5061, 6319, 0};  // tp_SCHATZSUCHE2_rein
constexpr game::CellPos kSecondCave{5302, 6056, 0};
constexpr game::CellPos kChest{5141, 6047, 0};

struct Box {
    int x0, y0, x1, y1;
    bool flying;
};
constexpr Box kSea{2740, 4430, 3400, 5000, false};  // Pirate Island, Treasure Island and the water between them
constexpr Box kSeaFlying{2740, 4430, 3400, 5000, true};
constexpr Box kCaves{5040, 6000, 5320, 6330, false};
constexpr bool kFlying = true, kSyncSectors = true, kUnderworld = true;

// The way with the least water, empty without one.
std::vector<game::CellPos> route(game::Terrain& t, const Box& b, const game::CellPos& from, const game::CellPos& to) {
    const int w = b.x1 - b.x0;
    const size_t n = size_t(w) * size_t(b.y1 - b.y0);
    const auto at = [&](const game::CellPos& c) { return size_t(c.y - b.y0) * size_t(w) + size_t(c.x - b.x0); };
    std::vector<int> cost(n, INT_MAX);
    std::vector<game::CellPos> before(n);
    std::deque<game::CellPos> open{from};
    cost[at(from)] = 0;
    while (!open.empty()) {
        const game::CellPos c = open.front();
        open.pop_front();
        static constexpr int kStep[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        for (const auto& d : kStep) {
            const game::CellPos next{c.x + d[0], c.y + d[1], 0};
            if (next.x < b.x0 || next.y < b.y0 || next.x >= b.x1 || next.y >= b.y1) continue;
            const int step = t.walkable(next.x, next.y, 0) ? 0 : 1;
            if (step && !t.passable(next.x, next.y, 0, b.flying)) continue;
            if (cost[at(c)] + step >= cost[at(next)]) continue;
            cost[at(next)] = cost[at(c)] + step;
            before[at(next)] = c;
            if (step)
                open.push_back(next);
            else
                open.push_front(next);
        }
    }
    std::vector<game::CellPos> way;
    if (cost[at(to)] == INT_MAX) return way;
    for (game::CellPos c = to; c != from; c = before[at(c)]) way.push_back(c);
    std::reverse(way.begin(), way.end());
    return way;
}

int gap(const game::CellPos& a, const game::CellPos& b) {
    return (std::max)(std::abs(a.x - b.x), std::abs(a.y - b.y));
}

std::string cell_text(const game::CellPos& c) {
    return std::to_string(c.x) + "," + std::to_string(c.y);
}

struct Flyer {
    ArtFixture f;
    explicit Flyer(const std::string& dir) : f(dir, kDaemon, kSyncSectors, kUnderworld) {
        f.arts().learn_all();
        close_windows();
    }
    game::Terrain& terrain() const { return f.s->terrain(); }
    void close_windows() {
        for (int i = 0; i < 10 && f.in->window_open(); ++i) {
            f.in->choose(0);
            f.run(0.1);
        }
    }
    void stand(const game::CellPos& c) {
        f.s->game().place_hero(c);
        f.clear();
    }
    bool take_off() { return started(f.make(kFlight, 0)) && f.arts().effect_left(kFlight) > 0; }
    // Follows the way in short walks like a player who clicks ahead, and takes off where the ground ends. Stops when
    // she leaves the way by a teleport or stands at its end.
    bool follow(const std::vector<game::CellPos>& way) {
        size_t i = 0;
        double idle = 0;
        while (idle < 5.0) {
            const game::CellPos at = f.hero().cell();
            const size_t was = i;
            for (size_t k = i; k < way.size() && k < i + 40; ++k)
                if (gap(way[k], at) <= 1) i = k;
            if (!way.empty() && gap(way[i], at) > 40) return true;
            if (i + 1 >= way.size()) {  // the last step, onto a trigger area perhaps
                if (!way.empty()) f.s->game().walk_to_cell(way.back());
                f.run(1.0);
                return true;
            }
            idle = i > was ? 0 : idle + 0.2;
            const size_t ahead = (std::min)(way.size() - 1, i + 10);
            for (size_t k = i; k <= ahead; ++k)
                if (!terrain().walkable(way[k].x, way[k].y, 0) && !f.s->game().flying() && !take_off()) return false;
            f.s->game().walk_to_cell(way[ahead]);
            f.run(0.2);
            close_windows();
        }
        return false;
    }
    // A cell of open water whose nearest ground is exactly rings away.
    game::CellPos water(int rings) const {
        for (int y = 4600; y < 4800; ++y)
            for (int x = 3000; x < 3100; ++x) {
                if (terrain().walkable(x, y, 0) || !terrain().passable(x, y, 0, kFlying)) continue;
                f.s->game().place_hero(game::CellPos{x, y, 0});
                if (f.s->game().nearest_ground(rings - 1).empty() && !f.s->game().nearest_ground(rings).empty())
                    return game::CellPos{x, y, 0};
            }
        return game::CellPos{};
    }
    void hover_at(const game::CellPos& c) const {
        f.s->game().stop();
        f.s->game().move_hero(game::cell_center_units(c.x), game::cell_center_units(c.y));
    }
};

// The save without one section, with its checksum (the last twelve bytes) made again.
std::vector<uint8_t> without_section(const std::vector<uint8_t>& save, uint32_t tag) {
    const ByteView body = game::find_save_section(ByteView(save.data(), save.size()), tag);
    const size_t from = size_t(body.data - save.data()) - 8;
    std::vector<uint8_t> out(save.begin(), save.begin() + std::ptrdiff_t(from));
    out.insert(out.end(), save.begin() + std::ptrdiff_t(from + 8 + body.size), save.end() - 4);
    const uint32_t crc = re::crc32(out.data(), out.size() - 8);
    for (int i = 0; i < 4; ++i) out.push_back(uint8_t(crc >> (8 * i)));
    return out;
}

}  // namespace

SACRED_TEST_DATA(daemon_flight_pirate_treasure) {
    Flyer d(game_dir);
    ArtFixture& f = d.f;
    script::Interpreter& it = f.s->interpreter();
    check(it.run_function("trigger9513"), "the quest is taken");
    d.stand(kHarbour);

    check(route(d.terrain(), kSea, kHarbour, kIslandCave).empty(), "on foot no way leads to Treasure Island");
    f.s->game().walk_to_cell(kIslandCave);
    f.run(20.0);
    check(d.terrain().walkable(f.hero().cell_x(), f.hero().cell_y(), 0) && f.hero().cell_x() > 3090,
          "without the form she stays on Pirate Island: " + cell_text(f.hero().cell()));

    d.stand(kHarbour);
    const std::vector<game::CellPos> sea = route(d.terrain(), kSeaFlying, kHarbour, kIslandCave);
    int water = 0;
    for (const game::CellPos& c : sea) water += d.terrain().walkable(c.x, c.y, 0) ? 0 : 1;
    check(water > 100, "in flight there is one, over " + std::to_string(water) + " cells of water");
    check(d.follow(sea) && gap(f.hero().cell(), kFirstCave) < 12,
          "she flies over and enters the cave: " + cell_text(f.hero().cell()));
    f.clear();
    check(
        d.follow(route(d.terrain(), kCaves, f.hero().cell(), kFirstCaveEnd)) && gap(f.hero().cell(), kSecondCave) < 12,
        "through the first cave: " + cell_text(f.hero().cell()));
    f.clear();

    uint32_t chest = 0;
    for (const game::WorldObject& o : f.s->population().objects())
        if (!o.gone && o.cx == kChest.x && o.cy == kChest.y) chest = o.id;
    check(chest != 0, "the chest stands at " + cell_text(kChest));
    game::CellPos front = kChest;
    for (const auto& o : {game::CellPos{0, 1}, {1, 0}, {0, -1}, {-1, 0}})
        if (d.terrain().walkable(kChest.x + o.x, kChest.y + o.y, 0)) front = {kChest.x + o.x, kChest.y + o.y, 0};
    check(d.follow(route(d.terrain(), kCaves, f.hero().cell(), front)), "through the second cave");
    check(!(it.quest_flags(kTreasureQuest) & script::kQuestFinished), "the quest is still open");
    check(f.in->click_object(chest), "a click on the chest");
    f.run(5.0);
    check((it.quest_flags(kTreasureQuest) & script::kQuestFinished) != 0, "the chest ends Pirate Treasure (9513)");
}

SACRED_TEST_DATA(daemon_flight_end) {
    Flyer d(game_dir);
    ArtFixture& f = d.f;

    // Over land nothing happens at the end.
    d.stand(kHarbour);
    check(d.take_off() && f.s->game().flying(), "she flies");
    const double seconds = f.arts().effect_left(kFlight);
    f.run(seconds + 0.2);
    check(!f.s->game().flying() && f.hero().cell() == kHarbour, "over land the flight just ends");

    // Water with ground five cells away: she is set down there.
    const game::CellPos near_shore = d.water(5);
    check(near_shore.x != 0, "water five cells from the shore: " + cell_text(near_shore));
    d.stand(kHarbour);
    check(d.take_off(), "off again");
    d.hover_at(near_shore);
    check(f.make(1097, 0) == game::ArtOrder::Refused, "no other form while she hovers over water");
    f.run(f.arts().effect_left(kFlight) + 0.2);
    check(!f.s->game().flying() && d.terrain().walkable(f.hero().cell_x(), f.hero().cell_y(), 0) &&
              gap(f.hero().cell(), near_shore) == 5,
          "she lands on the nearest ground: " + cell_text(f.hero().cell()));
    check(f.ch().health() == f.combat().hero_max_health(), "that costs no health");

    // Farther out the flight goes on, for a tenth of her health and one every half second.
    const game::CellPos far_out = d.water(9);
    check(far_out.x != 0, "water nine cells from the shore: " + cell_text(far_out));
    d.stand(kHarbour);
    f.combat().set_hero_protected(false);
    check(d.take_off(), "and again");
    d.hover_at(far_out);
    f.run(f.arts().effect_left(kFlight) + 0.1);
    const int health = f.ch().health();
    check(f.s->game().flying() && health == f.combat().hero_max_health(), "no land in reach: she stays in the air");
    f.run(1.0);
    const int lost = 2 * (health / 10 + 1);
    check(std::abs(health - f.ch().health() - lost) <= 2,
          "a second costs " + std::to_string(health - f.ch().health()) + " of " + std::to_string(health));
    f.run(5.0);
    check(f.combat().hero_dead() || f.combat().stats().hero_deaths == 1, "after five seconds she is dead");
    check(!f.s->game().flying(), "and no longer flies");
}

SACRED_TEST_DATA(daemon_flight_houses_steering_save) {
    Flyer d(game_dir);
    ArtFixture& f = d.f;
    const game::CellPos house{3153, 4501, 0};  // of the quest giver on Pirate Island
    d.stand(house);
    check(f.make(kFlight, 0) == game::ArtOrder::Refused, "she cannot take off in a house");

    d.stand(kHarbour);
    check(d.take_off(), "before the door she can");
    f.s->game().walk_to_cell(house);
    f.run(4.0);
    check(!f.s->game().flying(), "walking into the house ends the flight: " + cell_text(f.hero().cell()));

    // The held button needs no cell under the cursor.
    const game::CellPos start = d.water(5);
    d.stand(kHarbour);
    check(d.take_off(), "off once more");
    d.hover_at(start);
    for (int i = 0; i < 120; ++i) {
        f.s->game().steer(f.hero().x - 600, f.hero().y);
        f.run(kDt);
    }
    const game::CellPos at = f.hero().cell();
    check(gap(at, start) >= 5 && f.s->game().flying(), "the held button flies her over water: " + cell_text(at));

    d.hover_at(d.water(9));
    const std::vector<uint8_t> save = game::save_session(*f.s);
    ArtFixture g(game_dir, kDaemon, kSyncSectors, kUnderworld);
    std::string error;
    check(game::load_session_state(*g.s, ByteView(save.data(), save.size()), &error), "the save loads " + error);
    check(g.s->game().flying() && gap(g.hero().cell(), f.hero().cell()) == 0 && g.arts().effect_left(kFlight) > 0,
          "saved over water she keeps flying there: " + cell_text(g.hero().cell()));

    // A save without the running arts (an older one): she comes back on the nearest shore.
    ArtFixture older(game_dir, kDaemon, kSyncSectors, kUnderworld);
    const std::vector<uint8_t> bare = without_section(save, game::save_tag('A', 'R', 'T', 'R'));
    check(game::load_session_state(*older.s, ByteView(bare.data(), bare.size()), &error), "it loads " + error);
    const game::CellPos back = older.hero().cell();
    check(older.s->terrain().walkable(back.x, back.y, 0) && gap(back, f.hero().cell()) == 9,
          "without them she comes back on the nearest shore: " + cell_text(back));
}
