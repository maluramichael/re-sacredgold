#include "game/test_script.h"

#include <cstdlib>
#include <sstream>
#include <stdexcept>

namespace sacred::game {
namespace {

std::vector<std::string> words(const std::string& s) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : s) {
        if (c == ' ' || c == ',' || c == '\t') {
            if (!cur.empty()) out.push_back(cur);
            cur.clear();
        } else {
            cur += c;
        }
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

bool number(const std::string& s, double& v) {
    char* end = nullptr;
    v = std::strtod(s.c_str(), &end);
    return end && *end == 0 && !s.empty();
}

}  // namespace

std::vector<ScriptStep> parse_test_script(const std::string& text) {
    std::vector<ScriptStep> out;
    int32_t time = 0;
    std::stringstream ss(text);
    std::string part;
    int index = 0;
    while (std::getline(ss, part, ';')) {
        ++index;
        size_t a = part.find_first_not_of(" \t");
        if (a == std::string::npos) continue;
        part = part.substr(a);
        auto fail = [&](const std::string& why) {
            throw std::runtime_error("Testskript, Schritt " + std::to_string(index) + " (\"" + part + "\"): " + why);
        };
        std::string body = part;
        if (part[0] == 't' || part[0] == '+') {
            const size_t colon = part.find(':');
            if (colon == std::string::npos) fail("Doppelpunkt nach der Zeit fehlt");
            const std::string t = part.substr(0, colon);
            double ms = 0;
            if (t[0] == 't') {
                if (t.size() < 3 || t[1] != '=' || !number(t.substr(2), ms)) fail("Zeit nicht lesbar");
                time = int32_t(ms);
            } else {
                if (!number(t.substr(1), ms)) fail("Zeit nicht lesbar");
                time += int32_t(ms);
            }
            body = part.substr(colon + 1);
        }
        const std::vector<std::string> w = words(body);
        if (w.empty()) fail("Befehl fehlt");
        ScriptStep s;
        s.time_ms = time;
        const std::string& cmd = w[0];
        int need_min = 0, need_max = 0;
        if (cmd == "click")
            s.kind = ScriptStep::Kind::Click, need_min = need_max = 2;
        else if (cmd == "cell")
            s.kind = ScriptStep::Kind::Cell, need_min = need_max = 2;
        else if (cmd == "walk")
            s.kind = ScriptStep::Kind::Walk, need_min = 2, need_max = 3;
        else if (cmd == "hero")
            s.kind = ScriptStep::Kind::Hero, need_min = 2, need_max = 3;
        else if (cmd == "cam")
            s.kind = ScriptStep::Kind::Camera, need_min = need_max = 2;
        else if (cmd == "follow")
            s.kind = ScriptStep::Kind::Follow;
        else if (cmd == "zoom")
            s.kind = ScriptStep::Kind::Zoom, need_min = need_max = 1;
        else if (cmd == "shot")
            s.kind = ScriptStep::Kind::Shot;
        else if (cmd == "quit")
            s.kind = ScriptStep::Kind::Quit;
        else
            fail("unbekannter Befehl \"" + cmd + "\"");
        if (s.kind == ScriptStep::Kind::Shot) {
            if (w.size() != 2) fail("shot braucht genau einen Dateinamen");
            s.text = w[1];
        } else {
            const int n = int(w.size()) - 1;
            if (n < need_min || n > need_max) fail("falsche Anzahl Werte");
            for (int i = 0; i < n; ++i)
                if (!number(w[size_t(i) + 1], s.v[i])) fail("Wert \"" + w[size_t(i) + 1] + "\" ist keine Zahl");
            s.count = n;
        }
        out.push_back(s);
    }
    return out;
}

std::vector<ScriptStep> TestScriptPlayer::due(int32_t now_ms) {
    std::vector<ScriptStep> out;
    while (next_ < steps_.size() && steps_[next_].time_ms <= now_ms) out.push_back(steps_[next_++]);
    return out;
}

}  // namespace sacred::game
