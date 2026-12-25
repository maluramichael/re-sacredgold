// Paket flow: Ablauf der Sitzung ohne Fenster (Zustandswechsel), Testskript, Spielsitzung gegen die echten
// Spieldaten (GOG 2.28): Startskript des Seraphim füllt die Welt, Sektorfunktionen um den Start, alle acht
// Klassen an ihrer Startzelle, Kreaturen laufen umher. Zahlen und Herkunft in docs/module-flow.md.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "flow/flow.h"
#include "flow/script.h"
#include "game/session.h"

#include "assets/texture.h"
#include "core/image.h"
#include "gfx/soft_renderer.h"
#include "model/grn.h"
#include "model/mdl.h"
#include "model/render.h"
#include "scene/actor_models.h"
#include "scene/actor_scene.h"
#include "scene/texture_pages.h"
#include "scene/world_scene.h"
#include "script/interpreter.h"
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

double seconds_since(std::chrono::steady_clock::time_point t0) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
}

bool has_request(const std::vector<flow::FlowRequest>& rs, flow::FlowRequest::Kind k) {
    for (const flow::FlowRequest& r : rs)
        if (r.kind == k) return true;
    return false;
}

}  // namespace

// ---------------------------------------------------------------------------------------------------------------
// Ohne Spieldaten

SACRED_TEST(flow_states) {
    using flow::FlowRequest;
    using flow::State;
    flow::SessionFlow f;
    f.start(true);
    std::vector<FlowRequest> rq = f.take_requests();
    check(f.state() == State::Logos && rq.size() == 1 && rq[0].kind == FlowRequest::Kind::PlayMovies &&
              rq[0].cues == std::vector<int>{13},
          "Start: Logos (MovieCue 13)");
    f.movies_finished();
    check(f.state() == State::Startup && f.take_requests().empty(), "Logos zu Ende: Ladebild des Programmstarts");
    f.escape();
    f.start_game(game::HeroChoice());
    check(f.state() == State::Startup && f.take_requests().empty(), "Esc und Spielstart wirken nicht im Startladebild");
    f.startup_done();
    check(f.state() == State::Menu, "Startladebild fertig: Hauptmenü");
    f.game_movies({1});
    rq = f.take_requests();
    check(f.state() == State::Movie && rq.size() == 1 && rq[0].cues == std::vector<int>{1} && !f.in_game(),
          "Extras: Intro aus dem Menü");
    f.movies_finished();
    check(f.state() == State::Menu && f.take_requests().empty(), "nach dem Film zurück ins Menü");
    f.escape();
    check(f.state() == State::Menu, "Esc im Menü ändert den Ablauf nicht (Frontend fragt selbst)");
    game::HeroChoice h;
    h.hero_class = 4;
    f.start_game(h);
    rq = f.take_requests();
    check(f.state() == State::Loading && rq.size() == 1 && rq[0].kind == FlowRequest::Kind::StartLoading &&
              rq[0].hero.hero_class == 4,
          "Spiel starten: Laden mit der gewählten Klasse");
    f.loading_done({});
    rq = f.take_requests();
    check(f.state() == State::Movie && rq.size() == 1 && rq[0].cues == std::vector<int>{1},
          "Laden fertig, neues Spiel: Intro (MovieCue 1)");
    check(f.in_game() && !f.game_running(), "während des Intros: Spiel geladen, Zeit steht");
    f.movies_finished();
    rq = f.take_requests();
    check(f.state() == State::Playing && has_request(rq, FlowRequest::Kind::EnterGame), "Intro zu Ende: Spiel");
    f.escape();
    check(f.state() == State::GameMenu && !f.game_running(), "Esc im Spiel: Esc-Menü, Spiel angehalten");
    f.escape();
    check(f.state() == State::Playing, "Esc im Esc-Menü: weiter");
    f.escape();
    f.resume();
    check(f.state() == State::Playing, "Weiter");
    f.game_movies({3});
    check(f.state() == State::Movie && f.take_requests().size() == 1, "Kapitelfilm aus dem Skript");
    f.movies_finished();
    f.take_requests();
    f.escape();
    f.main_menu();
    rq = f.take_requests();
    check(f.state() == State::Menu && has_request(rq, FlowRequest::Kind::LeaveGame) && !f.in_game(),
          "Esc-Menü: zurück zum Hauptmenü verwirft die Sitzung");
    h.underworld = true;
    f.start_game(h);
    f.take_requests();
    f.loading_done({});
    rq = f.take_requests();
    check(rq.size() == 1 && rq[0].cues == std::vector<int>{12}, "Unterwelt-Feldzug: Intro MovieCue 12");
    f.movies_finished();
    f.take_requests();
    f.escape();
    f.quit();
    rq = f.take_requests();
    check(f.state() == State::Quit && has_request(rq, FlowRequest::Kind::Quit), "Esc-Menü: Beenden");
    flow::SessionFlow g;
    g.start(false);
    check(g.state() == State::Menu && g.take_requests().empty(), "ohne Logos gleich ins Menü");
    g.start_game(h);
    g.take_requests();
    g.loading_failed();
    check(g.state() == State::Menu, "Laden fehlgeschlagen: Hauptmenü");
    g.start_game(h);
    g.take_requests();
    g.loading_done({}, false);
    check(g.state() == State::Playing, "ohne Intro gleich ins Spiel");
    flow::State st;
    check(flow::parse_state("gamemenu", &st) && st == State::GameMenu && !flow::parse_state("x", &st), "Zustandsnamen");
}

