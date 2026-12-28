# SPDX-License-Identifier: GPL-3.0-or-later
"""Unit tests for tools/challenge_rift.py using synthetic (made-up) protobuf data only."""
from __future__ import annotations

import os
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))
import challenge_rift as cr  # noqa: E402


def make_synthetic_hero(name: str = "TestHero", level: int = 70, season: int = 0) -> bytes:
    digest = (
        cr.encode_field(1, "uint32", 1)
        + cr.encode_field(3, "string", name)
        + cr.encode_field(5, "sint32", level)
        + cr.encode_field(22, "uint32", season)
    )
    return cr.encode_field(1, "uint32", 1) + cr.encode_field(2, "bytes", digest)


def make_synthetic_account() -> bytes:
    return cr.encode_field(1, "uint32", 1)


def make_synthetic_rift(
    *,
    tier: int | None = 45,
    seed: int | None = 1234567,
    boss: int | None = 10001,
    dungeon_finder: int | None = 20002,
    floor_count: int = 2,
    pylon_count: int = 1,
    pylon_floor: int | None = None,
    time_ms: int | None = 300000,
) -> bytes:
    parts: list[bytes] = []
    if tier is not None:
        parts.append(cr.encode_field(1, "uint32", tier))
    if seed is not None:
        parts.append(cr.encode_field(2, "sfixed32", seed))
    if boss is not None:
        parts.append(cr.encode_field(3, "sfixed32", boss))
    if dungeon_finder is not None:
        parts.append(cr.encode_field(4, "sfixed32", dungeon_finder))
    for i in range(floor_count):
        fl = cr.encode_field(1, "sfixed32", 30000 + i) + cr.encode_field(2, "sfixed32", 40000 + i)
        parts.append(cr.encode_field(5, "bytes", fl))
    for i in range(pylon_count):
        py = (
            cr.encode_field(1, "sfixed32", 50000 + i)
            + cr.encode_field(2, "uint32", pylon_floor if pylon_floor is not None else 1 + i % max(1, floor_count))
            + cr.encode_field(3, "float", 10.5 + i)
            + cr.encode_field(4, "float", 20.5 + i)
        )
        parts.append(cr.encode_field(6, "bytes", py))
    if time_ms is not None:
        parts.append(cr.encode_field(9, "uint32", time_ms))
    return b"".join(parts)


def make_synthetic_weekly(rift: bytes | None = None, hero: bytes | None = None, account: bytes | None = None) -> bytes:
    parts: list[bytes] = []
    if rift is not None:
        parts.append(cr.encode_field(1, "bytes", rift))
    if hero is not None:
        parts.append(cr.encode_field(2, "bytes", hero))
    if account is not None:
        parts.append(cr.encode_field(3, "bytes", account))
    return b"".join(parts)


