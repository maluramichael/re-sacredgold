// Tests named after what players reported for a game of the family (re-playbook, chapter "Player reports").
// report_no_original_content is a check of the repository, not of the program: tools/check_original_content.py, run by
// tools/check.py and tools/test_tools.py. report_readme needs no test.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "core/file.h"
#include "core/folders.h"
#include "core/log.h"
#include "game_check.h"
#include "gamedata/sound_bank.h"
#include "gfx/viewport.h"
#include "platform/clock.h"
#include "platform/key_repeat.h"
#include "re/sha256.h"
#include "run_game.h"
#include "sacred.h"
#include "ui/settings.h"
#include "video/movie_player.h"
#include "video/movie_table.h"
#include "video/wmv_file.h"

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
        re::make_dirs(dir);
        for (const std::string& f : folders) re::make_dirs(path_join(dir, f));
        for (const std::string& f : files) check(re::write_file(path_join(dir, f), std::string()), "written: " + f);
    }
    ~FakeGame() {
        for (const std::string& f : files) re::remove_file(path_join(dir, f));
        for (size_t i = folders.size(); i-- > 0;) re::remove_dir(path_join(dir, folders[i]));
        re::remove_dir(dir);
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

// The start of a WMV file: the ASF header object with the file properties, which say the file has `declared` bytes.
std::vector<uint8_t> wmv_header(uint64_t declared) {
    constexpr uint8_t kHeader[16] = {0x30, 0x26, 0xB2, 0x75, 0x8E, 0x66, 0xCF, 0x11,
                                     0xA6, 0xD9, 0x00, 0xAA, 0x00, 0x62, 0xCE, 0x6C};
    constexpr uint8_t kProperties[16] = {0xA1, 0xDC, 0xAB, 0x8C, 0x47, 0xA9, 0xCF, 0x11,
                                         0x8E, 0xE4, 0x00, 0xC0, 0x0C, 0x20, 0x53, 0x65};
    constexpr uint64_t kPropertiesSize = 104, kFileStart = 30;
    std::vector<uint8_t> out(kFileStart + kPropertiesSize, 0);
    const auto put = [&out](size_t at, uint64_t value) {
        for (int i = 0; i < 8; ++i) out[at + i] = uint8_t(value >> (8 * i));
    };
    std::copy(std::begin(kHeader), std::end(kHeader), out.begin());
    put(16, out.size());
    out[24] = 1;  // one object inside
    std::copy(std::begin(kProperties), std::end(kProperties), out.begin() + kFileStart);
    put(kFileStart + 16, kPropertiesSize);
    put(kFileStart + 40, declared);
    return out;
}

// tick_ms() `ms` after a moment 100 ms before it wraps, 49.7 days after the start of the system.
uint32_t tick_at(uint32_t ms) {
    return uint32_t(uint64_t(0xffffffffu - 100) + ms);
}

// The player refuses the file and says why.
void check_refused(const std::string& file, const std::string& what) {
    MoviePlayer player;
    MovieOpenOptions opt;
    opt.audio = MovieAudio::Off;
    std::string error;
    const bool refused = !player.open(file, opt, &error) && !player.is_open();
    check(refused && !error.empty(), what + " is refused: " + error);
}

// Lines of the log that say a film was skipped and name this file (the film's case is that of the original's names).
int skip_lines(std::string log, const std::string& file) {
    std::transform(log.begin(), log.end(), log.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; });
    int count = 0;
    for (size_t start = 0; start < log.size();) {
        const size_t end = (std::min)(log.find('\n', start), log.size());
        const std::string line = log.substr(start, end - start);
        if (line.find("übersprungen") != std::string::npos && line.find(file) != std::string::npos) ++count;
        start = end + 1;
    }
    return count;
}

// The game with a mod that replaces both company logos of the GOG release by broken files: both are skipped with one
// log line each and the flow reaches the menu.
void check_broken_films_in_the_game(const std::string& game_dir, const std::vector<uint8_t>& broken,
                                    const std::vector<uint8_t>& cut) {
    const std::string exe = sacred::test::game_program();
    if (!file_exists(exe)) {
        check(false, exe + " is missing (tools/build.py, build-mac.sh)");
        return;
    }
    const std::string mods = path_join(temp_directory(), "sacred_test_broken_films");
    const std::string mod = path_join(mods, "films"), movie = path_join(mod, "movie");
    const std::string ascaron = path_join(movie, "ascaron.wmv"), oem = path_join(movie, "oem.wmv");
    const std::string order = path_join(mods, "load_order.txt"), ini = path_join(mods, "sacred.ini");
    re::make_dirs(mods);
    re::make_dirs(mod);
    re::make_dirs(movie);
    write_file(order, {'f', 'i', 'l', 'm', 's', '\n'});
    const std::string settings = "skip_intro = 0\n";
    write_file(ini, std::vector<uint8_t>(settings.begin(), settings.end()));
    write_file(ascaron, broken);
    write_file(oem, cut);

    bool ended = false;
    const std::string log = sacred::test::run_game(
        {exe, "-data", game_dir, "-mods", mods, "-ini", ini, "-background", "-script", "await menu; +500:quit"}, ended);
    check(ended, "game with broken films reaches the menu and ends");
    for (const char* name : {"films/movie/ascaron.wmv", "films/movie/oem.wmv"}) {
        const int lines = skip_lines(log, name);
        check(lines == 1, std::string(name) + ": one log line that it is skipped, found " + std::to_string(lines));
    }

    for (const std::string& f : {ascaron, oem, order, ini}) re::remove_file(f);
    for (const std::string& d : {movie, mod, mods}) re::remove_dir(d);
}

}  // namespace

