"""uv run --no-project python -I tools/test_tools.py      the logic of autopilot, check, check_names, machine, release and try"""
import importlib.util
import os
import struct
import sys
import tempfile
import unittest
import zlib
from pathlib import Path
from unittest import mock

TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS))
import autopilot  # noqa: E402
import check  # noqa: E402
import check_names  # noqa: E402
import check_original_content  # noqa: E402
import machine  # noqa: E402
import release  # noqa: E402
import sauber  # noqa: E402

# Not "import try": a keyword.
spec = importlib.util.spec_from_file_location("spot", TOOLS / "try.py")
spot = importlib.util.module_from_spec(spec)
spec.loader.exec_module(spot)


class Names(unittest.TestCase):
    def test_namespaces(self):
        text = ("namespace a::b {\nstruct One {\n  struct Inner {\nenum class Two : int {\nclass Forward;\n"
                "namespace c {\nclass Three final : One {\n}  // namespace c\nunion Four {\n}  // namespace a::b\nstruct Five {\n")
        self.assertEqual(check_names.type_names(text), {"a::b::One", "a::b::Two", "a::b::c::Three", "a::b::Four", "Five"})


class Check(unittest.TestCase):
    def test_steps(self):
        self.assertEqual(check.options([]).steps, ["format", "tidy", "asan", "affected", "linux"])
        self.assertEqual(check.options(["--full"]).steps, ["format", "tidy", "asan", "affected", "leak", "linux"])
        self.assertEqual(check.options(["--only", "format,tidy"]).steps, ["format", "tidy"])
        self.assertEqual(check.options(["--fix"]).steps, ["format"])

    def test_leaks(self):
        self.assertEqual(check.leak_problem("x\nleaks: 0 bytes in 900 measurements\n"), "")
        self.assertIn("nothing", check.leak_problem("x\n"))
        self.assertIn("12 bytes", check.leak_problem("leaks: 12 bytes in 5 measurements"))

    def test_anvil_tag(self):
        text = "FetchContent_Declare(anvil\n  GIT_REPOSITORY https://example.com/anvil.git\n  GIT_TAG %s)"
        self.assertEqual(check.anvil_problem(text % "v1.2.3"), "")
        self.assertIn("master", check.anvil_problem(text % "master"))
        self.assertIn("missing", check.anvil_problem(""))

    def test_sauber_and_check_sh_read_the_project_block(self):
        text = (TOOLS / "check.py").read_text(encoding="utf-8")
        for name, value in (("ARCH", check.ARCH), ("FOLDERS", check.FOLDERS), ("EXTENSIONS", check.EXTENSIONS)):
            self.assertEqual(sauber.check_setting(text, name), value)


class OriginalContent(unittest.TestCase):
    def test_report_no_original_content(self):
        problem = check_original_content.problem
        self.assertEqual(problem("engine/a.cpp", b"int x;  // __asm in a comment"), "")
        self.assertEqual(problem("engine/a.cpp", b"void f() { __asm { nop } }"), "inline assembly")
        self.assertEqual(problem("third_party/a.h", b"__asm { nop }"), "")
        self.assertIn("global.res", problem("tools/x.py", b'open(os.path.join(d, "global.res"), "wb")'))
        self.assertIn("Sacred.exe", problem("setup/x.cpp", b'CopyFileW(from, L"Sacred.exe", FALSE);'))
        self.assertEqual(problem("tools/x.py", b"shutil.copy2(BIN / 'sacred.exe', folder)"), "")
        self.assertIn("artwork", problem("launcher/art/new.png", b"\x89PNG"))
        self.assertEqual(problem("launcher/art/spine.png", b"\x89PNG"), "")
        self.assertEqual(check_original_content.main(), 0)


class GameFolder(unittest.TestCase):
    def test_own_then_main_work_tree_then_the_folder_of_build_mac(self):
        with tempfile.TemporaryDirectory() as temp:
            repo, main = Path(temp, "card"), Path(temp, "main")
            with (mock.patch.object(machine, "main_worktree", return_value=main),
                  mock.patch.dict(os.environ, {"SACRED_GAME_DIR": str(Path(temp, "mac"))})):
                with mock.patch.object(sys, "platform", "win32"):
                    self.assertEqual(machine.game_folder(repo), main / ".local/game")
                with mock.patch.object(sys, "platform", "darwin"):
                    self.assertEqual(machine.game_folder(repo), Path(temp, "mac"))
                    for folder in (main, repo):
                        (folder / ".local/game").mkdir(parents=True)
                        self.assertEqual(machine.game_folder(repo), folder / ".local/game")


