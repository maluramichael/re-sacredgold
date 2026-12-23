// The spells of the creatures (game/creature_spells.h, docs/combat/creature-spells.md, SAC-6008).
#include "art_fixture.h"
#include "game/creature_spells.h"
#include "game/savegame.h"

namespace {

constexpr bool kYes = true, kNo = false;

// A creature of the type at this level that does not die, six cells from the hero.
uint32_t caster(ArtFixture& f, int type, int level, int skip = 0) {
    const uint32_t id = f.goblin(6, skip, type);
    if (game::CreatureFight* fight = f.combat().ensure(id)) fight->level = fight->block.level = level;
    return id;
}

// Orders the cast at the hero.
void order(ArtFixture& f, uint32_t id, int spell) {
    f.combat().spells().start(*f.creature(id), *f.combat().ensure(id), spell, {f.hero().x, f.hero().y});
}

// Orders the cast and runs until the act and what it sends are over; the damage the hero took.
int64_t cast(ArtFixture& f, uint32_t id, int spell, double seconds = 1.5) {
    f.combat().script_health(0, 100);  // a hero near death would be saved, not damaged
    const int64_t before = f.combat().stats().damage_taken;
    order(f, id, spell);
    f.run(seconds);
    return f.combat().stats().damage_taken - before;
}

// The lightning of a goblin, which casts nothing by itself.
int64_t lightning(ArtFixture& f, int level, bool boss, bool champion) {
    f.clear();
    const uint32_t id = caster(f, 76, level);
    f.combat().ensure(id)->block.boss = boss;
    f.combat().ensure(id)->block.champion = champion;
    return cast(f, id, 13);
}

}  // namespace

// Without game data: who casts, the motion and the time of the act, the level.
SACRED_TEST(combat_creature_arts_tables) {
    using game::CasterKind;
    check(game::caster_kind(48) == CasterKind::Low && game::caster_kind(127) == CasterKind::Mage &&
              game::caster_kind(52) == CasterKind::Dragon && game::caster_kind(53) == CasterKind::BigDemon &&
              game::caster_kind(185) == CasterKind::Prince && game::caster_kind(76) == CasterKind::None,
          "casters by type");
    check(game::cast_share(5) == 0.66 && game::cast_share(70) == 0.95 && game::cast_slot(5, 48) == 155 &&
              game::cast_slot(26, 52) == 81 && game::cast_slot(13, 140) == 147,
          "share of the act and motion slot");
    for (const int spell : {43, 49, 50, 52, 53, 69, 70, 71, 72})
        check(rules::known_spell(spell) != nullptr, "record of spell " + std::to_string(spell));
}

// Caster, time of the act, level and damage by level, boss and champion.
SACRED_TEST_DATA(combat_creature_arts) {
    ArtFixture f(game_dir, 1);
    const rules::Balance& b = f.combat().balance();
    check(rules::npc_art_level(b, 20, kNo, kNo) == 5 && rules::npc_art_level(b, 20, kYes, kNo) == 7 &&
              rules::npc_art_level(b, 20, kNo, kYes) == 6,
          "spell level floor(L / 5) + 1, bosses and champions higher");

    // A magic skeleton casts its fireball by itself and keeps off.
    const uint32_t mage = caster(f, 48, 10);
    const game::CreatureFight* mf = f.combat().ensure(mage);
    bool seen = false;
    const int64_t before = f.combat().stats().damage_taken;
    for (int i = 0; i < 60 * 40 && !seen; ++i) {
        f.run(kDt);
        seen = mf->phase == game::CreatureFight::Phase::Strike && mf->cast.spell == 5;
    }
    check(seen, "the magic skeleton casts the fireball");
    check(std::fabs(mf->hit_at - 0.34 * mf->strike_len) < 1e-9, "it acts once 0.66 of the clip is left");
    f.run(4.0);
    check(f.combat().stats().damage_taken > before, "the fireball strikes the hero");

    const int64_t weak = lightning(f, 1, kNo, kNo), strong = lightning(f, 10, kNo, kNo);
    const int64_t boss = lightning(f, 10, kYes, kNo), champion = lightning(f, 10, kNo, kYes);
    check(weak > 0 && strong > weak && boss > strong && champion > strong,
          "damage " + std::to_string(weak) + " < " + std::to_string(strong) + " < boss " + std::to_string(boss) +
              ", champion " + std::to_string(champion));
}

// Stone holds the hero 3 s: no strike, no art.
SACRED_TEST_DATA(combat_creature_arts_hold) {
    ArtFixture f(game_dir, 1);
    const uint32_t stoner = caster(f, 76, 10);
    cast(f, stoner, 25);
    check(f.combat().spells().hero_held(), "stone holds");
    check(!f.combat().attack(stoner) && f.arts().make(13, stoner, 0, 0, 0) == game::ArtOrder::Refused,
          "orders are dropped while held");
    f.run(3.0);
    check(!f.combat().spells().hero_held(), "the stone ends after 3 s");
}

