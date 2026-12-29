"""uv run --no-project python -I tools/test_shots.py   what tools/shots.py adds to the playbook template"""
import importlib.util
import os
import unittest
from pathlib import Path
from unittest import mock

spec = importlib.util.spec_from_file_location("shots", Path(__file__).with_name("shots.py"))
shots = importlib.util.module_from_spec(spec)
spec.loader.exec_module(shots)


class Shots(unittest.TestCase):
    LIST = 'a | A | - | why\nb | B | -script "shot {shot}; quit"\n\n# not in the README (kept)\nc | C | -x\n'

    def test_unknown_call_and_quotes(self):
        got = shots.read_list(self.LIST)
        self.assertEqual([s[2] for s in got], [[], ["-script", "shot {shot}; quit"], ["-x"]])

    def test_gallery_stops_at_the_hidden_line(self):
        self.assertEqual([s[0] for s in shots.shown(self.LIST)], ["a", "b"])

    def test_game_folder_is_the_one_of_machine_unless_game_dir_is_set(self):
        with (mock.patch.object(shots.machine, "game_folder", return_value=Path("found")),
              mock.patch.dict(os.environ, {"GAME_DIR": ""})):
            self.assertEqual(shots.game_folder(), Path("found"))
            os.environ["GAME_DIR"] = "own"
            self.assertEqual(shots.game_folder(), Path("own"))


if __name__ == "__main__":
    unittest.main()
