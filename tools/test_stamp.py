"""uv run --no-project python -I tools/test_stamp.py      the stamp that lets the pre-push gate skip the playthrough,
on a small git folder of its own: it is a cache in front of the gate, so it may only say "passed" for the run the gate
would play."""
import os
import shutil
import stat
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path
from unittest import mock

TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS))
import autopilot  # noqa: E402

# Below the work tree, ignored by git (AGENTS.md); each test removes its own folder.
SCRATCH = TOOLS.parent / ".local/tmp"
SOURCE = "engine/game/a.cpp"  # engine/ holds no file of its own, only folders


def remove(folder: Path) -> None:
    """git keeps its objects read only, which stops shutil.rmtree on Windows."""
    def writable(function, path, _):
        os.chmod(path, stat.S_IWRITE)
        function(path)
    shutil.rmtree(folder, onexc=writable)


def make(path: Path, text: str) -> Path:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8", newline="\n")
    return path


def tick() -> None:
    """Long enough for the clock of the file system to move on (NTFS takes the system time, 1 to 16 ms)."""
    time.sleep(0.05)


class Fixture(unittest.TestCase):
    """A committed work tree with a source file and a route, its build folder with a compiler and fetched sources, a
    game folder beside it, autopilot pointed at them."""

    def setUp(self):
        SCRATCH.mkdir(parents=True, exist_ok=True)
        self.root = Path(tempfile.mkdtemp(dir=SCRATCH))
        self.addCleanup(remove, self.root)
        # A hook hands GIT_DIR and friends on: git here must only ever see the folder of the test.
        env = mock.patch.dict(os.environ)
        env.start()
        self.addCleanup(env.stop)
        for name in [name for name in os.environ if name.startswith("GIT_")]:
            del os.environ[name]
        config = {"user.name": "test", "user.email": "test@example.invalid", "commit.gpgsign": "false",
                  "core.hooksPath": str(self.root / "no-hooks"), "core.autocrlf": "false"}
        os.environ["GIT_CONFIG_COUNT"] = str(len(config))
        for n, (key, value) in enumerate(config.items()):
            os.environ[f"GIT_CONFIG_KEY_{n}"], os.environ[f"GIT_CONFIG_VALUE_{n}"] = key, value
        self.repo = self.root / "repo"
        self.write(SOURCE, "int a;\n")
        self.write("tests/playthrough/01_start.route", "go 1 2\n")
        self.write("docs/a.md", "a\n")
        self.write(".gitignore", ".local/\n")
        self.git("init", "-q")
        self.commit()
        self.game = self.root / "game"
        make(self.game / "PAK/texture.pak", "pak")
        vs = self.root / "vs"
        self.compiler = make(vs / "VC/Tools/MSVC/14.16/bin/HostX64/x86/cl.exe", "cl")
        self.versions = make(vs / "VC/Auxiliary/Build/Microsoft.VCToolsVersion.v141.default.txt", "14.16\n")
        build = self.repo / ".local/build"
        self.cache = make(build / "CMakeCache.txt", f"CMAKE_HOME_DIRECTORY:INTERNAL={self.repo.as_posix()}\n"
                                                     f"CMAKE_GENERATOR_INSTANCE:INTERNAL={vs.as_posix()}\n"
                                                     "FETCHCONTENT_SOURCE_DIR_ANVIL:PATH=\nSACRED_VERSION:STRING=dev\n")
        make(build / "CMakeFiles/4.0.3/CMakeCXXCompiler.cmake",
             f'set(CMAKE_CXX_COMPILER "{self.compiler.as_posix()}")\n')
        self.anvil = make(build / "_deps/anvil-src/src/log.cpp", "int log;\n")
        for patch in (mock.patch.object(autopilot, "REPO", self.repo),
                      mock.patch.object(autopilot, "STAMP", self.repo / ".local/autopilot-passed.txt"),
                      mock.patch.object(autopilot.machine, "game_folder", return_value=self.game)):
            patch.start()
            self.addCleanup(patch.stop)

    def git(self, *args: str) -> str:
        return subprocess.run(["git", *args], cwd=self.repo, capture_output=True, encoding="utf-8",
                              check=True).stdout.strip()

    def write(self, name: str, text: str) -> Path:
        path = self.repo / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8", newline="\n")
        return path

    def commit(self) -> None:
        self.git("add", "-A")
        self.git("commit", "-q", "-m", "state")

    def edit_and_restore(self, path: Path | None = None, old_time: bool = False) -> None:
        """What an editor or git stash does: the file changes and comes back with the same content. With old_time also
        its write time, as cp -p or mv from a backup do."""
        path = path or self.repo / SOURCE
        old, before = path.read_bytes(), path.stat()
        tick()
        path.write_bytes(old + b"// edited\n")
        tick()
        path.write_bytes(old)
        if old_time:
            os.utime(path, ns=(before.st_atime_ns, before.st_mtime_ns))


