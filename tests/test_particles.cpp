// Partikel der Skripte: Systeme, Zeichnen und der Befehl Partikel samt Kraftquelle der Statuen
// (engine/scene/particles.h, engine/game/script_ops_actors.cpp, #3713).
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <string>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "core/file.h"
#include "core/image.h"
#include "game/hero_character.h"
#include "game/session.h"
#include "gamedata/sound_pak.h"
#include "gfx/soft_renderer.h"
#include "scene/lighting.h"
#include "scene/particles.h"
#include "scene/world_scene.h"
#include "script/netscript.h"
#include "script/script_tree.h"
#include "world/world.h"

using namespace sacred;
using sacred::test::check;

namespace {

std::string fmt(const char* f, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, f);
    std::vsnprintf(buf, sizeof(buf), f, ap);
    va_end(ap);
    return buf;
}

script::Operand number(int32_t v) {
    script::Operand o;
    o.tag = 0x0B;
    o.count = 1;
    o.v[0] = v;
    return o;
}

script::Operand text(const std::string& s) {
    script::Operand o;
    o.tag = 0x01;
    o.s = s;
    return o;
}

void run(game::GameSession& s, std::initializer_list<script::Operand> operands) {
    script::Record r;
    r.op = 99;
    r.operands.assign(operands);
    s.host().world_record(r, script::CallContext());
}

// Zeit, nach der kein Teilchen mehr lebt (Schritte zu 1/60 s), und die erste Zeit, zu der eines stirbt.
void lifetimes(scene::Particles& p, double& first, double& last) {
    first = last = -1;
    for (int i = 1; i <= 600 && p.alive() > 0; ++i) {
        const size_t before = p.alive();
        p.update(1.0 / 60.0);
        if (first < 0 && p.alive() < before) first = i / 60.0;
        last = i / 60.0;
    }
}

size_t lit(const Image& img, uint32_t min_red) {
    size_t n = 0;
    for (uint32_t p : img.pixels) n += (p >> 16 & 255) > min_red ? 1 : 0;
    return n;
}

}  // namespace

SACRED_TEST(game_particles_systems) {
    scene::Particles p(7);
    check(!p.emit(3, 0xFF0000, 0, 0, 0) && !p.emit(5, 0xFF0000, 0, 0, 0) && !p.emit(0, 0xFF0000, 0, 0, 0) &&
              p.systems() == 0,
          "Varianten 0, 3 und 5 sind nicht gebaut");
    double first = 0, last = 0;

    check(p.emit(2, scene::kStatueGold, 1000, 1000, 0, 60) && p.alive() == 500 && p.systems() == 1,
          "Variante 2: 500 Funken am Körper");
    lifetimes(p, first, last);
    check(first >= 0.75 && first <= 1.0 && last >= 1.6 && last <= 2.05 && p.systems() == 0,
          fmt("Funken der Statue: Größe 7 +- 3 fällt um 5 je Sekunde, tot nach 0,8 bis 2 s (%.2f bis %.2f)", first,
              last));

    check(p.emit(4, 0xFF0000, 1000, 1000, 0) && p.alive() == 500, "Variante 4: 500 Funken");
    lifetimes(p, first, last);
    check(last >= 0.85 && last <= 0.95, fmt("Variante 4: weg nach 0,875 s (%.2f)", last));

    check(p.emit(1, 0xFF0000, 1000, 1000, 0) && p.alive() == 150, "Variante 1: 150 Funken");
    for (int i = 0; i < 30; ++i) p.update(1.0 / 60.0);
    float top = 0;
    for (const scene::Particle& q : p.list()[0].particles) top = std::max(top, q.z);
    check(top > 5.0f, fmt("Variante 1: Funken steigen, immer schneller (%.1f nach 0,5 s)", top));
    lifetimes(p, first, last);
    check(last + 0.5 >= 2.4 && last + 0.5 <= 2.55, fmt("Variante 1: weg nach 2,45 s (%.2f)", last + 0.5));

    check(p.emit(10, 0xFF0000, 1000, 1000, 0) && p.alive() == 25 && p.list()[0].tinted,
          "Variante 10: 25 Wolken, getönt");
    float size0 = p.list()[0].particles[0].size;
    p.update(0.3);
    check(p.list()[0].particles[0].size > size0, "Rauch wächst");
    lifetimes(p, first, last);
    check(last + 0.3 >= 1.25 && last + 0.3 <= 1.32, fmt("Variante 10: 1,275 s (%.2f)", last + 0.3));
}