SACRED_TEST(flow_script) {
    using flow::ScriptStep;
    const std::vector<ScriptStep> steps = flow::parse_script(
        "await menu; +500:click campaign; +300:hero,1; +200:click start; await game; +1000:walk 3237 2527; "
        "+100:shot a.bmp; t=5000:key esc; +100:click 10 20; quit");
    check(steps.size() == 10, fmt("Testskript: 10 Schritte gelesen (%zu)", steps.size()));
    bool threw = false;
    try {
        flow::parse_script("+10:fly 1 2");
    } catch (const std::exception&) {
        threw = true;
    }
    check(threw, "unbekannter Befehl wirft");
    threw = false;
    try {
        flow::parse_script("click nirgends");
    } catch (const std::exception&) {
        threw = true;
    }
    check(threw, "unbekanntes Ziel wirft");
    {
        const std::vector<ScriptStep> mv = flow::parse_script("move 1000 600");
        flow::ScriptPlayer mp(mv);
        const flow::ScriptFrame mf = mp.frame(0, "menu", [](const ScriptStep&, float&, float&) { return false; });
        check(mv.size() == 1 && mv[0].kind == ScriptStep::Kind::Move && mf.pointer && mf.mouse_x == 1000 &&
                  mf.mouse_y == 600 && !mf.left,
              "move fährt die Maus ohne Klick");
    }

    {
        const std::vector<ScriptStep> rp = flow::parse_script("rpress 640 360; +100:rrelease");
        flow::ScriptPlayer rpl(rp);
        const auto none = [](const ScriptStep&, float&, float&) { return false; };
        bool held = false, ended_left = true;
        for (int t = 0; t < 40; ++t) {
            const flow::ScriptFrame rf = rpl.frame(t * 16, "game", none);
            held = held || (rf.right && !rf.left && rf.mouse_x == 640 && rf.mouse_y == 360);
            ended_left = rf.right;
        }
        check(rp.size() == 2 && held && !ended_left,
              "rpress hält die rechte Taste an der Stelle, rrelease lässt sie los");
    }

    {
        const std::vector<ScriptStep> f =
            flow::parse_script(flow::script_from_lines("# Kopf\ntp 10 20 1   # Ort\n\nsave 3; load 3\n"));
        check(f.size() == 3 && f[0].kind == ScriptStep::Kind::Teleport && f[0].v[2] == 1 &&
                  f[1].kind == ScriptStep::Kind::Save && f[2].kind == ScriptStep::Kind::Load && f[2].v[0] == 3,
              "Skriptdatei: Zeilen und Kommentare, tp, save, load");
    }

    flow::ScriptPlayer p(steps);
    std::string state = "logos";
    std::vector<std::string> located;
    auto locate = [&](const ScriptStep& s, float& x, float& y) {
        located.push_back(s.text.empty() ? "hero" : s.text);
        x = 100;
        y = 200;
        return true;
    };
    int t = 0, presses = 0, shots = 0, escs = 0;
    bool quit = false, walked = false;
    bool prev = false;
    int first_click_ms = -1, walk_ms = -1;
    for (int frame = 0; frame < 1200 && !quit; ++frame, t += 16) {
        if (frame == 30) state = "menu";
        if (frame == 200) state = "game";
        const flow::ScriptFrame f = p.frame(t, state, locate);
        if (f.left && !prev) {
            ++presses;
            if (first_click_ms < 0) first_click_ms = t;
        }
        prev = f.left;
        for (const ScriptStep& g : f.game)
            if (g.kind == ScriptStep::Kind::Walk) {
                walked = true;
                walk_ms = t;
            }
        shots += int(f.shots.size());
        escs += f.esc ? 1 : 0;
        quit = f.quit;
    }
    check(first_click_ms >= 30 * 16 + 500 && first_click_ms < 30 * 16 + 600,
          fmt("await hält die Zeit an: erster Klick 500 ms nach dem Menü (%d ms)", first_click_ms - 30 * 16));
    check(presses == 4 && located.size() == 3,
          fmt("drei benannte Ziele und ein Bildpunkt geklickt (%d Drücke)", presses));
    check(walked && walk_ms >= 200 * 16 + 1000 && walk_ms < 200 * 16 + 1100, "Spielbefehl 1000 ms nach dem Spielstart");
    check(shots == 1 && escs == 1 && quit && p.done(), "Bild, Esc und Ende");
}