class NewestWrite(Fixture):
    def test_a_quiet_tree_keeps_it(self):
        before = autopilot.newest_write()
        self.assertGreater(before, 0)
        (self.repo / SOURCE).read_bytes()
        self.assertEqual(autopilot.newest_write(), before)

    def test_an_edit_undone_during_the_run_moves_it(self):
        before = autopilot.newest_write()
        self.edit_and_restore()
        self.assertEqual(self.git("status", "--porcelain"), "", "the tree alone cannot tell")
        self.assertNotEqual(autopilot.newest_write(), before)

    def test_an_edit_put_back_with_its_old_write_time_moves_it(self):
        before = autopilot.newest_write()
        self.edit_and_restore(old_time=True)  # MSBuild does not rebuild it either
        self.assertNotEqual(autopilot.newest_write(), before)

    def test_a_source_file_made_and_removed_moves_it(self):
        for name in ("engine/game/b.cpp", "engine/new/b.cpp"):
            with self.subTest(name):
                before = autopilot.newest_write()
                tick()
                self.write(name, "int b;\n").unlink()
                self.assertNotEqual(autopilot.newest_write(), before, "CMake may have globbed it into the build")


class CleanTree(Fixture):
    def test_the_tree_of_a_clean_state(self):
        self.assertEqual(autopilot.clean_tree(), self.git("rev-parse", "HEAD^{tree}"))

    def test_nothing_with_changes(self):
        for why, change in (("an edit", lambda: self.write(SOURCE, "int b;\n")),
                            ("an untracked source file", lambda: self.write("engine/b.cpp", "int b;\n"))):
            with self.subTest(why):
                change()
                self.assertEqual(autopilot.clean_tree(), "")
                self.git("checkout", "-q", "--", ".")
                self.git("clean", "-qfd")

    def test_nothing_with_a_source_file_git_ignores(self):
        (self.repo / ".git/info").mkdir(exist_ok=True)
        (self.repo / ".git/info/exclude").write_text("b.cpp\n", encoding="utf-8")
        self.write("engine/game/b.cpp", "int b;\n")
        self.assertEqual(self.git("status", "--porcelain"), "", "git status alone does not see it")
        self.assertEqual(autopilot.clean_tree(), "")

    def test_an_ignored_file_outside_the_sources_does_not_count(self):
        self.write(".local/bin/sacred.log", "log\n")
        self.assertNotEqual(autopilot.clean_tree(), "")

    def test_nothing_with_an_edit_git_was_told_not_to_see(self):
        for flag in ("--assume-unchanged", "--skip-worktree"):
            with self.subTest(flag):
                self.git("update-index", flag, SOURCE)
                self.write(SOURCE, "int b;\n")
                self.assertEqual(self.git("status", "--porcelain"), "", "git status alone does not see it")
                self.assertEqual(autopilot.clean_tree(), "")
                self.git("update-index", flag.replace("--", "--no-"), SOURCE)
                self.git("checkout", "-q", "--", ".")

    def test_nothing_when_git_speaks_about_another_work_tree(self):
        other = self.root / "other"
        self.git("worktree", "add", "-q", str(other))
        os.environ["GIT_DIR"] = self.git("rev-parse", "--absolute-git-dir") + "/worktrees/other"
        os.environ["GIT_WORK_TREE"] = str(other)
        self.write(SOURCE, "int b;\n")  # this work tree is dirty, the other one is not
        self.assertEqual(autopilot.clean_tree(), "")


