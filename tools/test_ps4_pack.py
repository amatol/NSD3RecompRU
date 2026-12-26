# SPDX-License-Identifier: GPL-3.0-or-later
"""The PS4 pack for a Switch game in the setup step (tools/release.py --ps4-pack): when it is
made, kept, made again and removed. The build and the converter are mocked: no game data."""
import contextlib
import io
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE / "ps4"))
import release  # noqa: E402


class PS4PackTest(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.data = Path(scratch.name)
        self.commands = []
        self.works = True
        for name, new in {"build_switch": lambda *a: None, "copy_folders": self.copy_folders,
                          "check_space": lambda *a: self.spaces.append(a)}.items():
            self.patch(release, name, new)
        self.spaces = []
        self.patch(release.mp, "run", self.run_tool)

    def patch(self, owner, name, new):
        p = mock.patch.object(owner, name, new)
        p.start()
        self.addCleanup(p.stop)

    def copy_folders(self, game, update):
        if game == "bad":
            release.wrong_input("game", "Not a PS4 copy.")
        return [f"/{game}", f"/{game}-patch"]

    def run_tool(self, command, **_):
        command = [str(c) for c in command]
        self.commands.append(command)
        manifest = self.data / "pack" / "ps4pack.txt"
        if "--remove" in command:
            manifest.unlink()
        elif self.works:
            manifest.parent.mkdir(exist_ok=True)
            manifest.write_text("textures\tTextures/1.tex\n")
        return self.works

    def prepare(self, ps4_pack):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            release.prepare_switch(self.data, "/switch", ps4_pack)
        return out.getvalue()

    def test_made_once_for_a_copy(self):
        self.prepare("ps4")
        self.assertEqual(len(self.commands), 1)
        command = self.commands[0]
        self.assertEqual(command[command.index("--out") + 1], str(self.data / "pack"))
        self.assertEqual(command[command.index("--game") + 1], "/switch")
        self.assertEqual([command[i + 1] for i, a in enumerate(command) if a == "--ps4"], ["/ps4", "/ps4-patch"])
        self.prepare("ps4")
        self.assertEqual((len(self.commands), len(self.spaces)), (1, 1))
        self.prepare("other")
        self.assertEqual(len(self.commands), 2)

    def test_left_out_keeps_it_and_empty_removes_it(self):
        self.prepare("ps4")
        self.prepare(None)
        self.assertTrue(release.pack_ready(self.data, ["/ps4", "/ps4-patch"]))
        self.prepare("")
        self.assertIn("--remove", self.commands[-1])
        self.assertIsNone(release.pack_made(self.data))

    def test_players_own_pack_is_not_removed(self):
        (self.data / "pack").mkdir()
        (self.data / "pack" / "ps4pack.txt").write_text("textures\tTextures/1.tex\n")
        self.prepare("")
        self.assertEqual(self.commands, [])

    def test_a_failed_pack_is_made_again(self):
        self.works = False
        with self.assertRaises(release.Stop) as stopped:
            self.prepare("ps4")
        self.assertIn("can be played", str(stopped.exception))
        self.works = True
        self.prepare("ps4")
        self.assertEqual(len(self.commands), 2)

    def test_wrong_folder_is_named_as_the_ps4_copy(self):
        out = io.StringIO()
        with contextlib.redirect_stdout(out), self.assertRaises(release.Stop):
            release.prepare_switch(self.data, "/switch", "bad")
        self.assertIn("wrong-input ps4-pack The PS4 copy: Not a PS4 copy.", out.getvalue())
        self.assertFalse(release.checking_pack)

    def test_a_switch_copy_is_not_taken_for_a_ps4_one(self):
        copy = self.data / "switch"
        (copy / "exefs").mkdir(parents=True)
        self.patch(release, "copy_folders", lambda *_: [str(copy / "romfs")])
        for given in (copy, copy / "romfs"):
            out = io.StringIO()
            with contextlib.redirect_stdout(out), self.assertRaises(release.Stop):
                release.pack_folders(str(given))
            self.assertIn("is a Switch copy", out.getvalue())

    def test_a_ps4_games_files_are_not_written_over(self):
        (self.data / "pack").mkdir()
        (self.data / "pack" / "ps4pack.txt").write_text("#pack\tno-switch\n")
        with contextlib.redirect_stdout(io.StringIO()), self.assertRaises(release.Stop):
            release.prepare_switch(self.data, "/switch", "ps4")
        self.assertEqual(self.commands, [])


if __name__ == "__main__":
    unittest.main()