// ---------------------------------------------------------------------------------------------------------------
// Gegen die Spieldaten

SACRED_TEST_DATA(flow_session_seraphim) {
    Vfs vfs(game_dir, "");
    game::SessionConfig cfg;
    cfg.hero.hero_class = 1;
    game::GameSession s(vfs, cfg);
    const auto t0 = std::chrono::steady_clock::now();
    float last_p = -1;
    int steps = 0;
    bool monotone = true;
    while (!s.load_step()) {
        ++steps;
        const float p = s.progress();
        if (p < last_p) monotone = false;
        last_p = p;
    }
    const double load_s = seconds_since(t0);
    check(monotone && s.progress() == 1.0f && steps >= 8,
          fmt("Laden in %d Schritten, Fortschritt steigt bis 1 (%.2f s)", steps + 1, load_s));
    const game::CellPos st = s.start_cell();
    check(st.x == 3236 && st.y == 2511 && st.floor == 1,
          fmt("Seraphim an der Startzelle (%d, %d, %d)", st.x, st.y, st.floor));
    const game::Hero& hero = s.game().hero();
    check(hero.cell_x() == 3236 && hero.cell_y() == 2511 && hero.floor == 1, "Held steht an der Startzelle");
    check(s.hero_setup().model == "SERAPHIM", "Modell SERAPHIM aus Items.pak Satz 1: " + s.hero_setup().model);
    const game::HostStats& hs = s.host().stats();
    std::printf(
        "     Startskript: %zu Kreaturen, %zu Objekte (CreateNPC %llu ohne Lage %llu, CreateObj %llu ohne Lage "
        "%llu, an den Helden %llu)\n",
        s.start_creatures(), s.start_objects(), (unsigned long long)hs.npcs, (unsigned long long)hs.npcs_unresolved,
        (unsigned long long)hs.objects, (unsigned long long)hs.objects_unresolved,
        (unsigned long long)hs.objects_to_hero);
    check(s.start_creatures() == 464, fmt("Startskript: 464 Kreaturen (%zu)", s.start_creatures()));
    check(s.start_objects() + hs.objects_to_hero == 2005,
          fmt("Startskript: 2.005 Objekte (%zu in der Welt, %llu an den Helden)", s.start_objects(),
              (unsigned long long)hs.objects_to_hero));
    // Filme: verlangt das Startskript (InfoPlayer 23) das Intro? (docs/module-flow.md "Ablauf")
    {
        auto it = hs.world_ops.find(132);
        const unsigned long long infoplayer = it == hs.world_ops.end() ? 0ull : (unsigned long long)it->second;
        const std::vector<int> films = s.host().take_movies();
        std::printf("     InfoPlayer-Datensätze bis zum Spielstart: %llu, Filmaufträge: %zu\n", infoplayer,
                    films.size());
        check(films == std::vector<int>{1},
              fmt("die Skripte bis zum Spielstart verlangen über InfoPlayer Modus 23 genau das Intro (MovieCue 1): %zu "
                  "Aufträge, erster %d",
                  films.size(), films.empty() ? -1 : films[0]));
    }
    const game::RunnerStats& rs = s.sectors().stats();
    const game::Population& pop = s.population();
    std::printf(
        "     Sektoren um den Start: %llu Init, %llu Enter; Kreaturen Init %zu, Enter %zu, Füllung %zu; "
        "Objekte Init %zu, Enter %zu; zusammen %zu Kreaturen, %zu Objekte\n",
        (unsigned long long)rs.inits, (unsigned long long)rs.enters, pop.count(game::Origin::Init, true),
        pop.count(game::Origin::Enter, true), pop.count(game::Origin::Fill, true), pop.count(game::Origin::Init, false),
        pop.count(game::Origin::Enter, false), pop.living_creatures(), pop.present_objects());
    check(rs.enters == 9 && rs.inits == 9, fmt("Init und Enter der 3 x 3 Sektoren um 50,39 (%llu/%llu)",
                                               (unsigned long long)rs.inits, (unsigned long long)rs.enters));
    check(pop.count(game::Origin::Fill, true) > 0, "FillSector macht Kreaturen");
    // Hasen 516 und Varianten in den Füllungen um den Start (docs/re/spawning.md "The start of the Seraphim").
    std::map<int32_t, int> fill_types;
    for (const game::Creature& c : pop.creatures())
        if (c.origin == game::Origin::Fill) ++fill_types[c.type];
    int rabbits = fill_types[516] + fill_types[592] + fill_types[593];
    std::string types;
    for (auto& kv : fill_types) types += fmt(" %d:%d", kv.first, kv.second);
    std::printf("     Füllungen nach Typ:%s\n", types.c_str());
    std::string placed;
    for (const game::Creature& c : pop.creatures())
        if (c.origin == game::Origin::Enter || c.origin == game::Origin::Init)
            placed += fmt(" %d@%d,%d/%d", c.type, c.cell_x(), c.cell_y(), c.floor);
    std::printf("     Kreaturen der Sektorfunktionen (Typ@Zelle/Ebene):%s\n", placed.c_str());
    check(rabbits > 0, fmt("Füllungen um den Start: Hasen (%d)", rabbits));
    // Modelle: jede Kreatur und jedes Objekt um den Start hat ein Granny-Modell in models.pak.
    ModelPak models(vfs.require("PAK/models.pak"));
    int near_c = 0, near_c_model = 0, near_o = 0, near_o_model = 0;
    std::map<std::string, int> missing;
    for (const game::Creature& c : pop.creatures()) {
        if (std::abs(c.cell_x() - 3236) > 96 || std::abs(c.cell_y() - 2511) > 96) continue;
        ++near_c;
        if (models.find(s.types().get(c.type).model) >= 0)
            ++near_c_model;
        else
            ++missing[s.types().get(c.type).model];
    }
    int effects = 0;
    for (const game::WorldObject& o : pop.objects()) {
        if (std::abs(o.cx - 3236) > 96 || std::abs(o.cy - 2511) > 96) continue;
        // Effekte (Kategorie 12, z. B. FX_FIRE_L) sind Partikel ohne Granny-Modell (docs/02 §7.3).
        if (s.types().get(o.type).category == 12) {
            ++effects;
            continue;
        }
        ++near_o;
        if (models.find(s.types().get(o.type).model) >= 0)
            ++near_o_model;
        else
            ++missing[s.types().get(o.type).model];
    }
    // Texturen der Objektmodelle um den Start: jede in texture.pak (Archiv 0, das die Darstellung benutzt).
    {
        TextureArchive tex(vfs.require("PAK/texture.pak"));
        std::unique_ptr<TextureArchive> tex03;
        if (!vfs.find("PAK/texture03.pak").empty())
            tex03 = std::make_unique<TextureArchive>(vfs.find("PAK/texture03.pak"));
        TextureLookup lookup;
        lookup.add_archive(&tex);
        if (tex03) lookup.add_archive(tex03.get());
        std::set<std::string> seen;
        int textured = 0, untextured = 0;
        std::string list;
        for (const game::WorldObject& o : pop.objects()) {
            if (std::abs(o.cx - 3236) > 96 || std::abs(o.cy - 2511) > 96) continue;
            const std::string m = s.types().get(o.type).model;
            if (s.types().get(o.type).category == 12 || !seen.insert(m).second) continue;
            const int mi = models.find(m);
            if (mi < 0) continue;
            const std::vector<uint8_t> g = models.read_grn(uint32_t(mi));
            const GrnFile f = parse_grn(ByteView(g.data(), g.size()));
            std::string tx;
            for (const GrnTexture& t : f.textures) {
                size_t arch = 9;
                uint32_t idx = 0;
                const bool ok = lookup.locate(t.name, &arch, &idx);
                tx += fmt(" %s[%s]", t.name.c_str(), ok ? (arch == 0 ? "0" : "03") : "fehlt");
                if (ok && arch == 0)
                    ++textured;
                else
                    ++untextured;
            }
            list += fmt("\n       %s (Typ %d, Kategorie %d):%s", m.c_str(), o.type, s.types().get(o.type).category,
                        tx.c_str());
        }
        std::printf("     Objektmodelle um den Start, Texturen in texture.pak %d, anderswo oder fehlend %d:%s\n",
                    textured, untextured, list.c_str());
    }
    std::string miss;
    for (auto& kv : missing) miss += fmt(" %s:%d", kv.first.c_str(), kv.second);
    std::printf(
        "     um den Start: %d Kreaturen (%d mit Modell), %d Objekte (%d mit Modell), %d Effekte; ohne Modell:%s\n",
        near_c, near_c_model, near_o, near_o_model, effects, miss.c_str());
    check(near_c > 0 && near_c_model == near_c, "alle Kreaturen um den Start haben ein Modell");
    check(near_o > 0 && near_o_model == near_o, "alle Objekte um den Start außer Effekten haben ein Modell");
    // Laufen lassen: Kreaturen bewegen sich, der Novize läuft seinen Skriptweg (QIS_OnEnter1).
    std::map<uint32_t, std::pair<double, double>> before;
    uint32_t novice_id = 0;
    for (const game::Creature& c : pop.creatures()) {
        before[c.id] = {c.x, c.y};
        if (c.type == 679 && c.goto_pending && game::unit_to_cell(c.goto_x) == 3237 &&
            game::unit_to_cell(c.goto_y) == 2514)
            novice_id = c.id;
    }
    check(novice_id != 0, "QIS_OnEnter1: Novize 679 mit Laufbefehl nach (3237, 2514)");
    for (int i = 0; i < 60 * 60; ++i) s.update(1.0 / 60.0);
    int moved = 0;
    for (const game::Creature& c : s.population().creatures()) {
        auto it = before.find(c.id);
        if (it != before.end() && std::hypot(c.x - it->second.first, c.y - it->second.second) > 20) ++moved;
    }
    const game::BrainStats& bs = s.brain().stats();
    std::printf("     60 s Spielzeit: %d Kreaturen bewegt, %llu Wege, %llu verworfen, %llu Takte\n", moved,
                (unsigned long long)bs.walks, (unsigned long long)bs.blocked, (unsigned long long)bs.ticks);
    check(moved > 0, fmt("Kreaturen laufen umher (%d bewegt in 60 s)", moved));
    check(bs.ticks >= 590 && bs.ticks <= 600,
          fmt("Takt der Welt 0,1 s (%llu Takte in 60 s)", (unsigned long long)bs.ticks));
    const game::Creature* novice = nullptr;
    for (const game::Creature& c : s.population().creatures())
        if (c.id == novice_id) novice = &c;
    // Karte 3494: kein Weg in die Masse des Klosters auf dem Boden, also die Linie zum Ziel bis zur letzten Zelle,
    // die passiert (0x4FB44A), die Tür ist der Eingang auf Stockwerk 1. Im Speicher des Originals steht sie auf
    // (173796, 135156) = Mitte von (3238, 2518), Stockwerk 1 (Messung am Original, Lauf s8-walk, docs/module-game.md).
    check(novice && novice->cell_x() == 3238 && novice->cell_y() == 2518 && novice->floor == 1 &&
              std::fabs(novice->x - 173796) < 1 && std::fabs(novice->y - 135156) < 1,
          novice ? fmt("Novize 679 nach NPC_Goto wie im Original an (3238, 2518) Stockwerk 1: (%d, %d, %d)",
                       novice->cell_x(), novice->cell_y(), novice->floor)
                 : std::string("Novize 679 fehlt"));
}