class ChallengeRiftTests(unittest.TestCase):
    def setUp(self) -> None:
        self.schema = cr.Schema()

    def test_save_cipher_roundtrip(self) -> None:
        plain = make_synthetic_hero("CipherCheck", 55, 28)
        enc = cr.save_encrypt(plain)
        self.assertNotEqual(enc, plain)
        self.assertEqual(cr.save_decrypt(enc), plain)

    def test_valid_weekly_passes_validation(self) -> None:
        data = make_synthetic_weekly(
            make_synthetic_rift(floor_count=3, pylon_count=2),
            make_synthetic_hero("Valerie", 70),
            make_synthetic_account(),
        )
        errors, summary = cr.validate_weekly(self.schema, data)
        self.assertEqual(errors, [])
        self.assertEqual(summary["tier"], 45)
        self.assertEqual(summary["floors"], 3)
        self.assertEqual(summary["pylons"], 2)
        self.assertEqual(summary["hero_name"], "Valerie")
        self.assertEqual(summary["hero_level"], 70)

    def test_rejects_too_many_floors_and_pylons(self) -> None:
        data = make_synthetic_weekly(
            make_synthetic_rift(floor_count=11, pylon_count=6),
            make_synthetic_hero(),
            make_synthetic_account(),
        )
        errors, _ = cr.validate_weekly(self.schema, data)
        self.assertTrue(any("too many floors" in e for e in errors), errors)
        self.assertTrue(any("too many pylons" in e for e in errors), errors)

    def test_rejects_missing_required_fields(self) -> None:
        data = make_synthetic_weekly(
            make_synthetic_rift(tier=None, seed=0, boss=0, dungeon_finder=0, floor_count=0, time_ms=0),
            make_synthetic_hero(),
            None,
        )
        errors, _ = cr.validate_weekly(self.schema, data)
        for needle in ("account_snapshot", "rift_tier", "rift_seed", "sno_boss", "sno_dungeon_finder", "floors", "completion time"):
            self.assertTrue(any(needle in e for e in errors), f"expected {needle!r} in {errors}")

    def test_one_based_pylon_floors(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            hero = root / "heroes" / "0001.dat"
            hero.parent.mkdir()
            hero.write_bytes(make_synthetic_hero())
            (root / "account.dat").write_bytes(make_synthetic_account())
            snapshot = root / "rift.dat"
            for floor, valid in ((0, False), (1, True), (3, True), (4, False)):
                with self.subTest(floor=floor):
                    folder = root / str(floor)
                    folder.mkdir()
                    weekly = folder / "challengerift_01.dat"
                    rift = make_synthetic_rift(floor_count=3, pylon_floor=floor)
                    snapshot.write_bytes(rift)
                    args = ["make", "--raw-save", "--hero", str(hero), "--snapshot", str(snapshot), "--out", str(weekly)]
                    if valid:
                        self.assertEqual(cr.main(args), 0)
                    else:
                        with self.assertRaisesRegex(SystemExit, "invalid rift_floor"):
                            cr.main(args)
                        self.assertFalse(weekly.exists())
                        weekly.write_bytes(make_synthetic_weekly(rift, make_synthetic_hero(), make_synthetic_account()))
                    self.assertEqual(cr.main(["check", str(folder)]), 0 if valid else 1)

    def test_cli_make_check_decode_and_no_overwrite(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            save_dir = root / "profile"
            (save_dir / "heroes").mkdir(parents=True)
            hero_file = save_dir / "heroes" / "0001.dat"
            acct_file = save_dir / "account.dat"
            hero_file.write_bytes(cr.save_encrypt(make_synthetic_hero("Maker", 70, 0)))
            acct_file.write_bytes(cr.save_encrypt(make_synthetic_account()))

            rift_dir = root / "rift_data"
            with mock.patch.dict(os.environ, {"D3_CHALLENGE_DIR": str(rift_dir)}):
                rc = cr.main(
                    [
                        "make",
                        "--hero",
                        str(hero_file),
                        "--tier",
                        "50",
                        "--seed",
                        "98765",
                        "--boss",
                        "11111",
                        "--dungeon-finder",
                        "22222",
                        "--floor",
                        "33333:44444",
                        "--pylon",
                        "55555:1:12.5:34.5",
                        "--time-ms",
                        "240000",
                    ]
                )
                self.assertEqual(rc, 0)
                first = rift_dir / "challengerift_01.dat"
                self.assertTrue(first.is_file())

                # Second call without --out picks the next free number (02) and never overwrites 01.
                rc = cr.main(
                    [
                        "make",
                        "--hero",
                        str(hero_file),
                        "--tier",
                        "51",
                        "--seed",
                        "98766",
                        "--boss",
                        "11111",
                        "--dungeon-finder",
                        "22222",
                        "--floor",
                        "33333:44444",
                    ]
                )
                self.assertEqual(rc, 0)
                second = rift_dir / "challengerift_02.dat"
                self.assertTrue(second.is_file())

            # Explicit --out pointing at an existing file must refuse to overwrite.
            with self.assertRaises(SystemExit):
                cr.main(
                    [
                        "make",
                        "--hero",
                        str(hero_file),
                        "--out",
                        str(first),
                        "--tier",
                        "50",
                        "--seed",
                        "98765",
                        "--boss",
                        "11111",
                        "--dungeon-finder",
                        "22222",
                        "--floor",
                        "33333",
                    ]
                )

            # check and decode and heroes should all succeed.
            self.assertEqual(cr.main(["check", str(rift_dir)]), 0)
            self.assertEqual(cr.main(["decode", "weekly", str(first)]), 0)
            self.assertEqual(cr.main(["heroes", str(save_dir)]), 0)

    def test_first_greater_rift_keeps_explicit_zero_depth(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            hero = root / "hero.dat"
            account = root / "account.dat"
            snapshot = root / "rift.dat"
            weekly = root / "challengerift_01.dat"
            hero.write_bytes(make_synthetic_hero())
            account.write_bytes(make_synthetic_account())
            snapshot.write_bytes(make_synthetic_rift(tier=0, pylon_count=0))
            self.assertEqual(cr.main([
                "make", "--raw-save", "--hero", str(hero), "--account", str(account),
                "--snapshot", str(snapshot), "--out", str(weekly),
            ]), 0)
            errors, summary = cr.validate_weekly(self.schema, weekly.read_bytes())
            self.assertEqual(errors, [])
            self.assertEqual(summary["tier"], 0)

    def test_snapshot_make_with_overrides(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            hero_file = root / "hero.dat"
            acct_file = root / "account.dat"
            snap_file = root / "rift.snapshot"
            out_file = root / "challengerift_05.dat"
            hero_file.write_bytes(cr.save_encrypt(make_synthetic_hero("Snap", 70)))
            acct_file.write_bytes(cr.save_encrypt(make_synthetic_account()))
            snap_file.write_bytes(make_synthetic_rift(tier=40, time_ms=400000))

            rc = cr.main(
                [
                    "make",
                    "--hero",
                    str(hero_file),
                    "--account",
                    str(acct_file),
                    "--snapshot",
                    str(snap_file),
                    "--tier",
                    "65",
                    "--time-ms",
                    "180000",
                    "--out",
                    str(out_file),
                ]
            )
            self.assertEqual(rc, 0)
            errors, summary = cr.validate_weekly(self.schema, out_file.read_bytes())
            self.assertEqual(errors, [])
            self.assertEqual(summary["tier"], 65)
            self.assertEqual(summary["time_ms"], 180000)

    def test_check_handles_wrong_wire_type_and_continues(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            rift_dir = Path(tmp)
            # sno_boss (field 3) encoded with wire type 1 (64-bit) instead of wire type 5 (sfixed32).
            bad_rift = (
                cr.encode_field(1, "uint32", 45)
                + cr.encode_field(2, "sfixed32", 12345)
                + cr.encode_field(3, "fixed64", 0x1_0000_0001)
                + cr.encode_field(4, "sfixed32", 20002)
                + cr.encode_field(9, "uint32", 300000)
            )
            bad_weekly = make_synthetic_weekly(bad_rift, make_synthetic_hero(), make_synthetic_account())
            good_weekly = make_synthetic_weekly(
                make_synthetic_rift(), make_synthetic_hero("GoodHero", 70), make_synthetic_account()
            )
            (rift_dir / "challengerift_01.dat").write_bytes(bad_weekly)
            (rift_dir / "challengerift_02.dat").write_bytes(good_weekly)

            errors, _ = cr.validate_weekly(self.schema, bad_weekly)
            self.assertTrue(any("wire type" in e for e in errors), errors)

            # check should report 01 as FAIL, continue to 02 as OK, and return 1 (no crash).
            with mock.patch("sys.stdout") as fake_out:
                rc = cr.main(["check", str(rift_dir)])
            self.assertEqual(rc, 1)
            printed = "".join(call.args[0] for call in fake_out.write.call_args_list)
            self.assertIn("challengerift_01.dat: FAIL", printed)
            self.assertIn("challengerift_02.dat: OK", printed)

    def test_heroes_continues_past_unreadable_file(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            save_dir = Path(tmp)
            heroes_dir = save_dir / "heroes"
            heroes_dir.mkdir()
            # Truncated / invalid wire payload encrypted with save cipher.
            (heroes_dir / "0001_bad.dat").write_bytes(cr.save_encrypt(b"\x08\x80\x80"))
            (heroes_dir / "0002_good.dat").write_bytes(cr.save_encrypt(make_synthetic_hero("Survivor", 70)))

            with mock.patch("sys.stdout") as fake_out, mock.patch("sys.stderr") as fake_err:
                rc = cr.main(["heroes", str(save_dir)])
            self.assertEqual(rc, 1)
            out_text = "".join(call.args[0] for call in fake_out.write.call_args_list)
            err_text = "".join(call.args[0] for call in fake_err.write.call_args_list)
            self.assertIn("UNREADABLE", err_text)
            self.assertIn("Survivor", out_text)

    def test_make_rejects_negative_tier_and_time_and_accepts_unsigned_32bit(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            hero_file = root / "hero.dat"
            acct_file = root / "account.dat"
            hero_file.write_bytes(cr.save_encrypt(make_synthetic_hero("Bounds", 70)))
            acct_file.write_bytes(cr.save_encrypt(make_synthetic_account()))

            # Negative --tier and --time-ms must fail cleanly with SystemExit.
            for bad_args in (
                ["--tier", "-5", "--time-ms", "300000"],
                ["--tier", "50", "--time-ms", "-1000"],
            ):
                with self.assertRaises(SystemExit):
                    cr.main(
                        [
                            "make",
                            "--hero",
                            str(hero_file),
                            "--account",
                            str(acct_file),
                            "--out",
                            str(root / "bad.dat"),
                            "--seed",
                            "12345",
                            "--boss",
                            "11111",
                            "--dungeon-finder",
                            "22222",
                            "--floor",
                            "33333",
                            *bad_args,
                        ]
                    )

            # Unsigned 32-bit --seed and population hash above 0x7FFFFFFF must work cleanly.
            out_file = root / "challengerift_01.dat"
            rc = cr.main(
                [
                    "make",
                    "--hero",
                    str(hero_file),
                    "--account",
                    str(acct_file),
                    "--out",
                    str(out_file),
                    "--tier",
                    "50",
                    "--seed",
                    "0xDEADBEEF",
                    "--boss",
                    "11111",
                    "--dungeon-finder",
                    "22222",
                    "--floor",
                    "33333:0xCAFEBABE",
                    "--time-ms",
                    "240000",
                ]
            )
            self.assertEqual(rc, 0)
            errors, summary = cr.validate_weekly(self.schema, out_file.read_bytes())
            self.assertEqual(errors, [])
            self.assertEqual(summary["seed"] & 0xFFFFFFFF, 0xDEADBEEF)


if __name__ == "__main__":
    unittest.main()
