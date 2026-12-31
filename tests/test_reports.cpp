// Tests named after what players reported for a game of the family (re-playbook, chapter "Player reports").
// report_no_original_content is a check of the repository, not of the program: tools/check_original_content.py, run by
// tools/check.py and tools/test_tools.py. report_readme needs no test.
#include <cmath>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "core/file.h"
#include "core/log.h"
#include "game_check.h"
#include "gamedata/sound_bank.h"
#include "gfx/viewport.h"
#include "ui/settings.h"

using namespace sacred;
using namespace sacred::setup;
using sacred::test::check;

namespace {

// An installation as check_game_dir wants it, with empty files and the texts of the given language.
struct FakeGame {
    std::string dir;
    std::vector<std::string> folders;
    std::vector<std::string> files;

    FakeGame(const std::string& name, const std::string& language)
        : dir(path_join(temp_directory(), name)),
          folders{"PAK", "World", "scripts", "scripts/" + language},
          files{"PAK/texture.pak", "World/sectors.wldx", "scripts/" + language + "/global.res"} {
        make_directory(dir);
        for (const std::string& f : folders) make_directory(path_join(dir, f));
        for (const std::string& f : files) check(write_file_atomic(path_join(dir, f), {}), "written: " + f);
    }
    ~FakeGame() {
        for (const std::string& f : files) remove_file(path_join(dir, f));
        for (size_t i = folders.size(); i-- > 0;) remove_directory(path_join(dir, folders[i]));
        remove_directory(dir);
    }
    FakeGame(const FakeGame&) = delete;
    FakeGame& operator=(const FakeGame&) = delete;
    FakeGame(FakeGame&&) = delete;
    FakeGame& operator=(FakeGame&&) = delete;
};

bool near_to(float a, float b) {
    return std::fabs(a - b) < 0.01f;
}

// One corner of the screen and of the virtual area (bit 0 right, bit 1 bottom).
void check_corner(const UiScale& u, int corner, const std::string& name) {
    const bool right = corner & 1, bottom = corner & 2;
    const float vx = right ? float(u.virt_w) : 0.0f, vy = bottom ? float(u.virt_h) : 0.0f;
    const float sx = right ? float(u.screen_w) : 0.0f, sy = bottom ? float(u.screen_h) : 0.0f;
    const RectF centre = u.place(RectF{0, 0, float(u.virt_w), float(u.virt_h)});
    float x = 0, y = 0;
    u.to_virtual(right ? centre.x + centre.w : centre.x, bottom ? centre.y + centre.h : centre.y, x, y);
    check(near_to(x, vx) && near_to(y, vy), name + "corner of the interface back to virtual");
    // A screen corner lies on or outside the virtual area and maps back onto itself.
    u.to_virtual(sx, sy, x, y);
    check((right ? x >= vx - 0.01f : x <= 0.01f) && (bottom ? y >= vy - 0.01f : y <= 0.01f),
          name + "screen corner outside the centred interface");
    check(near_to(u.off_x + x * u.scale, sx) && near_to(u.off_y + y * u.scale, sy), name + "screen corner maps back");
    // Elements anchored at a corner sit in the screen corner.
    const Anchor anchor =
        bottom ? (right ? Anchor::BottomRight : Anchor::BottomLeft) : (right ? Anchor::TopRight : Anchor::TopLeft);
    const RectF p = u.place(RectF{vx, vy, 0, 0}, anchor);
    check(near_to(p.x, sx) && near_to(p.y, sy), name + "anchored corner reaches the screen corner");
}

void check_screen(int w, int h) {
    const std::string name = std::to_string(w) + "x" + std::to_string(h) + ": ";
    const RectI box = fit_letterbox(1024, 768, w, h);
    check(box.x >= 0 && box.y >= 0 && box.w > 0 && box.x + box.w <= w && box.y + box.h <= h,
          name + "letterbox inside the screen");
    check(near_to(pointer_in_picture(0, w, w), 0.5f) && near_to(pointer_in_picture(w - 1, w, w), float(w) - 0.5f),
          name + "mouse reaches both edges");
    const UiSettings def;
    constexpr bool kFitted = false;
    // The default factor 1.5 and the automatic fit.
    for (const float max_scale : {def.ui_scale, 0.0f}) {
        const UiScale u = make_ui_scale(w, h, 1024, 768, kFitted, max_scale);
        const RectF centre = u.place(RectF{0, 0, 1024, 768});
        check(centre.x >= 0 && centre.y >= 0 && centre.x + centre.w <= float(w) + 0.01f &&
                  centre.y + centre.h <= float(h) + 0.01f,
              name + "interface inside the screen");
        for (int corner = 0; corner < 4; ++corner) check_corner(u, corner, name);
    }
}

}  // namespace

// The German retail edition keeps its texts under scripts/de/, and a missing file is named.
SACRED_TEST(report_other_edition) {
    const FakeGame game("sacred_test_report_edition", "de");
    const GameCheck c = check_game_dir(to_fs(game.dir));
    check(c.state == GameState::Unknown, "German texts: found, unknown edition, missing: " + from_fs(c.missing));
    check(c.text_sha256 == sha256_file(to_fs(path_join(game.dir, "scripts/de/global.res"))),
          "the hash of the German text file");

    std::string message;
    try {
        constexpr bool kOriginalMode = true;
        const SoundBank bank(Vfs(game.dir, "", kOriginalMode));
    } catch (const std::exception& e) {
        message = e.what();
    }
    check(message.find("PAK/sound.pak") != std::string::npos, "the message names the missing file: " + message);
}

// The interface fits on 3440x1440 and 5120x1440 and the mouse reaches every edge.
SACRED_TEST(report_wide_screen) {
    check_screen(3440, 1440);
    check_screen(5120, 1440);
}

// The head of sacred.log names version, system and edition.
SACRED_TEST(report_start_failure_log) {
    const FakeGame game("sacred_test_report_log", "us");
    const std::string file = path_join(temp_directory(), "sacred_test_report.log");
    log_open(file);
    log_head("9.9.9");
    log_line("Edition: %s", edition_text(check_game_dir(to_fs(game.dir))).c_str());
    log_close();
    const std::vector<uint8_t> bytes = read_file(file);
    const std::string text(bytes.begin(), bytes.end());
    remove_file(file);
    check(text.rfind("re-sacredgold 9.9.9", 0) == 0, "version first: " + text);
    check(text.find("System: ") != std::string::npos && text.find("version unknown") == std::string::npos,
          "system: " + text);
    check(text.find("Edition: unknown (Sacred.exe missing, global.res e3b0c442") != std::string::npos,
          "edition with hashes: " + text);
}