// Darstellung: Kreaturen und Objekte der Sitzung über den Software-Renderer, Sichtbarkeit nach Gebäudezustand,
// Speicherbudget des Modellzwischenspeichers.
SACRED_TEST_DATA(flow_scene_actors) {
    Vfs vfs(game_dir, "");
    game::SessionConfig cfg;
    game::GameSession s(vfs, cfg);
    s.load_all();
    for (int i = 0; i < 60 * 20; ++i) s.update(1.0 / 60.0);  // Novize läuft in die Kapellentür (3238, 2518, Ebene 1)
    WorldData world(vfs);
    const int w = 960, h = 540;
    SoftRenderer soft(w, h);
    scene::TexturePages pages(soft, world.textures, 512);
    TextureLookup lookup;
    lookup.add_archive(&world.textures);
    ModelPak models(vfs.require("PAK/models.pak"));
    scene::ActorModels cache(models);
    cache.set_load_per_frame(1000);
    scene::ActorScene actors(s, cache, lookup, pages);
    scene::WorldScene ws(soft, world, s.store(), pages, nullptr);
    ws.building_state = [&](uint32_t b) { return s.game().building_state(b); };
    auto view_at = [&](int cx, int cy) {
        game::View v;
        v.width = w;
        v.height = h;
        v.center_on_units(game::cell_center_units(cx), game::cell_center_units(cy));
        return v;
    };
    auto render = [&](const game::View& v, const std::vector<scene::SceneObject>& objs) {
        Image img;
        ws.pump(v);
        soft.begin_frame(0xff000000u);
        ws.render(v, 0, objs);
        soft.end_frame(&img);
        return img;
    };
    // Dorf in 50,40: Bauern, Tiere, Bürger der Enter-Funktion.
    {
        const game::View v = view_at(3234, 2572);
        std::vector<scene::SceneObject> objs;
        actors.collect(v, 1.0, objs);
        const scene::ActorSceneStats st = actors.stats();
        const Image with = render(v, objs);
        const Image without = render(v, {});
        int diff = 0;
        for (size_t i = 0; i < with.pixels.size(); ++i) diff += with.pixels[i] != without.pixels[i] ? 1 : 0;
        check(st.creatures >= 5 && st.missing_models == 0 && diff > 2000,
              fmt("Dorf 50,40: %d Kreaturen und %d Objekte gezeichnet (Held eingeschlossen), %d Pixel durch Modelle",
                  st.creatures, st.objects, diff));
    }
    // Ebene 1 der Kapelle: Novize nur sichtbar, wenn der Gebäudezustand die Ebene 1 zeigt.
    auto novice_collected = [&]() {
        std::vector<scene::SceneObject> objs;
        actors.collect(view_at(3237, 2516), 2.0, objs);
        int n = 0;
        for (const scene::SceneObject& o : objs) n += (o.cx == 3238 && o.cy == 2518) ? 1 : 0;
        return n;
    };
    int on_floor = 0;
    for (const game::Creature& c : s.population().creatures())
        if (c.cell_x() == 3238 && c.cell_y() == 2518 && c.floor == 1) ++on_floor;
    const int inside = novice_collected();
    // Hinaus durch die Tür auf den Platz: der Ausgang setzt den Zustand der Kapelle auf 1 (docs/module-game.md).
    s.game().walk_to_cell(game::CellPos{3237, 2527, 0});
    for (int i = 0; i < 60 * 6; ++i) s.update(1.0 / 60.0);
    const int outside = novice_collected();
    check(on_floor >= 1 && inside == on_floor && outside == 0,
          fmt("Kapelle Ebene 1: %d Kreatur(en), sichtbar mit dem Helden drinnen (%d), verborgen draußen (%d)", on_floor,
              inside, outside));
    // Budget: alte Modelle werden freigegeben, junge bleiben.
    scene::ActorModels small(models, 1u << 20);
    int loaded = 0;
    for (const char* m : {"SERAPHIM", "RABBIT", "SOLDIER", "CITIZEN_MAL", "chest2", "Barrel"})
        loaded += small.preload(m, 0) ? 1 : 0;
    const size_t before = small.stats().bytes;
    small.begin_frame(3.0);
    const uint64_t kept_young = small.stats().evictions;
    small.begin_frame(10.0);
    check(
        loaded == 6 && before > (1u << 20) && kept_young == 0 && small.stats().evictions > 0 &&
            small.stats().bytes <= (1u << 20),
        fmt("Budget 1 MB: %d Modelle (%.1f MB) geladen, nach 3 s keines frei, nach 10 s %llu frei, %.2f MB übrig",
            loaded, before / 1048576.0, (unsigned long long)small.stats().evictions, small.stats().bytes / 1048576.0));
}

SACRED_TEST_DATA(flow_classes_start) {
    Vfs vfs(game_dir, "");

    ModelPak models(vfs.require("PAK/models.pak"));
    for (bool uw : {false, true}) {
        for (uint32_t cls : {1u, 2u, 3u, 4u, 5u, 6u, 8u, 9u}) {
            game::SessionConfig cfg;
            cfg.hero.hero_class = cls;
            cfg.hero.underworld = uw;
            cfg.sector_functions = false;
            game::GameSession s(vfs, cfg);
            s.load_all();
            const game::CellPos st = s.start_cell();
            const game::Hero& h = s.game().hero();
            const bool walk = s.terrain().walkable(st.x, st.y, st.floor);
            check(s.host().has_start() && h.cell_x() == st.x && h.cell_y() == st.y && h.floor == st.floor && walk &&
                      models.find(s.hero_setup().model) >= 0,
                  fmt("%s %s: Start (%d, %d, %d) aus dem Startskript, begehbar, Modell %s, %zu Kreaturen, %zu Objekte",
                      uw ? "Unterwelt" : "Ancaria", game::hero_tree_name(cls), st.x, st.y, st.floor,
                      s.hero_setup().model.c_str(), s.start_creatures(), s.start_objects()));
        }
    }
}
