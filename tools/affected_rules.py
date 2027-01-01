"""Table and settings of tools/affected.py for re-sacredgold (the engine is a copy of re-playbook templates/tools)."""

from pathlib import Path

EVERYTHING = "*"

ROOT = Path(__file__).resolve().parent.parent
SOURCES = r"(engine|app|launcher|setup|tests|third_party)/.+\.(cpp|h|inc|mm)$"  # C++ read for the include graph
INCLUDE_DIRS = ("engine", "launcher", "setup", "")  # after the folder of the including file
TESTS = r"tests/test_[^/]+\.cpp$"  # the test sources, each with its cases; run_game.cpp is a helper
CASE = r"^(?:SACRED_TEST|SACRED_TEST_DATA|RE_TEST|RE_TEST_DATA|RE_TEST_NEEDS)\((\w+)[,)]"
# Tests that start a program beside sacred_test need all its code. app/ is a glob in CMake, its preview files register
# themselves, so main.cpp does not reach all of them.
STARTS = {
    r"tests/test_(autopilot|movie_flow|playthrough|reports|teleporter)\.cpp$":
        tuple(sorted(p.relative_to(ROOT).as_posix() for p in (ROOT / "app").glob("*.cpp"))),
    r"tests/test_launcher\.cpp$": ("launcher/main.cpp",),
}
SMOKE = ()  # every case without game data runs anyway, in one process

# The normal build of the project, so --run finds what the work before it has built.
PROGRAM = {"win32": ".local/bin/sacred_test.exe", "darwin": ".local/bin-mac/sacred_test",
           "linux": ".local/bin-linux/sacred_test"}
BUILD = {"win32": [["uv", "run", "--no-project", "python", "-I", "tools/build.py", "--no-test"]],
         "darwin": [["sh", "tools/build-mac.sh"]], "linux": [["sh", "tools/build-linux.sh"]]}
# --record, Windows only: a Release build of its own with a linker map, which tells what each case ran. The tests start
# sacred.exe and the launcher beside sacred_test, so all three go into one folder, and they find the repo two folders
# above it (tests/test_mods.cpp repo_dir, app/autopilot_host.cpp), as from .local/bin.
RECORD_DIR = ".local/build-record"
RECORD_PROGRAM = f"{RECORD_DIR}/sacred_test.exe"
RECORD_BUILD = [["cmake", "-S", ".", "-B", RECORD_DIR, "-G", "Visual Studio 17 2022", "-A", "Win32", "-T", "v141_xp",
                 "-DCMAKE_EXE_LINKER_FLAGS_RELEASE=/INCREMENTAL:NO /MAP /OPT:REF /OPT:NOICF",
                 f"-DCMAKE_RUNTIME_OUTPUT_DIRECTORY_RELEASE={ROOT.as_posix()}/{RECORD_DIR}"],
                ["cmake", "--build", RECORD_DIR, "--config", "Release", "--target", "sacred_test", "sacred",
                 "re_sacredgold_launcher", "--", "/nologo", "/v:minimal", "/m:4", "/p:XPDeprecationWarning=false"]]
CACHE = {"win32": ".local/build/CMakeCache.txt", "darwin": ".local/build-mac/CMakeCache.txt",
         "linux": ".local/build-linux/CMakeCache.txt"}
GAME = ".local/game"  # in the main work tree
GAME_FILE = "PAK/texture.pak"
ENV = {"SACRED_BACKGROUND": "1", "SACRED_TEST_TIMEOUT_S": "3600"}
CASE_TIMEOUT_S = 3700

# (pattern at the start of the path, tests, reason); the first that matches wins. Tests: EVERYTHING, or a tuple of
# test sources and patterns of case names. A C++ source also selects what the record or the include graph gives.
RULES = (
    (r"docs/combat/kampfkuenste\.md$", ("^combat_arts_sounds_all$",), "its table of silent arts is read by the test"),
    (r"(docs|progress)/|[^/]+\.md$|(.*/)?LICENSE$|NOTICE$|symbols\.txt$|\.github/|\.githooks/|\.clang-format$|"
     r"(.*/)?\.clang-tidy$|\.clang-tidy-befund$|\.editorconfig$|\.gitignore$|\.git-blame-ignore-revs$|\.re-allow$|"
     r"\.recomp\.json$|\.decompbuddy\.json$|\.sauber-basis(-posix)?\.json$", (),
     "documentation and settings of the checks"),
    (r"(.*/)?CMakeLists\.txt$|cmake/|\.gitattributes$|tests/lsan\.supp$", EVERYTHING, "build system"),
    (r"tools/(affected|affected_rules|build|machine|check_names)\.py$|tools/build-(mac|linux)\.sh$", EVERYTHING,
     "builds or runs the tests"),
    (r"tools/", (), "tool, its own tests are tools/test_*.py"),
    (r"tests/playthrough/", ("tests/test_autopilot.cpp", "tests/test_playthrough.cpp"),
     "routes of the autopilot, read by the test and by sacred.exe"),
    (r"mods-example/", ("^mods_example$", "^lua_mod_example$"), "the example mods, loaded by the test"),
    (r"app/[^/]+\.cpp$", ("^launcher_switches$",), "read as text by the test"),
    (r"engine/ui/settings\.cpp$", ("^launcher_ini_keys$",), "read as text by the test"),
    (r"launcher/art/[^/]+\.png$", ("tests/test_launcher.cpp",), "picture built into the launcher"),
    (r"launcher/art/make_art\.py$", (), "draws the pictures of the launcher, a changed picture selects"),
    (r"(app|launcher)/.*\.(rc|ico|icns)$", (), "icons of the programs, no test reads them"),
    (r"setup/(setup\.cpp|resource\.h|setup\.(rc|manifest))$", (), "the setup program, no case starts it"),
    (r"master_server/|\.dockerignore$", (), "the master server, no case starts it"),
)