// The heal, the raising and the sprinters' aura.
SACRED_TEST_DATA(combat_creature_arts_support) {
    ArtFixture f(game_dir, 1);
    const uint32_t priest = caster(f, 76, 10), hurt = caster(f, 76, 5, 1);
    game::CreatureFight* hf = f.combat().ensure(hurt);
    hf->health = 1000;
    f.combat().ensure(priest)->cast.aid = hurt;
    cast(f, priest, 7);
    check(hf->health > 1000, "heal 7 helps the friend");
    f.run(0.5);
    f.combat().script_health(hurt, 0);
    f.run(3.0);
    check(hf->phase == game::CreatureFight::Phase::Dead, "the friend is dead");
    cast(f, priest, 43);
    check(hf->phase != game::CreatureFight::Phase::Dead && hf->health == hf->block.max_health && hf->raised,
          "43 raises it whole, without experience the next time");
    f.clear();

    const uint32_t leader = caster(f, 212, 5), sprinter = caster(f, 211, 5, 1);
    const float attack = f.combat().ensure(sprinter)->block.attack;
    order(f, leader, 72);
    for (int i = 0; i < 180; ++i) {  // the sprinter runs off: keep it beside its leader until the act
        game::Creature* sc = f.creature(sprinter);
        sc->x = f.creature(leader)->x + 100;
        sc->y = f.creature(leader)->y;
        f.run(kDt);
    }
    check(f.combat().ensure(sprinter)->block.attack > attack * 3 && f.combat().spells().boosted(leader),
          "72 strengthens the sprinter and marks the mage");
}

// The Dark Elf's 1046 turns creatures' spells aside; without it none is turned.
SACRED_TEST_DATA(combat_creature_arts_ward) {
    ArtFixture f(game_dir, 4);
    check(!f.arts().turns_spell(1, 10), "no ward, nothing turned");
    f.arts().learn_all();
    f.make(1046, 0);
    int turned = 0;
    for (int i = 0; i < 200; ++i) turned += f.arts().turns_spell(1, 10) ? 1 : 0;
    // Level 1: c = 14, chance 14 / (1 + 9 + 14) = 58 %.
    check(turned > 80 && turned < 150, "about 58 of 100 turned: " + std::to_string(turned) + " of 200");
}

// The creatures' side of the same: the stone on the hero, a fireball in flight and the sprinters' aura, which
// must still be taken back after a load.
SACRED_TEST_DATA(combat_creature_arts_saved) {
    ArtFixture f(game_dir, 1);
    const uint32_t leader = f.goblin(6, 0, 212), sprinter = f.goblin(6, 1, 211), mage = f.goblin(6, 2, 48);
    check(leader && sprinter && mage, "three casters");
    for (const uint32_t id : {leader, sprinter, mage})
        if (game::CreatureFight* fight = f.combat().ensure(id)) fight->level = fight->block.level = 5;
    game::CreatureSpells& spells = f.combat().spells();
    auto order = [&](uint32_t id, int spell) {
        spells.start(*f.creature(id), *f.combat().ensure(id), spell, {f.hero().x, f.hero().y});
    };
    const float attack = f.combat().ensure(sprinter)->block.attack;
    order(leader, 72);
    for (int i = 0; i < 180; ++i) {  // the sprinter runs off: keep it beside its leader until the act
        f.creature(sprinter)->x = f.creature(leader)->x + 100;
        f.creature(sprinter)->y = f.creature(leader)->y;
        f.run(kDt);
    }
    const float boosted = f.combat().ensure(sprinter)->block.attack;
    order(mage, 5);
    for (int i = 0; i < 180 && spells.flying() == 0; ++i) f.run(kDt);
    spells.hold_hero(3.0);
    const size_t flying = spells.flying();
    check(boosted > attack * 3 && flying > 0, "a fireball in flight, the sprinter strengthened");
    const std::vector<uint8_t> state = game::save_session(*f.s);

    spells.reset();
    std::string err;
    check(game::load_session_state(*f.s, ByteView(state.data(), state.size()), &err), "load: " + err);
    check(spells.hero_held() && spells.flying() == flying && spells.boosted(leader),
          "stone, fireball and aura are back");
    f.creature(leader)->gone = f.creature(mage)->gone = true;  // they would cast again
    f.run(60.0);                                               // the aura lasts 20 + 6 level seconds
    const float left = f.combat().ensure(sprinter)->block.attack;
    check(!spells.hero_held() && spells.flying() == 0, "stone and fireball end");
    check(std::fabs(left - attack) < 0.5f, "the aura is taken back: " + num(left) + " of " + num(attack));
}