SACRED_TEST_DATA(game_particles_draw) {
    const Vfs vfs(game_dir, "");
    WorldData world(vfs);
    game::SessionConfig cfg;
    game::GameSession s(vfs, cfg);
    s.load_all();
    const int w = 960, h = 540;
    SoftRenderer soft(w, h);
    scene::TexturePages pages(soft, world.textures, 512);
    TextureLookup lookup;
    lookup.add_archive(&world.textures);
    scene::WorldScene ws(soft, world, s.store(), pages, nullptr);
    ws.building_state = [&](uint32_t b) { return s.game().building_state(b); };
    const char* out = std::getenv("SACRED_TEST_SHOTS");
    s.game().place_hero(game::CellPos{3237, 2527, 0});
    game::View v;
    v.width = w;
    v.height = h;
    v.center_on_units(s.game().hero().x, s.game().hero().y);
    const double hx = s.game().hero().x, hy = s.game().hero().y;

    const auto shot = [&](scene::Particles& p, int minute, bool world_on, const char* name) {
        Image img;
        ws.pump(v);
        pages.begin_frame();
        soft.begin_frame(0xff000000u);
        if (world_on) ws.render(v, 0, {});
        p.draw(soft, v, pages, lookup, true);
        scene::draw_world_light(soft, v, s, ws.lights(), minute);
        p.draw(soft, v, pages, lookup, false);
        soft.end_frame(&img);
        if (out && name) save_bmp(path_join(out, name), img);
        return img;
    };

    scene::Particles none;
    check(lit(shot(none, 720, false, nullptr), 0) == 0, "ohne Systeme bleibt das Bild schwarz");
    // Kraftquelle: Gold auf dem Helden, additiv.
    scene::Particles gold;
    gold.emit(2, scene::kStatueGold, hx, hy, s.terrain().stand_height(hx, hy, 0), 60);
    gold.update(0.1);
    const Image g = shot(gold, 720, false, "partikel-statue-schwarz.bmp");
    size_t gold_px = 0;
    for (uint32_t p : g.pixels) gold_px += ((p >> 16 & 255) > 150 && (p >> 8 & 255) > 100 && (p & 255) < 100) ? 1 : 0;
    check(gold_px > 300, fmt("Funken der Statue in Gold (%zu Pixel)", gold_px));
    // Ringe: rot, steigend.
    scene::Particles ring;
    ring.emit(4, 0xFF0000, hx, hy, s.terrain().stand_height(hx, hy, 0));
    ring.update(0.3);
    const Image r4 = shot(ring, 720, false, "partikel-ring4-schwarz.bmp");
    check(lit(r4, 100) > 100, fmt("Variante 4: rote Funken (%zu Pixel)", lit(r4, 100)));
    scene::Particles ring1;
    ring1.emit(1, 0xFF0000, hx, hy, s.terrain().stand_height(hx, hy, 0));
    ring1.update(0.6);
    check(lit(shot(ring1, 720, false, "partikel-ring1-schwarz.bmp"), 100) > 100, "Variante 1: rote Funken");
    // Rauch: Alpha, nachts dunkler (vor dem Licht), Funken bleiben hell.
    scene::Particles smoke;
    smoke.emit(10, 0xFF2020, hx, hy, s.terrain().stand_height(hx, hy, 0));
    smoke.update(0.4);
    const Image day = shot(smoke, 720, true, "partikel-rauch-tag.bmp");
    const Image night = shot(smoke, 23 * 60 + 30, true, "partikel-rauch-nacht.bmp");
    scene::Particles base;
    const Image plain_day = shot(base, 720, true, nullptr);
    check(day.pixels != plain_day.pixels, "Rauch verändert das Bild");
    // Nachts liegt der Rauch unter dem Licht: sein Rot ist dort dunkler als am Tag (wie das Pflaster daneben).
    double red_day = 0, red_night = 0;
    for (size_t i = 0; i < day.pixels.size(); ++i) {
        red_day += double(day.pixels[i] >> 16 & 255);
        red_night += double(night.pixels[i] >> 16 & 255);
    }
    check(red_night < red_day, "Rauch nachts dunkler");
    // Funken mit der Welt, nachts: bleiben hell (nach dem Licht).
    ring.update(0.1);
    const Image ring_night = shot(ring, 23 * 60 + 30, true, "partikel-ring4-nacht.bmp");
    const Image dark = shot(base, 23 * 60 + 30, true, nullptr);
    check(lit(ring_night, 150) > lit(dark, 150) + 50, "Funken nachts weiter hell, ungetönt");
}

