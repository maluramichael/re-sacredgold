"""uv run --no-project python -I tools/test_build.py      when a full test run of tools/build.py stands for the autopilot gate"""
import contextlib
import json
import os
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS))
import build  # noqa: E402

TREE = "1" * 40
WRITTEN = 1_000
KEY = "k" * 64
GAME = Path("game")


class PlaythroughPassed(unittest.TestCase):
    def results(self, content: object) -> bool:
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "test-results.json"
            path.write_text(content if isinstance(content, str) else json.dumps(content), encoding="utf-8")
            return build.playthrough_passed(path)

    def test_passed(self):
        self.assertTrue(self.results({"failures": 0, "cases": {"autopilot_playthrough": True, "a": True}}))

    def test_failed_or_missing(self):
        for why, content in (("failed", {"failures": 0, "cases": {"autopilot_playthrough": False}}),
                              ("other failures", {"failures": 1, "cases": {"autopilot_playthrough": True}}),
                              ("skipped without game data",
                               {"failures": 0, "cases": {"a": True}, "skipped": ["autopilot_playthrough"]}),
                              ("broken file", "{broken")):
            with self.subTest(why):
                self.assertFalse(self.results(content))
        self.assertFalse(build.playthrough_passed(Path(tempfile.gettempdir()) / "no-such-folder/test-results.json"))


class NotePlaythrough(unittest.TestCase):
    def note(self, before: str = TREE, after: str = TREE, written_after: int = WRITTEN, key: str = KEY,
             key_after: str = KEY, game: Path = GAME, env: dict | None = None, passed: bool = True) -> list:
        with mock.patch.object(build.autopilot, "clean_tree", return_value=after), \
                mock.patch.object(build.autopilot, "newest_write", return_value=written_after), \
                mock.patch.object(build.autopilot, "inputs", return_value=key_after), \
                mock.patch.object(build.autopilot, "note_passed") as noted, \
                mock.patch.object(build.machine, "game_folder", return_value=GAME), \
                mock.patch.object(build, "playthrough_passed", return_value=passed), \
                mock.patch.dict(os.environ, env or {}, clear=False):
            if not env:
                os.environ.pop("SACRED_PLAY_TO", None)
            build.note_playthrough(before, WRITTEN, key, game)
            return noted.call_args_list

    def test_notes_the_tree_of_a_clean_passed_run(self):
        self.assertEqual(self.note(), [mock.call(TREE, KEY)])

    def test_never_for_another_state(self):
        for why, kwargs in (("uncommitted changes at the start", {"before": ""}),
                             ("uncommitted changes at the end", {"after": ""}),
                             ("a commit during the run", {"after": "2" * 40}),
                            ("a file edited and restored during the run", {"written_after": WRITTEN + 1}),
                             ("no build folder of this work tree", {"key": "", "key_after": ""}),
                             ("game data or build folder changed during the run", {"key_after": "2" * 64}),
                             ("another game folder than the gate's", {"game": Path("other")}),
                             ("another end than the gate's", {"env": {"SACRED_PLAY_TO": "02_kapelle"}}),
                             ("the playthrough did not pass", {"passed": False})):
            with self.subTest(why):
                self.assertEqual(self.note(**kwargs), [])

    def test_the_end_handed_to_the_case_is_the_gate_end(self):
        self.assertEqual(self.note(env={"SACRED_PLAY_TO": build.autopilot.GATE_END}), [mock.call(TREE, KEY)])
        # The gate moves on: the full run tells the case the new end, and a run to the old one no longer counts.
        with mock.patch.object(build.autopilot, "GATE_END", "29_feuer"):
            self.assertEqual(self.full_run_plays_to(), "29_feuer")
            self.assertEqual(self.note(env={"SACRED_PLAY_TO": "29_feuer"}), [mock.call(TREE, KEY)])
            self.assertEqual(self.note(env={"SACRED_PLAY_TO": "28_luft"}), [])

    def full_run_plays_to(self) -> str | None:
        """SACRED_PLAY_TO as sacred_test sees it in a full run of build.main."""
        seen = []
        with mock.patch.dict(os.environ, clear=False), \
                mock.patch.object(build.machine, "WINDOWS", True), \
                mock.patch.object(build.machine, "below_normal"), \
                mock.patch.object(build.machine, "game_folder", return_value=GAME), \
                mock.patch.object(build.machine, "mutex", return_value=contextlib.nullcontext()), \
                mock.patch.object(build.check_names, "main"), \
                mock.patch.object(build.autopilot, "clean_tree", return_value=TREE), \
                mock.patch.object(build.autopilot, "newest_write", return_value=WRITTEN), \
                mock.patch.object(build.autopilot, "inputs", return_value=KEY), \
                mock.patch.object(build, "build"), \
                mock.patch.object(build, "note_playthrough"), \
                mock.patch.object(build, "run", side_effect=lambda *_, **__: seen.append(os.getenv("SACRED_PLAY_TO"))):
            os.environ.pop("SACRED_PLAY_TO", None)
            os.environ.pop("SACRED_PLAY_ALL", None)
            build.main([])
        self.assertEqual(len(seen), 1)
        return seen[0]

    def test_an_end_of_your_own_wins(self):
        for why, env, want in (("SACRED_PLAY_ALL", {"SACRED_PLAY_ALL": "1"}, None),
                               ("SACRED_PLAY_TO", {"SACRED_PLAY_TO": "02_kapelle"}, "02_kapelle")):
            with self.subTest(why), mock.patch.dict(os.environ, env, clear=False):
                if "SACRED_PLAY_TO" not in env:
                    os.environ.pop("SACRED_PLAY_TO", None)
                build.play_to_gate_end()
                self.assertEqual(os.environ.get("SACRED_PLAY_TO"), want)


class ProgressCommit(unittest.TestCase):
    def test_committing_the_progress_of_the_run_keeps_the_note(self):
        # What the pre-push hook asks to commit after tools/progress.py --record took the full run.
        recorded = ["README.md", "docs/progress.md", "docs/progress.svg", "docs/progress-dark.svg",
                    "progress/results.json", "progress/verlauf.csv"]
        self.assertTrue(build.autopilot.unchanged(recorded))
        self.assertFalse(build.autopilot.unchanged(["progress/features.txt"]), "what progress.py reads, not writes")


if __name__ == "__main__":
    unittest.main()