// The German retail edition keeps its texts under scripts/de/, and a missing file is named.
SACRED_TEST(report_other_edition) {
    const FakeGame game("sacred_test_report_edition", "de");
    const GameCheck c = check_game_dir(to_fs(game.dir));
    check(c.state == GameState::Unknown, "German texts: found, unknown edition, missing: " + from_fs(c.missing));
    check(c.text_sha256 == re::sha256_file(path_join(game.dir, "scripts/de/global.res")),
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
    // the log stays open (anvil has no close) and is flushed line by line
    const std::vector<uint8_t> bytes = read_file(file);
    const std::string text(bytes.begin(), bytes.end());
    check(text.rfind("re-sacredgold 9.9.9", 0) == 0, "version first: " + text);
    check(text.find("System: ") != std::string::npos && text.find("version unknown") == std::string::npos,
          "system: " + text);
    check(text.find("Edition: unknown (Sacred.exe missing, global.res e3b0c442") != std::string::npos,
          "edition with hashes: " + text);
}

// A program folder without write rights: settings and log go to the user folder, what was beside the program comes
// along.
SACRED_TEST(report_folder_names_no_write_rights) {
    const std::string program = path_join(temp_directory(), "sacred_test_ro_program");
    const std::string user = path_join(temp_directory(), "sacred_test_ro_user");
    const std::string beside = path_join(program, "sacred.ini"), moved = path_join(user, "sacred.ini");
    re::make_dirs(program);
    re::make_dirs(user);
    re::remove_file(moved);
    write_file(beside, {'x'});
    check(player_file(program, user, ProgramFolder::Writable, "sacred.ini") == beside, "writable: beside the program");
    check(!file_exists(moved), "writable: nothing is copied");
    check(player_file(program, user, ProgramFolder::ReadOnly, "sacred.log") == path_join(user, "sacred.log"),
          "read only: log");
    check(player_file(program, user, ProgramFolder::ReadOnly, "sacred.ini") == moved, "read only: settings");
    check(read_file(moved) == std::vector<uint8_t>{'x'}, "read only: the settings come along");
    write_file(moved, {'y'});
    check(player_file(program, user, ProgramFolder::Writable, "sacred.ini") == moved, "a file in the user folder wins");
    check(read_file(moved) == std::vector<uint8_t>{'y'}, "and is not overwritten");
    for (const std::string& f : {beside, moved}) re::remove_file(f);
    for (const std::string& d : {program, user}) re::remove_dir(d);
}

// The launcher points at the log the engine writes (app/main.cpp).
SACRED_TEST(report_start_failure_names_log) {
    const re::launcher::Info info = launcher::info();
    check(info.log_file == "sacred.log", "log file: " + info.log_file);
    check(info.id == kAppId, "the same user folder as the engine: " + info.id);
}

// Weeks without a restart of the PC: the clock stays exact and a held key still repeats when tick_ms wraps.
SACRED_TEST(report_long_uptime) {
    constexpr uint64_t kPerSecond = 10000000;  // QueryPerformanceFrequency of current Windows
    const uint64_t start = uint64_t(28) * 24 * 3600 * kPerSecond;
    const double step = counter_seconds(start, start + kPerSecond / 1000, kPerSecond);
    check(std::fabs(step - 0.001) < 1e-12, "1 ms after 28 days: " + std::to_string(step));
    check(high_res_frequency() > 1000, "the counter is fine enough for milliseconds");

    KeyRepeat key;
    key.press(tick_at(0));
    check(!key.due(tick_at(399)), "not again before 400 ms");
    check(key.due(tick_at(400)), "again after 400 ms, across the wrap");
    check(!key.due(tick_at(449)), "not again before 50 ms more");
    check(key.due(tick_at(450)), "again after 50 ms more");
}

// A film that is broken or cut short is skipped and the game goes on.
SACRED_TEST(report_movies) {
    const std::string dir = temp_directory();
    const std::string random = path_join(dir, "sacred_test_random.wmv"), cut = path_join(dir, "sacred_test_cut.wmv");
    std::vector<uint8_t> noise(100);
    for (size_t i = 0; i < noise.size(); ++i) noise[i] = uint8_t(i * 151 + 7);
    write_file(random, noise);
    check(!wmv_fault(random).empty(), "100 random bytes: " + wmv_fault(random));
    check_refused(random, "100 random bytes");

    write_file(cut, wmv_header(1000000));
    check(wmv_fault(cut).find("cut short") != std::string::npos, "header of a longer file: " + wmv_fault(cut));
    check_refused(cut, "a cut film");
    write_file(cut, wmv_header(134));
    check(wmv_fault(cut).empty(), "a complete header passes: " + wmv_fault(cut));
    re::remove_file(random);
    re::remove_file(cut);
}

// The same with the real films of the game, in the player and in the running game.
SACRED_TEST_DATA(report_movies_of_the_game) {
    for (const ShippedMovie& m : shipped_movies()) {
        const std::string file = path_join(path_join(game_dir, "movie"), m.file);
        if (file_exists(file)) check(wmv_fault(file).empty(), std::string(m.file) + ": " + wmv_fault(file));
    }
    std::string why;
    if (!movies_available(&why)) {
        std::printf("übersprungen: Filme nicht abspielbar (%s)\n", why.c_str());
        return;
    }
    std::vector<uint8_t> half = read_file(path_join(path_join(game_dir, "movie"), "oem.wmv"));
    half.resize(half.size() / 2);
    const std::string cut = path_join(temp_directory(), "sacred_test_half.wmv");
    write_file(cut, half);
    check(wmv_fault(cut).find("cut short") != std::string::npos, "half of oem.wmv: " + wmv_fault(cut));
    check_refused(cut, "half of oem.wmv");
    re::remove_file(cut);

    check_broken_films_in_the_game(game_dir, std::vector<uint8_t>(100, 0x5a), half);
}