SACRED_TEST_DATA(script_partikel) {
    Vfs vfs(game_dir, "");
    game::SessionConfig cfg;
    cfg.hero.hero_class = 1;
    game::GameSession s(vfs, cfg);
    s.load_all();
    game::GameScriptHost& host = s.host();
    SoundPak pak(path_join(game_dir, "PAK/sound.pak"));
    check(pak.kind(scene::kSoundSpawn) != SoundKind::Empty && pak.kind(7002) != SoundKind::Empty,
          "Töne 2050 und 7002 liegen in sound.pak");

    // Kraftquelle der Statuen: zwei Zahlen, kein Name. Der Held ist danach ganz bei Kräften, steht still, bekommt
    // die goldenen Funken und den Ton 7002.
    s.character().set_health(1);
    check(s.combat().hero_health() == 1, "Held auf 1 Leben");
    const uint64_t before = host.stats().handled_ops.count(99) ? host.stats().handled_ops.at(99) : 0;
    run(s, {number(100), number(60)});
    check(host.stats().handled_ops.count(99) && host.stats().handled_ops.at(99) == before + 1,
          "Partikel zählt als umgesetzt (progress_script)");
    check(s.combat().hero_health() == s.combat().hero_max_health() && s.combat().hero_max_health() > 1,
          "die Kraftquelle heilt den Helden ganz");
    check(host.take_hero_stop(), "der Held bleibt stehen");
    const std::vector<game::ParticleRequest> reqs = host.take_particles();
    check(reqs.size() == 1 && reqs[0].statue && reqs[0].count == 2 && reqs[0].n[0] == 100 && reqs[0].n[1] == 60,
          "Auftrag der Statue mit n0 100 und n1 60");
    scene::Particles ps;
    const std::vector<uint32_t> sounds = scene::emit_script_particles(ps, s, reqs);
    check(ps.systems() == 1 && ps.alive() == 500 && ps.list()[0].variant == 2 &&
              ps.list()[0].rgb == scene::kStatueGold && sounds.size() == 1 && sounds[0] == 7002,
          "500 goldene Funken (0xD0A527) auf dem Helden und der Ton 7002");
    check(
        std::fabs(ps.list()[0].ux - s.game().hero().x) < 1e-6 && std::fabs(ps.list()[0].uy - s.game().hero().y) < 1e-6,
        "am Ort des Helden");

    // Variante 4 an einer Zelle: Ring mit Ton 2050; die Farbe ist n2.
    run(s, {number(3237), number(2527), number(0xFF2020), number(4)});
    std::vector<game::ParticleRequest> r4 = host.take_particles();
    check(r4.size() == 1 && !r4[0].statue && r4[0].count == 4 && r4[0].n[3] == 4, "Auftrag der Variante 4");
    scene::Particles ps4;
    const std::vector<uint32_t> s4 = scene::emit_script_particles(ps4, s, r4);
    check(ps4.systems() == 1 && ps4.list()[0].variant == 4 && ps4.list()[0].rgb == 0xFF2020 && s4.size() == 1 &&
              s4[0] == scene::kSoundSpawn && std::fabs(ps4.list()[0].ux - 3237.5 * game::kCellUnits) < 1e-6,
          "Ring der Variante 4 in der Mitte der Zelle, Farbe n2, mit SPAWN");
    // Am Namen: die Kreatur oder hero.
    run(s, {text("hero"), number(-1), number(-1), number(-1), number(10)});
    std::vector<game::ParticleRequest> r10 = host.take_particles();
    scene::Particles ps10;
    scene::emit_script_particles(ps10, s, r10);
    check(r10.size() == 1 && ps10.systems() == 1 && ps10.list()[0].variant == 10 && ps10.list()[0].rgb == 0xFFFFFF &&
              std::fabs(ps10.list()[0].ux - s.game().hero().x) < 1e-6,
          "Variante 10 am Helden, Farbe -1 ist weiß");

    // Was nicht gebaut ist, zählt nicht: Variante 3, die Zauberblicke (n0 -2) und ein zweiter Name.
    const uint64_t done = host.stats().handled_ops.at(99);
    run(s, {number(3237), number(2527), number(0xFF2020), number(3)});
    run(s, {text("hero"), number(-2), number(-1), number(-1), number(0)});
    run(s, {text("hero"), text("andere"), number(3237), number(2527), number(0xFF), number(4)});
    run(s, {number(3237), number(2527), number(0xFF2020)});
    check(host.stats().handled_ops.at(99) == done, "Varianten 0, 3, Zauberblick und zweiter Name zählen nicht");
    const std::vector<game::ParticleRequest> rest = host.take_particles();
    scene::Particles none;
    scene::emit_script_particles(none, s, rest);
    check(rest.size() == 4 && none.systems() == 0, "ihre Aufträge bleiben ohne Funken");
}