class MainNotes(Fixture):
    """autopilot.main with --build: the stamp after a passed run, the skip in the pre-push gate."""

    def setUp(self):
        super().setUp()
        program = self.repo / ".local/bin/sacred.exe"
        program.parent.mkdir(parents=True)
        program.write_bytes(b"exe")
        self.played = 0
        self.during = None  # what happens while the game runs
        for patch in (mock.patch.object(autopilot.machine, "WINDOWS", True),
                      mock.patch.object(autopilot.machine, "run"),  # the build
                      mock.patch.object(autopilot, "play", side_effect=self.play),
                      mock.patch.dict(os.environ)):
            patch.start()
            self.addCleanup(patch.stop)
        for name in ("SACRED_PLAY_ALL", "SACRED_PLAY_TO"):
            os.environ.pop(name, None)

    def play(self, *_) -> int:
        self.played += 1
        if self.during:
            self.during()
        return 0

    def main(self, *args: str) -> int:
        with mock.patch("sys.stdout", new=open(os.devnull, "w", encoding="utf-8")) as out:
            self.addCleanup(out.close)
            return autopilot.main(["--build", "--bin", str(autopilot.REPO / ".local/bin"), *args])

    def test_a_quiet_passed_run_is_noted_and_the_gate_skips_it(self):
        self.assertEqual(self.main("--if-data"), 0)
        self.assertEqual(self.played, 1)
        self.assertTrue(autopilot.STAMP.is_file())
        with mock.patch.object(autopilot, "newest_write") as looked:
            self.assertEqual(self.main("--if-data"), 0)
        self.assertEqual(self.played, 1, "the gate played a state that had passed")
        self.assertFalse(looked.called, "the skip reads no times of files")

    def test_an_edit_undone_during_the_run_is_not_noted(self):
        self.during = self.edit_and_restore
        self.assertEqual(self.main("--if-data"), 0)
        self.assertFalse(autopilot.STAMP.is_file(), "a run of other sources stands for this tree")
        self.during = None
        self.main("--if-data")
        self.assertEqual(self.played, 2)

    def test_the_stamp_stands_only_for_the_gates_own_run(self):
        self.main("--if-data")
        for why, args, env in (("the whole way", [], {"SACRED_PLAY_ALL": "1"}), ("another end", ["--to", "02_x"], {}),
                               ("another seed", ["--seed", "2"], {}), ("another class", ["--class", "2"], {})):
            with self.subTest(why), mock.patch.dict(os.environ, env):
                played = self.played
                self.main("--if-data", *args)
                self.assertEqual(self.played, played + 1)

    def test_whatever_else_the_gate_reads_plays_again(self):
        self.main("--if-data")
        ini = self.repo / ".local/bin/sacred.ini"
        # Each run passes and notes its state, so every change is measured against the one before.
        for why, change in (
                ("game data changed", lambda: (self.game / "PAK/texture.pak").write_bytes(b"new")),
                ("a game file added", lambda: make(self.game / "PAK/more.pak", "more")),
                ("a game file put back with its old write time", lambda: self.edit_and_restore(
                    self.game / "PAK/texture.pak", old_time=True)),
                ("the game folder of the main work tree instead of an own one", lambda: self.use_game(
                    self.root / "main-game")),
                ("a build option", lambda: self.cache.write_text(
                    self.cache.read_text().replace("STRING=dev", "STRING=1.0"))),
                ("the compiler updated in place, old write time", lambda: self.edit_and_restore(
                    self.compiler, old_time=True)),
                ("another default version of the tools", lambda: self.versions.write_text("14.17\n")),
                ("the fetched sources edited", lambda: self.anvil.write_text("int changed;\n")),
                ("sacred.ini beside the program", lambda: make(ini, "[x]\n")),
                ("sacred.ini changed", lambda: make(ini, "[y]\n")),
                ("a variable the game reads", lambda: os.environ.update(SACRED_PERF_TEST="1"))):
            with self.subTest(why):
                played = self.played
                tick()
                change()
                self.main("--if-data")
                self.assertEqual(self.played, played + 1)

    def use_game(self, folder: Path) -> None:
        shutil.copytree(self.game, folder)
        self.game = folder
        autopilot.machine.game_folder.return_value = folder

    def test_a_change_during_the_run_is_not_noted(self):
        for why, during in (("game data put back", lambda: self.edit_and_restore(self.game / "PAK/texture.pak",
                                                                                   old_time=True)),
                            ("the compiler put back", lambda: self.edit_and_restore(self.compiler, old_time=True)),
                            ("a build option put back", lambda: self.edit_and_restore(self.cache, old_time=True))):
            with self.subTest(why):
                autopilot.STAMP.unlink(missing_ok=True)
                self.during = during
                self.main("--if-data")
                self.assertFalse(autopilot.STAMP.is_file())

    def test_another_work_tree_plays(self):
        self.main("--if-data")
        other = self.root / "other"
        self.git("worktree", "add", "-q", str(other))
        shutil.copytree(self.repo / ".local", other / ".local")  # stamp and build folder, made for the first one
        with mock.patch.object(autopilot, "REPO", other), \
                mock.patch.object(autopilot, "STAMP", other / ".local/autopilot-passed.txt"):
            self.assertEqual(autopilot.clean_tree(), self.git("rev-parse", "HEAD^{tree}"), "the same tree")
            self.main("--if-data")
            self.assertEqual(self.played, 2, "a stamp of another work tree counted")
            self.main("--if-data")
            self.assertEqual(self.played, 3, "a run built in another work tree's build folder was noted")

    def test_a_change_to_the_routes_plays_again(self):
        self.main("--if-data")
        self.write("tests/playthrough/01_start.route", "go 3 4\n")
        self.commit()
        self.main("--if-data")
        self.assertEqual(self.played, 2)
        self.write("docs/a.md", "b\n")
        self.commit()
        self.main("--if-data")
        self.assertEqual(self.played, 2, "only a document changed")


if __name__ == "__main__":
    unittest.main()
