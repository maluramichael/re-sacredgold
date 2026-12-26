"""uv run --no-project python -I tools/test_shots.py   what tools/shots.py adds to the playbook template"""
import importlib.util
import unittest
from pathlib import Path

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


if __name__ == "__main__":
    unittest.main()