class Autopilot(unittest.TestCase):
    def test_a_passed_run_stays_valid_only_for_files_outside_the_game(self):
        self.assertTrue(autopilot.unchanged(["docs/a.md", "launcher/x.cpp", "tests/test_a.cpp", "progress/verlauf.csv"]))
        for name in ("engine/game/a.cpp", "tests/playthrough/01_start.route", "tools/autopilot.py", "CMakeLists.txt"):
            self.assertFalse(autopilot.unchanged(["docs/a.md", name]), name)

    def test_video_duration_has_two_digit_hours(self):
        self.assertEqual(autopilot.duration(29.9), "00:00:29")
        self.assertEqual(autopilot.duration(10 * 3600 + 61), "10:01:01")

    def test_bmp_to_png(self):
        # 2 x 2 pixels, 24 bit, bottom line first: blue and green below, red and white above.
        pixels = bytes([255, 0, 0, 0, 255, 0, 0, 0, 0, 0, 255, 255, 255, 255, 0, 0])
        bmp = b"BM" + struct.pack("<IHHI", 54 + len(pixels), 0, 0, 54) + struct.pack("<IiiHHIIiiII", 40, 2, 2, 1, 24, 0, 0,
                                                                                    0, 0, 0, 0) + pixels
        got = autopilot.png(bmp)
        data = got[got.index(b"IDAT") + 4:got.index(b"IEND") - 8]
        self.assertEqual(zlib.decompress(data), bytes([0, 255, 0, 0, 255, 255, 255, 0, 0, 0, 255, 0, 255, 0]))


class Tools(unittest.TestCase):
    def test_exit_code_of_a_crash(self):
        self.assertEqual(machine.exit_code(0xC0000005), -1073741819)
        self.assertEqual(machine.exit_code(3), 3)

    def test_spots(self):
        text = "# c\na|first||\nb|second|-class 2 -tp 1,2|+1:key x\n"
        got = spot.spots(text)
        self.assertEqual(got["a"], ("first", [], spot.CLOSE))
        self.assertEqual(got["b"], ("second", ["-class", "2", "-tp", "1,2"], f"{spot.CLOSE}; +1:key x"))

    def test_tiles(self):
        self.assertEqual(spot.tiles(4, 1920, 1080), ["0,0,960,500", "960,0,960,500", "0,500,960,500", "960,500,960,500"])

    def test_github_address(self):
        self.assertEqual(release.github_repo("git@host:a/b.git\ngit@github.com:owner/name.git"), "owner/name")
        self.assertEqual(release.github_repo("git@host:a/b.git"), "")

    def test_release_text_and_testing_guide(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            (root / "docs").mkdir()
            (root / "tools").mkdir()
            (root / "README.md").write_text("# T\n\n> [!WARNING]\n> **New.** [a](docs/a.md), [b](#c)\n>\n> [d](https://d.de)\n\n"
                                            "[after](docs/x.md)\n", encoding="utf-8")
            (root / "tools/release-notes.md").write_text("Notes.\n", encoding="utf-8")
            (root / "docs/testing.md").write_text("[Release 0.19.0](x), not 10.20.0 or 0.20.01\n", encoding="utf-8")
            blob = "https://github.com/o/n/blob/master"
            self.assertEqual(release.release_text("o/n", root),
                             f"> [!WARNING]\n> **New.** [a]({blob}/docs/a.md), [b]({blob}/README.md#c)\n>\n> [d](https://d.de)\n\nNotes.\n")
            release.check_testing_guide("0.19.0", root)
            with self.assertRaisesRegex(SystemExit, "docs/testing.md"):
                release.check_testing_guide("0.20.0", root)
            (root / "README.md").write_text("# T\n", encoding="utf-8")
            with self.assertRaisesRegex(SystemExit, "README.md"):
                release.release_text("o/n", root)


if __name__ == "__main__":
    unittest.main()