// Die Skripte der Welt rufen Partikel: Zeitgeber der Sektoren und Auslöser (erkundet am Ort aus tools/try.txt).
SACRED_TEST_DATA(script_partikel_world) {
    Vfs vfs(game_dir, "");
    game::SessionConfig cfg;
    cfg.hero.hero_class = 1;
    cfg.sync_sectors = true;
    game::GameSession s(vfs, cfg);
    s.load_all();
    // Jede Funktion des Baums der Seraphim mit einem Partikel der Varianten 1, 4 oder 10 oder der Statuen-Form: ihr
    // Lauf bringt Aufträge, und jeder wird ein System.
    const script::ScriptTree& tree = s.tree();
    size_t functions = 0, rings = 0, smokes = 0, statues = 0, made = 0, requests = 0;
    std::string first_ring, first_smoke, first_statue;
    for (size_t f = 1; f < tree.vectoren().functions.size(); ++f) {
        const ByteView code = tree.function_code(int(f));
        bool wanted = false;
        int variant = 0;
        script::for_each_record(code, [&](const script::Record& r) {
            if (r.op != 99) return;
            int count = 0;
            int32_t n[5] = {-1, -1, -1, 0, 0};
            bool named2 = false;
            int names = 0;
            for (const script::Operand& o : r.operands) {
                if (o.tag == 0x01 && ++names == 2) named2 = true;
                if (o.tag == 0x0B && !o.named && count < 5) n[count++] = o.v[0];
            }
            const bool statue = count == 2 && names == 0;
            if (statue || (count >= 3 && !named2 && n[0] != -2 && (n[3] == 1 || n[3] == 4 || n[3] == 10))) {
                wanted = true;
                variant = statue ? 2 : n[3];
            }
        });
        if (!wanted) continue;
        ++functions;
        s.host().begin(game::Origin::Script, 40, 40);
        s.interpreter().run_function(int(f));
        const std::vector<game::ParticleRequest> reqs = s.host().take_particles();
        requests += reqs.size();
        scene::Particles ps;
        scene::emit_script_particles(ps, s, reqs);
        made += ps.systems();
        const std::string& name = tree.vectoren().functions[f].name;
        if (variant == 2) ++statues, first_statue = first_statue.empty() ? name : first_statue;
        if (variant == 1 || variant == 4) ++rings, first_ring = first_ring.empty() ? name : first_ring;
        if (variant == 10) ++smokes, first_smoke = first_smoke.empty() ? name : first_smoke;
    }
    std::printf(
        "     Partikel in %zu Funktionen: %zu Ringe (z. B. %s), %zu Rauch (%s), %zu Statuen (%s); %zu Aufträge, %zu "
        "Systeme\n",
        functions, rings, first_ring.c_str(), smokes, first_smoke.c_str(), statues, first_statue.c_str(), requests,
        made);
    check(functions > 0 && requests >= functions && made > 0,
          "Funktionen mit gebauten Partikeln laufen und machen Systeme");
}
