#pragma once
// The test script (-script, tools/play.py, commands: head of flow/script.h) in the application: it reads the script,
// gives the shell the input of each frame, carries out the commands for the game and writes the walk trace. The
// autopilot finds its named targets here too.
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "flow/script.h"
#include "game/session.h"
#include "walk_trace.h"

namespace sacred {

class Frontend;
class NetPlay;
class Renderer;
class SavePlay;
class SoundBank;
class WorldEffects;
struct RectF;
namespace flow {
class Soundtrack;
}
namespace hud {
class QuestBookWindow;
}
namespace interact {
class Interaction;
}

// The parts of the shell the script reaches. They live as long as the shell; what a unique_ptr holds comes and goes.
struct ScriptParts {
    // Only read.
    const std::unique_ptr<Renderer>& renderer;
    const std::unique_ptr<Frontend>& frontend;
    const std::unique_ptr<SoundBank>& bank;
    const hud::QuestBookWindow& book;
    // Changed by the commands.
    const std::unique_ptr<game::GameSession>& session;
    const std::unique_ptr<interact::Interaction>& interaction;
    const std::unique_ptr<NetPlay>& net;
    SavePlay& saves;
    WorldEffects& effects;
    flow::Soundtrack& soundtrack;
    game::View& view;
    bool& follow;  // the camera follows the hero
    std::function<void(int)> begin_load;
    std::function<void(const game::CellPos&)> teleport;
};

class ScriptDriver {
public:
    explicit ScriptDriver(ScriptParts parts) : parts_(std::move(parts)) {}

    // -script TEXT|@FILE and -script-input; throws when the script cannot be read.
    void read_args();
    bool on() const { return player_ != nullptr; }
    bool takes_input() const { return window_input_; }  // -script-input: mouse and keys of the window count as well

    // The input of this frame, only while on().
    flow::ScriptFrame frame(double flow_ms, const std::string& state);
    // The commands of a frame for the running game (ScriptFrame::game).
    void run_commands(const std::vector<flow::ScriptStep>& steps);
    // After the camera of the frame: a line of the walk trace, if the script has switched it on.
    void trace_frame();

    // The point of a named target on the screen; false when it is not there.
    bool target(const std::string& name, float& x, float& y) const;

private:
    void run_command(const flow::ScriptStep& st);
    void walk(const flow::ScriptStep& st);
    void attack(const flow::ScriptStep& st);
    void spawn(const flow::ScriptStep& st);
    void emit_effect(const flow::ScriptStep& st);
    void trace(const flow::ScriptStep& st);

    bool locate(const flow::ScriptStep& s, float& x, float& y) const;
    bool center(const RectF& v, float& x, float& y) const;
    bool locate_figure(int i, float& x, float& y) const;
    bool locate_hud(const std::string& name, float& x, float& y) const;
    bool locate_menu_entry(const std::string& name, float& x, float& y) const;

    ScriptParts parts_;
    std::unique_ptr<flow::ScriptPlayer> player_;
    bool window_input_ = false;
    WalkTrace trace_;
    int64_t now_ms_ = 0;  // time of the frame in the trace
};

}  // namespace sacred
