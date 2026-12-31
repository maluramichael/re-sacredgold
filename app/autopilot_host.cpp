#include "autopilot_host.h"

#include <cstdlib>
#include <sstream>
#include <stdexcept>

#include "app.h"
#include "combat_view.h"
#include "core/file.h"
#include "core/folders.h"
#include "core/log.h"
#include "core/open_file.h"
#include "flow/save_store.h"
#include "flow/showcase.h"
#include "gfx/renderer.h"
#include "hud/hud.h"
#include "interact/interact_save.h"
#include "interact_view.h"
#include "platform/args.h"
#include "re/mem_limit.h"
#include "scene/actor_scene.h"
#include "ui/ui.h"
#include "ui/widgets.h"

namespace sacred {
namespace {

// Muster mit * (beliebig viele Zeichen), ohne Beachtung der Groß- und Kleinschreibung.
bool wildcard_match(const char* name, const char* pattern) {
    if (*pattern == 0) return *name == 0;
    if (*pattern == '*') return wildcard_match(name, pattern + 1) || (*name && wildcard_match(name + 1, pattern));
    const auto low = [](char c) { return c >= 'A' && c <= 'Z' ? char(c - 'A' + 'a') : c; };
    return *name && low(*name) == low(*pattern) && wildcard_match(name + 1, pattern + 1);
}

// Nur die eigenen Dateien eines früheren Laufs: nie ein ganzer fremder Ordner.
void remove_files(const std::string& dir, const char* pattern) {
    for (const std::string& name : re::list_dir(re::native_path(dir), kOnlyFiles))
        if (wildcard_match(name.c_str(), pattern)) re::remove_file(path_join(dir, name));
}

RECT showcase_tile() {
    flow::Tile t{40, 40, 1040, 807};  // ohne -showcase-window: ein Fenster um 1024x768
    const char* text = arg_value("-showcase-window");
    if (text && !flow::parse_tile(text, t))
        throw std::runtime_error(std::string("-showcase-window braucht x,y,b,h: ") + text);
    return RECT{t.x, t.y, t.x + t.w, t.y + t.h};
}

void read_record_options(AutopilotOptions& o) {
    const char* record = arg_value("-showcase-record");
    if (record && !o.showcase) o.record = record;
    if (const char* t = arg_value("-showcase-speed")) o.record_tempo = (std::max)(1.0, std::atof(t));
}

}  // namespace

AutopilotOptions autopilot_options() {
    AutopilotOptions o;
    o.showcase = arg_flag("-showcase");
    read_record_options(o);
    o.on = o.showcase || !o.record.empty() || arg_flag("-autopilot");
    if (!o.on) return o;
    // Abkürzungen am Anfang des Wegs (Sprung, Stand laden, Held ohne Menü) und fremde Eingaben verträgt der Lauf nicht.
    if (arg_value("-tp") || arg_value("-load") || arg_value("-class") || arg_value("-script") || arg_value("-join") ||
        arg_flag("-host"))
        throw std::runtime_error(
            "Autopilot und Schaufenster spielen vom Programmstart: ohne -tp, -load, -class, "
            "-script, -host und -join");
    // Kopflos immer im Hintergrundmodus (core/background.h): minimiert, ohne Fokus, ohne Ton.
    if (!o.showcase) set_process_env("SACRED_BACKGROUND", "1");
    o.hold = o.showcase && arg_flag("-showcase-hold");
    if (const char* s = o.showcase ? arg_value("-showcase-speed") : nullptr)
        if (!flow::parse_showcase_speed(s, o.speed))
            throw std::runtime_error(std::string("-showcase-speed braucht 1 bis 128 oder max: ") + s);
    // Ton nur in Echtzeit: schneller liefe er davon (re-playbook Handbuch Abschnitt 31).
    o.sound = !o.record.empty() || (o.showcase && arg_flag("-showcase-sound") && o.speed == 1);
    if (o.showcase) o.tile = showcase_tile(), o.tiled = true;
    const std::string exe = re::executable_dir();
    if (const char* r = arg_value("-routes")) {
        o.routes = r;
    } else {
        o.routes = path_join(exe, "../../tests/playthrough");
        if (!re::dir_exists(re::native_path(o.routes))) o.routes = path_join(resource_directory(), "playthrough");
    }
    const char* out = arg_value("-autopilot-out");
    // Eigener Ordner fürs Schaufenster: jeder Lauf leert seinen, und nebenher kann der Test laufen (Pre-Push).
    // In a macOS app nothing is written beside the program: the run goes to the game folder.
    const std::string run = o.showcase ? "showcase" : "autopilot";
    const std::string data = program_directory();
    o.out = out ? std::string(out) : data == exe ? path_join(exe, "../" + run) : path_join(data, run);
    if (const char* f = arg_value("-autopilot-from")) o.from = f;
    if (const char* s = arg_value("-autopilot-seed")) o.seed = uint32_t(std::strtoul(s, nullptr, 10));
    if (const char* c = arg_value("-autopilot-class")) {
        o.hero_class = std::atoi(c);
        if (flow::hero_figure_index(o.hero_class) < 0)
            throw std::runtime_error(std::string("-autopilot-class braucht 1 bis 6, 8 oder 9: ") + c);
    }
    return o;
}

AutopilotHost::AutopilotHost(const AutopilotOptions& opt, ShellParts parts) : opt_(opt), parts_(std::move(parts)) {
    re::limit_memory("SACRED_TEST_MEM_MB");  // wie die Tests (Handbuch Abschnitt 31)
#ifdef _WIN32
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
#endif
    re::make_dirs(re::native_path(opt_.out));
    re::make_dirs(re::native_path(save_dir()));
    re::make_dirs(re::native_path(no_originals_dir()));
    re::make_dirs(re::native_path(path_join(opt_.out, "shots")));
    remove_files(save_dir(), "GAME*.RSG");
    remove_files(path_join(opt_.out, "shots"), "*.bmp");
    log_open(path_join(opt_.out, "sacred.log"));
    report_ = open_file(path_join(opt_.out, "autopilot.txt"), "wb");
    pilot_ = std::make_unique<flow::Autopilot>(flow::load_routes(opt_.routes, opt_.hero_class),
                                               path_join(opt_.out, "shots"), [this](const std::string& line) {
                                                   if (!report_) return;
                                                   std::fprintf(report_, "%s\n", line.c_str());
                                                   std::fflush(report_);
                                               });
    pilot_->set_hero_class(opt_.hero_class);
    if (const char* to = std::getenv("SACRED_PLAY_TO")) pilot_->stop_after(to);
    re::make_dirs(path_join(opt_.out, "snap"));
    if (opt_.from.empty()) return;
    const std::string snap = path_join(opt_.out, "snap/" + opt_.from + "/" + SaveStore::file_name(kFromSlot));
    const std::string slot = path_join(save_dir(), SaveStore::file_name(kFromSlot));
    if (!pilot_->start_at(opt_.from) || !re::copy_file(snap, slot, kReplaceExisting))
        throw std::runtime_error("-autopilot-from: kein Abschnitt oder kein Stand " + snap);
}

void AutopilotHost::section_begins(const std::string& name) {
    game::GameSession* s = session();
    if (!s || !*parts_.interaction) return;
    // Je Abschnitt ein Ordner mit einem Spielstand im Format des Menüs (flow/save_store.h).
    SaveFileData file;
    file.slot = kFromSlot;
    file.name = name;
    file.state = interact::save_game(*s, **parts_.interaction);
    SaveStore(path_join(opt_.out, "snap/" + name)).write(file);
}

AutopilotHost::~AutopilotHost() {
    if (report_) std::fclose(report_);
}

std::string AutopilotHost::save_dir() const {
    return path_join(opt_.out, "save");
}
std::string AutopilotHost::no_originals_dir() const {
    return path_join(opt_.out, "ohne-originale");
}

void AutopilotHost::draw_overlay(Ui& ui, int speed) const {
    // Schaufenster: oben in der Mitte mit Tempo. Aufnahme: oben rechts, links neben dem Bildnis des Helden.
    const bool record = !opt_.record.empty();
    if (!opt_.showcase && !record) return;
    TextStyle st = style_font3();
    st.outline = 0xff000000u;
    // The recording shows the step only: helps and tempo belong into the text of the video (handbook 42).
    std::string caption = pilot_->overlay(record);
    if (!record && pilot_->result() == flow::AutopilotResult::Running)
        caption += ", Tempo " + flow::showcase_speed_caption(speed);
    std::istringstream lines(caption);
    float y = 6.0f;
    for (std::string text; std::getline(lines, text); y += 30.0f) {
        const float w = ui.text_width(text, st) + 20.0f;
        const float left = record ? 904.0f - w : 512.0f - w * 0.5f;
        const Anchor anchor = record ? Anchor::TopRight : Anchor::Center;
        ui.fill(RectF{left, y, w, 30.0f}, 0xc0000000u, anchor);
        ui.text(text, st, left + w * 0.5f, y + 22.0f, TextAlign::Center, 1.0f, anchor);
    }
}

flow::State AutopilotHost::state() const {
    return parts_.flow->state();
}

game::GameSession* AutopilotHost::session() {
    game::GameSession* s = parts_.session->get();
    return s && s->loaded() ? s : nullptr;
}

const interact::Interaction* AutopilotHost::interaction() {
    return session() ? parts_.interaction->get() : nullptr;
}

const game::View& AutopilotHost::camera() const {
    return *parts_.view;
}
int AutopilotHost::width() const {
    return (*parts_.renderer)->width();
}
int AutopilotHost::height() const {
    return (*parts_.renderer)->height();
}

bool AutopilotHost::target(const std::string& name, float& x, float& y) {
    return parts_.target(name, x, y);
}

bool AutopilotHost::over_pages(float x, float y) const {
    return parts_.over_pages && parts_.over_pages(x, y);
}

bool AutopilotHost::over_bar(float x, float y) const {
    return parts_.over_bar && parts_.over_bar(x, y);
}

flow::AutopilotPick AutopilotHost::pick(float x, float y) {
    flow::AutopilotPick out;
    game::GameSession* s = session();
    const interact::Interaction* in = interaction();
    if (!s || !in || !*parts_.actors) return out;
    const std::vector<scene::ActorHit>& drawn = (*parts_.actors)->hits();
    game::CellPos c;
    const bool have = game::screen_to_cell(s->terrain(), camera(), x, y, s->game().hero().floor, c);
    out.enemy = parts_.combat_view->pick(*s, drawn, camera(), x, y);
    const uint32_t foe = parts_.combat_view->pick_drawn(*s, drawn, x, y);
    const InteractHover h = parts_.interact_view->pick(*in, *s, drawn, x, y, have ? &c : nullptr, foe, false);
    if (h.valid()) (h.kind == scene::ActorHit::Creature ? out.creature : out.object) = h.id;
    return out;
}

const std::vector<scene::ActorHit>& AutopilotHost::hits() {
    return *parts_.actors ? (*parts_.actors)->hits() : none_;
}

bool AutopilotHost::item_label(uint32_t object, float& x, float& y) {
    return parts_.interact_view->label_point(object, x, y);
}

bool AutopilotHost::dialog_point(int button, float& x, float& y) {
    return parts_.interact_view->dialog_point(button, x, y);
}

bool AutopilotHost::inventory_open() const {
    return parts_.hud->inventory_open();
}

bool AutopilotHost::showing_attributes() const {
    return parts_.hud->showing_attributes();
}

bool AutopilotHost::learning_skill() const {
    return parts_.hud->learning_skill();
}

}  // namespace sacred
