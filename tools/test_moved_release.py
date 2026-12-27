# SPDX-License-Identifier: GPL-3.0-or-later
"""Tests for a build folder kept while its release is somewhere else, as a mounted AppImage is at
each start (tools/release.py's fresh_build and server_configure, issue 602). Run from tools/:
python3 -m unittest test_moved_release"""
import os
import pathlib
import sys
import tempfile
import unittest
from unittest import mock

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import release  # noqa: E402

mp = release.mp


class Tests(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.top = pathlib.Path(folder.name).resolve()
        self.data = self.top / "data"
        for target, name, value in ((mp, "PS4_BUILD", self.data / "build"), (release, "IN_RELEASE", True),
                                    (release, "release_text", lambda: "v1"), (release, "say", lambda line: None)):
            patch = mock.patch.object(target, name, value)
            patch.start()
            self.addCleanup(patch.stop)

    def mounted(self, name):
        """The release, mounted at <top>/<name>."""
        top = self.top / name
        return mock.patch.multiple(release, RELEASE=top, ROOT=top / "src" / "recomp", TOOLCHAIN=top / "toolchain")

    def built(self, mount, kind="ps4"):
        """What a build with the release at `mount` leaves."""
        with self.mounted(mount):
            release.fresh_build(kind)
            (mp.PS4_BUILD / "CMakeCache.txt").write_text(
                f"CMAKE_HOME_DIRECTORY:INTERNAL={release.ROOT.as_posix()}\n"
                f"CMAKE_CXX_COMPILER:FILEPATH={(release.TOOLCHAIN / 'llvm/bin/clang++').as_posix()}\n"
                f"D3_LIBCXX_ROOT:PATH={(release.TOOLCHAIN / 'llvm').as_posix()}\n"
                f"D3_DECOMP_DIR:PATH={(self.data / 'decomp').as_posix()}\n"
                "D3_MOD_LAN:STRING=1\nD3_SIZE_HINTS:FILEPATH=\n")

    def kept(self, mount, kind="ps4"):
        with self.mounted(mount):
            release.fresh_build(kind)
        return (mp.PS4_BUILD / "CMakeCache.txt").exists()

    def test_the_same_folder_goes_on_with_the_build(self):
        self.built("mount-a")
        self.assertTrue(self.kept("mount-a"))

    def test_another_folder_builds_afresh(self):
        self.built("mount-a")
        self.assertFalse(self.kept("mount-b"))

    def test_another_kind_of_copy_builds_afresh(self):
        self.built("mount-a")
        self.assertFalse(self.kept("mount-a", "switch"))

    def test_a_folder_name_in_any_script(self):
        self.built("Игры-ゲーム")
        self.assertTrue(self.kept("Игры-ゲーム"))

    def test_the_server_uses_the_tools_where_they_are_now(self):
        self.built("mount-a")
        with self.mounted("mount-b"):
            command = [str(c) for c in release.server_configure(self.data)]
        now = (self.top / "mount-b" / "toolchain" / "llvm").as_posix()
        self.assertIn(f"-DCMAKE_CXX_COMPILER={now}/bin/clang++", command)
        self.assertIn(f"-DD3_LIBCXX_ROOT={now}", command)
        self.assertIn(f"-DD3_DECOMP_DIR={(self.data / 'decomp').as_posix()}", command)
        self.assertIn("-DD3_MOD_LAN=1", command)
        self.assertIn("-DD3_SIZE_HINTS=", command)
        self.assertFalse([c for c in command if "mount-a" in c])


if __name__ == "__main__":
    unittest.main()
