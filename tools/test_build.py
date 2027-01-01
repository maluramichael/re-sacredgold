"""uv run --no-project python -I tools/test_build.py      when a full test run of tools/build.py stands for the autopilot gate"""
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
    def note(self, before: str = TREE, after: str = TREE, game: Path = GAME, env: dict | None = None,
             passed: bool = True) -> list:
        with mock.patch.object(build.autopilot, "clean_tree", return_value=after), \
                mock.patch.object(build.autopilot, "note_passed") as noted, \
                mock.patch.object(build.machine, "game_folder", return_value=GAME), \
                mock.patch.object(build, "playthrough_passed", return_value=passed), \
                mock.patch.dict(os.environ, env or {}, clear=False):
            if not env:
                os.environ.pop("SACRED_PLAY_TO", None)
            build.note_playthrough(before, game)
            return noted.call_args_list

    def test_notes_the_tree_of_a_clean_passed_run(self):
        self.assertEqual(self.note(), [mock.call(TREE)])

    def test_never_for_another_state(self):
        for why, kwargs in (("uncommitted changes at the start", {"before": ""}),
                             ("uncommitted changes at the end", {"after": ""}),
                             ("a commit during the run", {"after": "2" * 40}),
                             ("another game folder than the gate's", {"game": Path("other")}),
                             ("another end than the gate's", {"env": {"SACRED_PLAY_TO": "02_kapelle"}}),
                             ("the playthrough did not pass", {"passed": False})):
            with self.subTest(why):
                self.assertEqual(self.note(**kwargs), [])


class ProgressCommit(unittest.TestCase):
    def test_committing_the_progress_of_the_run_keeps_the_note(self):
        # What the pre-push hook asks to commit after tools/progress.py --record took the full run.
        recorded = ["README.md", "docs/progress.md", "docs/progress.svg", "docs/progress-dark.svg",
                    "progress/results.json", "progress/verlauf.csv"]
        self.assertTrue(build.autopilot.unchanged(recorded))
        self.assertFalse(build.autopilot.unchanged(["progress/features.txt"]), "what progress.py reads, not writes")


if __name__ == "__main__":
    unittest.main()
