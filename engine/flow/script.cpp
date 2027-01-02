#include "flow/script.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <utility>

#include "ui/key_names.h"

namespace sacred::flow {
namespace {

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

bool parse_int(const std::string& s, int& out) {
    if (s.empty()) return false;
    char* end = nullptr;
    const long v = std::strtol(s.c_str(), &end, 10);
    if (!end || *end != '\0') return false;
    out = int(v);
    return true;
}

bool parse_num(const std::string& s, double& out) {
    if (s.empty()) return false;
    char* end = nullptr;
    out = std::strtod(s.c_str(), &end);
    return end && *end == '\0';
}

const char* const kStates[] = {"logos", "startup", "menu", "loading", "movie", "game", "gamemenu", "quit"};
const char* const kTargets[] = {"campaign", "underworld", "options", "extras", "exit",        "start",   "back",
                                "resume",   "yes",        "menu",    "quit",   "multiplayer", "refresh", "join",
                                "create",   "direct",     "ok",      "cancel", "credits"};
constexpr std::string_view kPress = "keypress ";  // in front of the text of a key pressed for its binding
const char* const kKeys[] = {"esc", "enter",     "space",  "up", "down", "left", "right", "i", "c",
                             "l",   "backspace", "delete", "m",  "f10",  "pgup", "pgdn",  "h"};

template <size_t N>
bool one_of(const std::string& s, const char* const (&list)[N]) {
    for (const char* k : list)
        if (s == k) return true;
    return false;
}

}  // namespace

std::string script_from_lines(const std::string& file_text) {
    std::stringstream lines(file_text);
    std::string line, out;
    while (std::getline(lines, line)) out += trim(line.substr(0, line.find('#'))) + ';';
    return out;
}

KeyPress parse_key_press(const std::string& text) {
    KeyPress out;
    std::string name = text;
    const auto take = [&name](const std::string& prefix) {
        if (name.compare(0, prefix.size(), prefix) != 0) return false;
        name.erase(0, prefix.size());
        return true;
    };
    out.ctrl = take("ctrl+");
    out.shift = take("shift+");
    out.vk = (std::max)(0, key_code(name));
    return out;
}

std::vector<ScriptStep> parse_script(const std::string& text) {
    std::vector<ScriptStep> out;
    int32_t last_abs = 0;
    std::stringstream all(text);
    std::string part;
    int index = 0;
    while (std::getline(all, part, ';')) {
        ++index;
        std::string s = trim(part);
        if (s.empty()) continue;
        const std::string where = "Skriptschritt " + std::to_string(index) + " (\"" + s + "\")";
        ScriptStep step;
        const size_t colon = s.find(':');
        if (colon != std::string::npos && (s[0] == '+' || (s.size() > 2 && s[0] == 't' && s[1] == '='))) {
            const bool relative = s[0] == '+';
            int ms = 0;
            if (!parse_int(trim(s.substr(relative ? 1 : 2, colon - (relative ? 1 : 2))), ms) || ms < 0)
                throw std::runtime_error(where + ": Zeit ist keine Zahl ab 0");
            step.absolute = !relative;
            step.time_ms = ms;
            if (step.absolute) {
                if (ms < last_abs) throw std::runtime_error(where + ": Zeit liegt vor dem vorigen Schritt");
                last_abs = ms;
            }
            s = trim(s.substr(colon + 1));
        }
        std::replace(s.begin(), s.end(), ',', ' ');
        std::stringstream words(s);
        std::string name;
        words >> name;
        std::vector<std::string> args;
        for (std::string w; words >> w;) args.push_back(w);
        auto need = [&](size_t lo, size_t hi) {
            if (args.size() < lo || args.size() > hi)
                throw std::runtime_error(where + ": \"" + name + "\" erwartet " + std::to_string(lo) +
                                         (hi != lo ? " bis " + std::to_string(hi) : std::string()) + " Werte");
        };
        auto numbers = [&]() {
            for (size_t i = 0; i < args.size() && i < 3; ++i)
                if (!parse_num(args[i], step.v[i]))
                    throw std::runtime_error(where + ": \"" + args[i] + "\" ist keine Zahl");
            step.count = int(args.size());
        };
        if (name == "await") {
            need(1, 1);
            if (!one_of(args[0], kStates))
                throw std::runtime_error(where + ": unbekannter Zustand \"" + args[0] + "\"");
            step.kind = ScriptStep::Kind::Await;
            step.text = args[0];
        } else if (name == "click") {
            need(1, 2);
            if (args.size() == 1) {
                // "hud:NAME" sind Ziele der Spieloberfläche (engine/hud, Hud::target), geprüft beim Klick.
                if (!one_of(args[0], kTargets) && args[0].compare(0, 4, "hud:") != 0)
                    throw std::runtime_error(where + ": unbekanntes Ziel \"" + args[0] + "\"");
                step.kind = ScriptStep::Kind::Target;
                step.text = args[0];
            } else {
                step.kind = ScriptStep::Kind::Click;
                numbers();
            }
        } else if (name == "press") {
            need(2, 2);
            step.kind = ScriptStep::Kind::Press;
            numbers();
        } else if (name == "release") {
            need(0, 0);
            step.kind = ScriptStep::Kind::Release;
        } else if (name == "rpress") {
            need(2, 2);
            step.kind = ScriptStep::Kind::RPress;
            numbers();
        } else if (name == "rrelease") {
            need(0, 0);
            step.kind = ScriptStep::Kind::RRelease;
        } else if (name == "shift") {
            need(1, 1);
            if (args[0] != "on" && args[0] != "off")
                throw std::runtime_error(where + ": \"shift\" erwartet on oder off");
            step.kind = ScriptStep::Kind::Shift;
            step.v[0] = args[0] == "on" ? 1 : 0;
        } else if (name == "tab") {
            need(1, 1);
            if (args[0] != "on" && args[0] != "off") throw std::runtime_error(where + ": \"tab\" erwartet on oder off");
            step.kind = ScriptStep::Kind::Tab;
            step.v[0] = args[0] == "on" ? 1 : 0;
        } else if (name == "trace") {
            need(1, 2);
            step.kind = ScriptStep::Kind::Trace;
            step.text = args[0];
            if (args.size() > 1 && !parse_num(args[1], step.v[0]))
                throw std::runtime_error(where + ": \"" + args[1] + "\" ist keine Zahl");
            step.count = int(args.size()) - 1;
        } else if (name == "move") {
            need(1, 2);
            if (args.size() == 1) {
                // "move hud:NAME": Maus auf ein Ziel der Spieloberfläche fahren, ohne Klick (Tooltips, Karte 3346).
                if (args[0].compare(0, 4, "hud:") != 0)
                    throw std::runtime_error(where + ": \"move\" erwartet X Y oder hud:NAME");
                step.kind = ScriptStep::Kind::Target;
                step.text = args[0];
                step.v[2] = 1;  // nur hinfahren
            } else {
                step.kind = ScriptStep::Kind::Move;
                numbers();
            }
        } else if (name == "vclick") {
            need(2, 2);
            step.kind = ScriptStep::Kind::VClick;
            numbers();
        } else if (name == "hero") {
            need(1, 1);
            step.kind = ScriptStep::Kind::Hero;
            numbers();
        } else if (name == "key" || name == "skip") {
            if (name == "skip") {
                need(0, 0);
                args.push_back("esc");
            } else {
                need(1, 1);
            }
            if (!one_of(args[0], kKeys)) throw std::runtime_error(where + ": unbekannte Taste \"" + args[0] + "\"");
            step.kind = ScriptStep::Kind::Key;
            step.text = args[0];
        } else if (name == "keypress") {
            need(1, 1);
            if (parse_key_press(args[0]).vk == 0) throw std::runtime_error(where + ": unknown key \"" + args[0] + "\"");
            step.kind = ScriptStep::Kind::Key;
            step.text = std::string(kPress) + args[0];
        } else if (name == "walk") {
            need(2, 3);
            step.kind = ScriptStep::Kind::Walk;
            numbers();
        } else if (name == "tp") {
            need(2, 3);
            step.kind = ScriptStep::Kind::Teleport;
            numbers();
        } else if (name == "save" || name == "load") {
            need(1, 1);
            step.kind = name == "save" ? ScriptStep::Kind::Save : ScriptStep::Kind::Load;
            numbers();
            // load 1000+n: Spielstand GAMEnn.PAK des Originals (flow/save_store.h).
            const bool original = name == "load" && step.v[0] >= 1000 && step.v[0] < 1512;
            if (!original && (step.v[0] < 0 || step.v[0] > 99)) throw std::runtime_error(where + ": Platz 0 bis 99");
        } else if (name == "cell") {
            need(2, 2);
            step.kind = ScriptStep::Kind::Cell;
            numbers();
        } else if (name == "cam") {
            need(2, 2);
            step.kind = ScriptStep::Kind::Camera;
            numbers();
        } else if (name == "follow") {
            need(0, 0);
            step.kind = ScriptStep::Kind::Follow;
        } else if (name == "zoom") {
            need(1, 1);
            step.kind = ScriptStep::Kind::Zoom;
            numbers();
        } else if (name == "shot") {
            need(1, 1);
            step.kind = ScriptStep::Kind::Shot;
            step.text = args[0];
        } else if (name == "quit") {
            need(0, 0);
            step.kind = ScriptStep::Kind::Quit;
        } else if (name == "attack") {
            need(0, 1);
            step.kind = ScriptStep::Kind::Attack;
            numbers();
        } else if (name == "spawn") {
            need(3, 4);
            step.kind = ScriptStep::Kind::Spawn;
            numbers();
            step.text = args.size() > 3 ? args[3] : std::string("1");  // Zahl der Kreaturen
        } else if (name == "weather") {
            // weather rain|fog|snow [STÄRKE] oder none; "release" gibt es wieder an die Sektoren (#3713)
            need(1, 2);
            if (args[0] != "rain" && args[0] != "fog" && args[0] != "snow" && args[0] != "none" && args[0] != "release")
                throw std::runtime_error(where + ": \"weather\" erwartet rain, fog, snow, none oder release");
            step.kind = ScriptStep::Kind::Weather;
            step.text = args[0];
            step.v[0] = 60;
            if (args.size() > 1 && !parse_num(args[1], step.v[0]))
                throw std::runtime_error(where + ": \"" + args[1] + "\" ist keine Zahl");
        } else if (name == "fx") {
            // fx VARIANTE [RRGGBB]: Funken, Ringe oder Rauch des Partikelbefehls am Helden (#3713); Farbe in hex
            need(1, 2);
            step.kind = ScriptStep::Kind::Effect;
            if (!parse_num(args[0], step.v[0]))
                throw std::runtime_error(where + ": \"" + args[0] + "\" ist keine Zahl");
            step.v[1] = 0xFF2020;
            if (args.size() > 1) step.v[1] = double(std::strtoul(args[1].c_str(), nullptr, 16));
        } else if (name == "type" || name == "say") {
            if (args.empty()) throw std::runtime_error(where + ": \"" + name + "\" erwartet einen Text");
            step.kind = name == "type" ? ScriptStep::Kind::Type : ScriptStep::Kind::Say;
            for (size_t i = 0; i < args.size(); ++i) step.text += (i ? " " : "") + args[i];
        } else {
            throw std::runtime_error(where + ": unbekannter Befehl \"" + name + "\"");
        }
        out.push_back(step);
    }
    return out;
}

void ScriptPlayer::click_states(float x, float y, std::deque<Micro>& out) const {
    Micro m;
    m.has_pointer = true;
    m.x = x;
    m.y = y;
    out.push_back(m);  // hinfahren (Menü: Knopf unter der Maus)
    m.left = true;
    out.push_back(m);  // drücken
    m.left = false;
    out.push_back(m);  // loslassen
}

void ScriptPlayer::expand(const ScriptStep& s) {
    Micro m;
    m.step = s;
    switch (s.kind) {
        case ScriptStep::Kind::Click:
            click_states(float(s.v[0]), float(s.v[1]), queue_);
            break;
        case ScriptStep::Kind::Move: {
            Micro mv;
            mv.has_pointer = true;
            mv.x = float(s.v[0]);
            mv.y = float(s.v[1]);
            queue_.push_back(mv);
            break;
        }
        case ScriptStep::Kind::Press: {
            Micro mv;
            mv.has_pointer = true;
            mv.x = float(s.v[0]);
            mv.y = float(s.v[1]);
            queue_.push_back(mv);
            mv.left = true;
            queue_.push_back(mv);
            break;
        }
        case ScriptStep::Kind::Release:
            queue_.push_back(Micro());
            break;
        case ScriptStep::Kind::RPress: {
            Micro mv;
            mv.has_pointer = true;
            mv.x = float(s.v[0]);
            mv.y = float(s.v[1]);
            queue_.push_back(mv);
            mv.right = true;
            queue_.push_back(mv);
            break;
        }
        case ScriptStep::Kind::RRelease:
            queue_.push_back(Micro());
            break;
        case ScriptStep::Kind::Shift: {
            Micro sm;
            sm.shift = int(s.v[0]);
            sm.left = left_;
            sm.right = right_;
            queue_.push_back(sm);
            break;
        }
        case ScriptStep::Kind::Tab: {
            Micro tm;
            tm.tab = int(s.v[0]);
            tm.left = left_;
            tm.right = right_;
            queue_.push_back(tm);
            break;
        }
        case ScriptStep::Kind::Target:
        case ScriptStep::Kind::VClick:
        case ScriptStep::Kind::Hero:
        case ScriptStep::Kind::Cell:
            m.op = Micro::Op::Locate;
            queue_.push_back(m);
            break;
        case ScriptStep::Kind::Key:
            m.key = s.text;
            queue_.push_back(m);
            m.key.clear();
            queue_.push_back(m);
            break;
        case ScriptStep::Kind::Walk:
        case ScriptStep::Kind::Camera:
        case ScriptStep::Kind::Follow:
        case ScriptStep::Kind::Zoom:
        case ScriptStep::Kind::Say:
        case ScriptStep::Kind::Attack:
        case ScriptStep::Kind::Spawn:
        case ScriptStep::Kind::Weather:
        case ScriptStep::Kind::Effect:
        case ScriptStep::Kind::Teleport:
        case ScriptStep::Kind::Save:
        case ScriptStep::Kind::Load:
        case ScriptStep::Kind::Trace:
            m.op = Micro::Op::Game;
            queue_.push_back(m);
            break;
        case ScriptStep::Kind::Type:
            m.typed = s.text;
            queue_.push_back(m);
            break;
        case ScriptStep::Kind::Shot:
            m.op = Micro::Op::Shot;
            queue_.push_back(m);
            break;
        case ScriptStep::Kind::Quit:
            m.op = Micro::Op::Quit;
            queue_.push_back(m);
            break;
        case ScriptStep::Kind::Await:
            break;
    }
}

ScriptFrame ScriptPlayer::frame(int32_t now_ms, const std::string& state, const Locator& locate) {
    waiting_.clear();
    // Fällige Schritte erst, wenn alle Teilschritte des vorigen abgespielt sind (Reihenfolge bleibt erhalten).
    while (queue_.empty() && next_ < steps_.size()) {
        const ScriptStep& s = steps_[next_];
        const int32_t due = s.absolute ? s.time_ms + start_shift_ : last_fire_ + s.time_ms;
        if (now_ms < due) break;
        if (s.kind == ScriptStep::Kind::Await) {
            if (state != s.text) {
                waiting_ = s.text;
                break;
            }
            // Absolute Zeiten danach zählen ab hier weiter.
            if (now_ms > due) start_shift_ += now_ms - due;
        }
        last_fire_ = now_ms;
        expand(s);
        ++next_;
    }

    ScriptFrame f;
    while (!queue_.empty()) {
        Micro m = queue_.front();
        queue_.pop_front();
        if (m.op == Micro::Op::Locate) {
            float x = 0, y = 0;
            if (!locate || !locate(m.step, x, y)) {
                f.messages.push_back("Skript: Ziel nicht gefunden (" +
                                     (m.step.text.empty() ? std::string("Punkt/Figur/Zelle") : m.step.text) + ")");
                continue;
            }
            std::deque<Micro> clicks;
            if (m.step.kind == ScriptStep::Kind::Target && m.step.v[2] > 0) {  // move hud:NAME: nur hinfahren
                Micro mv;
                mv.has_pointer = true;
                mv.x = x, mv.y = y;
                clicks.push_back(mv);
            } else {
                click_states(x, y, clicks);
            }
            queue_.insert(queue_.begin(), clicks.begin(), clicks.end());
            continue;
        }
        if (m.op == Micro::Op::State) {
            if (m.has_pointer) {
                mx_ = m.x;
                my_ = m.y;
            }
            left_ = m.left;
            right_ = m.right;
            if (m.shift >= 0) shift_ = m.shift != 0;
            if (m.tab >= 0) tab_ = m.tab != 0;
            f.typed += m.typed;
            if (m.key.compare(0, kPress.size(), kPress) == 0) f.press = parse_key_press(m.key.substr(kPress.size()));
            if (m.key == "esc")
                f.esc = true;
            else if (m.key == "enter")
                f.enter = true;
            else if (m.key == "space")
                f.space = true;
            else if (m.key == "up")
                f.up = true;
            else if (m.key == "down")
                f.down = true;
            else if (m.key == "left")
                f.left_key = true;
            else if (m.key == "right")
                f.right_key = true;
            else if (m.key == "i")
                f.key_i = true;
            else if (m.key == "c")
                f.key_c = true;
            else if (m.key == "l")
                f.key_l = true;
            else if (m.key == "h")
                f.key_h = true;
            else if (m.key == "f10")
                f.key_f10 = true;
            else if (m.key == "pgup")
                f.page_up = true;
            else if (m.key == "pgdn")
                f.page_down = true;
            else if (m.key == "m")
                f.key_m = true;
            else if (m.key == "backspace")
                f.backspace = true;
            else if (m.key == "delete")
                f.del = true;
        } else if (m.op == Micro::Op::Game) {
            f.game.push_back(m.step);
            continue;  // Spielbefehle brauchen kein eigenes Bild
        } else if (m.op == Micro::Op::Shot) {
            f.shots.push_back(m.step.text);
            continue;
        } else if (m.op == Micro::Op::Quit) {
            f.quit = true;
        }
        break;  // ein Teilschritt je Bild
    }
    f.pointer = mx_ >= 0;
    f.mouse_x = mx_;
    f.mouse_y = my_;
    f.left = left_;
    f.right = right_;
    f.shift = shift_;
    f.tab = tab_;
    return f;
}

}  // namespace sacred::flow
