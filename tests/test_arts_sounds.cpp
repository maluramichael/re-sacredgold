// Every art of every hero class makes its sound (SAC-7773, docs/combat/kampfkuenste.md "Arts without a sound").
#include <cstdio>
#include <fstream>
#include <set>

#include "art_fixture.h"
#include "core/file.h"
#include "game/arts_classes.h"
#include "gamedata/sound_pak.h"
#include "gamedata/sound_profile_pick.h"

namespace {

// Arts that stay silent: the sources name no sound for them, or only one that loops while the art lasts.
struct SilentArt {
    int id;
    const char* why;
};
constexpr SilentArt kSilent[] = {
    {27, "cataract: no sound at the cast or the act"},
    {38, "camouflage: no sound at the cast or the act"},
    {1005, "multi-shot: plays no clip and no sound"},
    {1023, "the change back to the day form is silent"},
    {1024, "domination: only the loop 2075"},
    {1025, "domination by night: only the loop 2075"},
    {1031, "master bite: only the loop 2075"},
    {1033, "death's kiss: only the loops of its skull and of the cursed"},
    {1036, "distracting bat: her executor names no sound"},
    {1037, "guarding bat: her executor names no sound"},
    {1042, "viper: its sights are a silent variant"},
    {1045, "arrow deflection: no sound"},
    {1046, "spell deflection: no sound"},
    {1064, "the Wood Elf's kick: a clip that strikes nothing"},
    {1082, "frenzy: only the loop 2040"},
    {1094, "the Daemon's rage: silent but for the battle cry"},
    {1101, "ring of poison: her executor names no sound"},
    {1102, "breath of fire: her executor names no sound"},
};

// The arts in the table under "## Arts without a sound" of docs/combat/kampfkuenste.md.
std::set<int> documented_silent() {
    std::ifstream doc(std::string(SACRED_SOURCE_DIR) + "/docs/combat/kampfkuenste.md");
    std::set<int> ids;
    bool inside = false;
    for (std::string line; std::getline(doc, line);) {
        if (line.rfind("## ", 0) == 0) inside = line.rfind("## Arts without a sound", 0) == 0;
        int id = 0;
        if (inside && std::sscanf(line.c_str(), "| %d", &id) == 1) ids.insert(id);
    }
    return ids;
}

// The art that brings on the form another art needs: the night form, the Daemon's shapes.
int form_for(int cls, int id) {
    if (cls == 6) return id == 1023 || id == 1025 || id == 1027 || (id >= 1029 && id <= 1041) ? 1022 : 0;
    if (cls != 9) return 0;
    if (id == 1091) return 1094;
    if (id == 1101) return 1099;
    if (id == 1102) return 1098;
    return id == 1103 ? 1100 : 0;
}

// The sounds of the hero since the last take: those of the arts, of their own cries and of his weapon's strikes. The
// class's battle cry is rolled and belongs to no art; what creatures say is theirs.
void collect(ArtFixture& f, const SoundProfiles& profiles, std::set<uint16_t>& out) {
    const uint32_t weapon = f.combat().hero().weapon_profile;
    for (const game::CombatEvent& e : f.combat().take_events()) {
        if (e.kind == game::CombatEvent::Kind::Art && e.sound) out.insert(e.sound);
        const bool strike = e.kind == game::CombatEvent::Kind::Woosh ||
                            ((e.kind == game::CombatEvent::Kind::Hit || e.kind == game::CombatEvent::Kind::Parade) &&
                             e.profile == weapon);
        if (!strike || e.actor || e.group < 0) continue;
        if (const SoundProfile* p = profiles.at(e.profile))
            for (const uint16_t id : p->ids[size_t(e.group)])
                if (id) out.insert(id);
    }
    for (const game::ArtLoop& l : f.arts().loops()) out.insert(l.sound);
}

// Where the art goes: a creature, a corpse or a point beside the hero.
bool order(ArtFixture& f, int id, game::ArtOrder& answer) {
    const rules::SpellRecord* s = rules::known_spell(id);
    const rules::WeaponArtRecord* w = rules::known_weapon_art(id);
    const int launch = s ? s->launch : w ? w->launch : rules::kLaunchAny;
    uint32_t target = f.goblin(2);
    double x = f.hero().x + 80, y = f.hero().y;
    if (const game::Creature* t = f.creature(target)) {
        x = t->x;
        y = t->y;
    }
    if (launch == rules::kLaunchDead) {
        f.combat().script_health(target, 0);
        f.run(3.0);
    }
    if (launch == rules::kLaunchSelf || launch == rules::kLaunchPoint || launch == rules::kLaunchDead) target = 0;
    f.recharge();
    f.combat().take_events();
    answer = f.arts().make(uint16_t(id), target, x, y, 0);
    return started(answer);
}

// The art's starting point: nothing running, the hero's own gear, and what the art wants beyond that.
void prepare(ArtFixture& f, int cls, int id, const game::InventorySnapshot& armed) {
    again(f);
    f.ch().inventory().restore(armed);
    f.run(0.2);
    if (cls == 8 && (id == 1083 || id == 1084)) {  // they want a two-handed axe
        game::HeroInventory& inv = f.ch().inventory();
        inv.unequip_to_backpack(13);
        inv.add_equipped(game::make_inventory_item(f.s->data(), 1738), 13);
        f.ch().set_difficulty(rules::Difficulty::Bronze);
        f.run(0.5);
    }
    if (const int form = form_for(cls, id)) f.make(form, 0);
}

// What is heard from the order of the art on, for 5 s. Prints it.
std::set<uint16_t> hear(ArtFixture& f, const SoundProfiles& profiles, int cls, int id) {
    game::ArtOrder answer = game::ArtOrder::Refused;
    const bool made = order(f, id, answer);
    std::set<uint16_t> heard;
    for (double t = 0; made && t < 5.0; t += 0.1) {
        f.run(0.1);
        collect(f, profiles, heard);
    }
    const std::string name = "class " + std::to_string(cls) + " art " + std::to_string(id);
    std::string line = "     " + name + ":";
    for (const uint16_t n : heard) line += " " + std::to_string(n);
    std::printf("%s\n", line.c_str());
    check(made, name + " is ordered: " + game::art_order_name(answer));
    return heard;
}

// Every number the art's class table sets, also for another weapon.
void add_table_sounds(int id, std::set<uint16_t>& numbers) {
    for (int wc = 0; wc < 16; ++wc) {
        game::ArtMotion m;
        if (!game::class_motion(id, wc, m)) continue;
        for (const uint16_t n : {m.cast_sound, m.act_sound, m.start_sound})
            if (n) numbers.insert(n);
    }
}

struct Heard {
    std::set<uint16_t> numbers;
    std::set<int> silent;
};

void walk_class(const std::string& game_dir, const SoundProfiles& profiles, int cls, Heard& all) {
    ArtFixture f(game_dir, cls);
    f.arts().learn_all();
    const game::InventorySnapshot armed = f.ch().inventory().snapshot();
    const std::vector<HeroArt> known = f.ch().arts();
    for (const HeroArt& art : known) {
        prepare(f, cls, art.id, armed);
        const std::set<uint16_t> heard = hear(f, profiles, cls, art.id);
        all.numbers.insert(heard.begin(), heard.end());
        if (heard.empty()) all.silent.insert(art.id);
        add_table_sounds(art.id, all.numbers);
    }
}

void check_silent(const std::set<int>& silent) {
    std::set<int> listed;
    for (const SilentArt& a : kSilent) listed.insert(a.id);
    std::string unlisted, sounding;
    for (const int id : silent)
        if (!listed.count(id)) unlisted += " " + std::to_string(id);
    for (const int id : listed)
        if (!silent.count(id)) sounding += " " + std::to_string(id);
    check(unlisted.empty(), "every art has a sound or stands in the list, silent:" + unlisted);
    check(sounding.empty(), "the list holds only silent arts, these sound:" + sounding);
    check(documented_silent() == listed, "docs/combat/kampfkuenste.md names the same arts as the list");
}

void check_in_pak(const std::string& game_dir, const std::set<uint16_t>& numbers) {
    const SoundPak pak(path_join(game_dir, "PAK/sound.pak"));
    const std::set<uint32_t> present(pak.ids().begin(), pak.ids().end());
    std::string absent;
    for (const uint16_t n : numbers)
        if (!present.count(n)) absent += " " + std::to_string(n);
    check(absent.empty(), "every number is in sound.pak, missing:" + absent);
}

}  // namespace

SACRED_TEST_DATA(combat_arts_sounds_all) {
    const SoundProfiles profiles(path_join(game_dir, "PAK/sndProfiles.pak"));
    Heard all;
    for (const int cls : {1, 2, 3, 4, 5, 6, 8, 9}) walk_class(game_dir, profiles, cls, all);
    check_silent(all.silent);
    check_in_pak(game_dir, all.numbers);
}
