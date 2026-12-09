#include "mods/mod_scripts.h"

#include <algorithm>
#include <cstdio>
#include <exception>

#include "core/file.h"
#include "core/log.h"
#include "rules/random.h"

namespace sacred {

struct ModScripts::Script {
    std::string name;
    rules::Random random;  // die Folge dieses Mods (engine.random)
    std::unique_ptr<re::LuaHost> host;
};

namespace {

std::string native_path(std::string p) {
    std::replace(p.begin(), p.end(), '/', '\\');
    return p;
}

// Der Zufall der Engine ist 15 Bit breit; der Host will 32.
uint32_t random32(rules::Random& r) {
    const uint32_t a = uint32_t(r.next()), b = uint32_t(r.next()), c = uint32_t(r.next());
    return (a << 30) | (b << 15) | c;
}

}  // namespace

std::unique_ptr<ModScripts> ModScripts::load(const ModSet& mods, uint32_t seed) {
    std::unique_ptr<ModScripts> out(new ModScripts());
    ModScripts* self = out.get();
    const auto note = [self](const std::string& text) {
        self->messages_.push_back(text);
        log_line("Mod-Skript: %s", text.c_str());
    };
    const std::vector<ModInfo>& list = mods.mods();
    // Der unterste Mod zuerst: der oberste (der bei Daten gewinnt) kommt bei jedem Ereignis zuletzt an die Reihe.
    for (size_t k = list.size(); k-- > 0;) {
        const ModInfo& mod = list[k];
        const re::ScriptStatus status = mod.script_status();
        if (status == re::ScriptStatus::None) continue;
        if (status != re::ScriptStatus::Ok) {
            ++self->failed_to_load_;
            note(mod.name + ": " + re::script_status_text(status, mod.api, kLuaApiVersion));
            continue;
        }
        std::string source;
        try {
            const std::vector<uint8_t> raw = read_file(path_join(mod.dir, native_path(mod.script)));
            size_t start = (raw.size() >= 3 && raw[0] == 0xEF && raw[1] == 0xBB && raw[2] == 0xBF) ? 3 : 0;
            source.assign(raw.begin() + std::ptrdiff_t(start), raw.end());
        } catch (const std::exception& e) {
            ++self->failed_to_load_;
            note(mod.name + ": " + e.what());
            continue;
        }

        auto script = std::make_unique<Script>();
        script->name = mod.name;
        script->random.seed(seed * 2654435761u + uint32_t(k + 1) * 40503u);
        re::LuaHostOptions o;
        o.name = mod.name;
        o.api_version = kLuaApiVersion;
        o.known_events.assign(std::begin(kModEvents), std::end(kModEvents));
        rules::Random* rng = &script->random;
        o.random = [rng]() { return random32(*rng); };
        const std::string name = mod.name;
        o.log = [self, name](const std::string& line) {
            if (self->output_.size() < 1000)
                self->output_.push_back(name + ": " + line);  // Speicher für Tests, nicht endlos
            log_line("Mod %s: %s", name.c_str(), line.c_str());
        };
        o.report = [note, name](const re::LuaReport& r) {
            const char* what = r.kind == re::LuaFault::InstructionLimit ? "Befehlsgrenze überschritten"
                               : r.kind == re::LuaFault::MemoryLimit    ? "Speichergrenze überschritten"
                                                                        : "Fehler";
            note(name + " gestoppt (" + what + ", " + r.where + "): " + r.message);
        };
        script->host = std::make_unique<re::LuaHost>(o);
        if (script->host->usable()) script->host->load_script(mod.script, source);
        self->scripts_.push_back(std::move(script));
    }
    if (!self->scripts_.empty()) log_line("Mod-Skripte: %zu laufen, %zu gestoppt", self->running(), self->stopped());
    return out;
}

ModScripts::~ModScripts() = default;

size_t ModScripts::emit(const std::string& event, const std::vector<re::LuaValue>& args) {
    size_t called = 0;
    for (const auto& s : scripts_)
        if (s->host->usable() && s->host->handler_count(event) > 0) called += s->host->emit(event, args).called;
    return called;
}

void ModScripts::game_start() {
    emit("on_game_start", {});
}

void ModScripts::frame(double dt) {
    if (scripts_.empty()) return;
    emit("on_frame", {re::LuaValue::make_number(dt)});
}

size_t ModScripts::running() const {
    size_t n = 0;
    for (const auto& s : scripts_)
        if (s->host->usable()) ++n;
    return n;
}

size_t ModScripts::stopped() const {
    return failed_to_load_ + (scripts_.size() - running());
}

}  // namespace sacred
