# SPDX-License-Identifier: GPL-3.0-or-later
"""Challenge Rift file tool: decode, validate, list heroes, and build challengerift_NN.dat files.

The game's offline Challenge Rift mod (src/mods/challenge.cpp) reads two protobuf files from
D3_CHALLENGE_DIR (or <game>/rift_data):
  - challengerift_config.dat  (D3.ChallengeRifts.ChallengeData)
  - challengerift_NN.dat      (D3.Leaderboard.WeeklyChallengeData: rift, hero, and account)

The rift_data file layout and naming convention follow Blizzard's publisher storage format as
originally documented by D3Hack; this implementation is written from scratch against the game's
protobuf schemas (see NSDiablo3Decomp's Leaderboard.proto and ChallengeRifts.proto).

WARNING: Generated challengerift_NN.dat files embed your hero and account save data. Review
before sharing any generated file.

Usage:
    python3 tools/challenge_rift.py decode <type> <file> [--save] [--proto-dir <dir>]
    python3 tools/challenge_rift.py check <rift_data_dir> [--proto-dir <dir>]
    python3 tools/challenge_rift.py heroes <save_dir> [--proto-dir <dir>]
    python3 tools/challenge_rift.py make --hero <heroes/<id>.dat> [--account <account.dat>]
        [--out <file_or_dir>] [--game-dir <dir>]
        (--snapshot <file> | --tier <n> --seed <n> --boss <sno> --dungeon-finder <sno>
         --floor <world_sno>[:<pop_hash>] [--floor ...] [--pylon <sno>:<floor>:<x>:<y> ...])
        [--time-ms <n>] [--proto-dir <dir>]
"""
from __future__ import annotations

import argparse
import dataclasses
import os
import re
import struct
import sys
from pathlib import Path

# Game limits enforced by ChallengeRift / RiftSnapshot loading.
MAX_FLOORS = 10
MAX_PYLONS = 5

ALIASES = {
    "config": "D3.ChallengeRifts.ChallengeData",
    "weekly": "D3.Leaderboard.WeeklyChallengeData",
    "rift": "D3.Leaderboard.RiftSnapshot",
    "hero": "D3.Hero.SavedDefinition",
    "account": "D3.Account.SavedDefinition",
}

# Console save XOR stream cipher key: each ciphertext byte is XORed with the low byte of the
# key, then shifted into the top byte of the 64-bit state.
SAVE_KEY = 0x305F92D82EC9A01B


def save_decrypt(data: bytes) -> bytes:
    key = SAVE_KEY
    out = bytearray(len(data))
    for i, c in enumerate(data):
        out[i] = c ^ (key & 0xFF)
        key = (key >> 8) | (c << 56)
    return bytes(out)


def save_encrypt(data: bytes) -> bytes:
    key = SAVE_KEY
    out = bytearray(len(data))
    for i, p in enumerate(data):
        c = p ^ (key & 0xFF)
        out[i] = c
        key = (key >> 8) | (c << 56)
    return bytes(out)


# ---- Protobuf wire codec (stdlib only) ----


def read_varint(buf: bytes, pos: int) -> tuple[int, int]:
    result = 0
    shift = 0
    while True:
        if pos >= len(buf):
            raise ValueError("truncated varint")
        b = buf[pos]
        pos += 1
        result |= (b & 0x7F) << shift
        if not (b & 0x80):
            return result, pos
        shift += 7
        if shift > 63:
            raise ValueError("varint overflow")


def parse_wire_fields(buf: bytes) -> list[tuple[int, int, int | bytes]]:
    pos = 0
    out: list[tuple[int, int, int | bytes]] = []
    n = len(buf)
    while pos < n:
        tag, pos = read_varint(buf, pos)
        field_num = tag >> 3
        wire_type = tag & 7
        if field_num == 0:
            raise ValueError("invalid field number 0")
        if wire_type == 0:
            val, pos = read_varint(buf, pos)
            out.append((field_num, wire_type, val))
        elif wire_type == 1:
            if pos + 8 > n:
                raise ValueError("truncated 64-bit field")
            val = int.from_bytes(buf[pos : pos + 8], "little")
            pos += 8
            out.append((field_num, wire_type, val))
        elif wire_type == 2:
            length, pos = read_varint(buf, pos)
            if pos + length > n:
                raise ValueError("truncated length-delimited field")
            val_bytes = buf[pos : pos + length]
            pos += length
            out.append((field_num, wire_type, val_bytes))
        elif wire_type == 5:
            if pos + 4 > n:
                raise ValueError("truncated 32-bit field")
            val = int.from_bytes(buf[pos : pos + 4], "little")
            pos += 4
            out.append((field_num, wire_type, val))
        else:
            raise ValueError(f"unsupported wire type {wire_type}")
    return out


def encode_varint(v: int) -> bytes:
    if v < 0:
        v &= (1 << 64) - 1
    out = bytearray()
    while v >= 0x80:
        out.append((v & 0x7F) | 0x80)
        v >>= 7
    out.append(v)
    return bytes(out)


def encode_zigzag(v: int) -> int:
    return (v << 1) ^ (v >> 63) if v < 0 else (v << 1)


def decode_zigzag(v: int) -> int:
    return (v >> 1) ^ -(v & 1)


def encode_field(number: int, ftype: str, value: int | float | bool | str | bytes) -> bytes:
    if ftype in ("uint32", "uint64", "int32", "int64", "bool"):
        iv = int(value)
        if ftype == "uint32" and not (0 <= iv <= 0xFFFFFFFF):
            raise ValueError(f"uint32 out of range: {iv}")
        if ftype == "uint64" and not (0 <= iv <= 0xFFFFFFFFFFFFFFFF):
            raise ValueError(f"uint64 out of range: {iv}")
        wire = 0
        raw = encode_varint(iv)
    elif ftype in ("sint32", "sint64"):
        wire = 0
        raw = encode_varint(encode_zigzag(int(value)))
    elif ftype == "sfixed32":
        iv = int(value)
        if not (-0x80000000 <= iv <= 0xFFFFFFFF):
            raise ValueError(f"sfixed32 out of range: {iv}")
        wire = 5
        raw = struct.pack("<I", iv & 0xFFFFFFFF)
    elif ftype == "fixed32":
        iv = int(value)
        if not (0 <= iv <= 0xFFFFFFFF):
            raise ValueError(f"fixed32 out of range: {iv}")
        wire = 5
        raw = struct.pack("<I", iv)
    elif ftype == "float":
        wire = 5
        raw = struct.pack("<f", float(value))
    elif ftype == "sfixed64":
        iv = int(value)
        if not (-0x8000000000000000 <= iv <= 0xFFFFFFFFFFFFFFFF):
            raise ValueError(f"sfixed64 out of range: {iv}")
        wire = 1
        raw = struct.pack("<Q", iv & 0xFFFFFFFFFFFFFFFF)
    elif ftype == "fixed64":
        iv = int(value)
        if not (0 <= iv <= 0xFFFFFFFFFFFFFFFF):
            raise ValueError(f"fixed64 out of range: {iv}")
        wire = 1
        raw = struct.pack("<Q", iv)
    elif ftype == "double":
        wire = 1
        raw = struct.pack("<d", float(value))
    elif ftype == "string":
        wire = 2
        b = value.encode("utf-8") if isinstance(value, str) else bytes(value)
        raw = encode_varint(len(b)) + b
    elif ftype == "bytes" or "." in ftype or ftype[0].isupper():
        wire = 2
        b = bytes(value)  # type: ignore[arg-type]
        raw = encode_varint(len(b)) + b
    else:
        raise ValueError(f"unsupported field type {ftype!r}")
    return encode_varint((number << 3) | wire) + raw


# ---- Schema definitions (built-in console wire format + optional .proto loader) ----


@dataclasses.dataclass(frozen=True)
class FieldDef:
    name: str
    number: int
    ftype: str  # scalar name or qualified message name
    repeated: bool = False


@dataclasses.dataclass
class MessageDef:
    name: str
    fields: list[FieldDef]

    def by_number(self) -> dict[int, FieldDef]:
        return {f.number: f for f in self.fields}

    def by_name(self) -> dict[str, FieldDef]:
        return {f.name: f for f in self.fields}


SCALAR_TYPES = {
    "double", "float", "int32", "int64", "uint32", "uint64",
    "sint32", "sint64", "fixed32", "fixed64", "sfixed32", "sfixed64",
    "bool", "string", "bytes",
}


def builtin_console_schema() -> dict[str, MessageDef]:
    """Console wire-format schemas (Switch 2.7.7 / PS4 2.7.7 / D3Hack publisher files)."""
    msgs = [
        MessageDef(
            "D3.ChallengeRifts.ChallengeData",
            [
                FieldDef("challenge_number", 1, "uint32"),
                FieldDef("challenge_start_unix_time", 2, "int64"),
                FieldDef("challenge_last_broadcast_unix_time", 3, "int64"),
                FieldDef("challenge_end_unix_time_console", 4, "int64"),
                FieldDef("challenge_hash", 5, "uint64"),
                FieldDef("challenge_nephalem_orb_multiplier", 6, "float"),
            ],
        ),
        MessageDef(
            "D3.Leaderboard.RiftFloor",
            [
                FieldDef("sno_world", 1, "sfixed32"),
                FieldDef("population_hash", 2, "sfixed32"),
            ],
        ),
        MessageDef(
            "D3.Leaderboard.RiftPylon",
            [
                FieldDef("sno_pylon", 1, "sfixed32"),
                FieldDef("rift_floor", 2, "uint32"),
                FieldDef("position_x", 3, "float"),
                FieldDef("position_y", 4, "float"),
            ],
        ),
        MessageDef(
            "D3.Leaderboard.RiftSnapshot",
            [
                FieldDef("rift_tier", 1, "uint32"),
                FieldDef("rift_seed", 2, "sfixed32"),
                FieldDef("sno_boss", 3, "sfixed32"),
                FieldDef("sno_dungeon_finder", 4, "sfixed32"),
                FieldDef("floors", 5, "D3.Leaderboard.RiftFloor", repeated=True),
                FieldDef("pylons", 6, "D3.Leaderboard.RiftPylon", repeated=True),
                FieldDef("deprecated_completion_seconds", 7, "uint32"),
                FieldDef("num_deaths", 8, "uint32"),
                FieldDef("completion_milliseconds", 9, "uint32"),
            ],
        ),
        MessageDef(
            "D3.Leaderboard.WeeklyChallengeData",
            [
                FieldDef("rift_snapshot", 1, "D3.Leaderboard.RiftSnapshot"),
                FieldDef("hero_snapshot", 2, "D3.Hero.SavedDefinition"),
                FieldDef("account_snapshot", 3, "D3.Account.SavedDefinition"),
                FieldDef("bnet_account_id", 4, "uint32"),
                FieldDef("game_account_id", 5, "D3.OnlineService.GameAccountHandle"),
            ],
        ),
        MessageDef(
            "D3.OnlineService.GameAccountHandle",
            [
                FieldDef("id", 1, "fixed32"),
                FieldDef("program", 2, "fixed32"),
                FieldDef("region", 3, "uint32"),
            ],
        ),
        MessageDef(
            "D3.Hero.Digest",
            [
                FieldDef("version", 1, "uint32"),
                FieldDef("hero_name", 3, "string"),
                FieldDef("level", 5, "sint32"),
                FieldDef("season_created", 22, "uint32"),
            ],
        ),
        MessageDef(
            "D3.Hero.SavedDefinition",
            [
                FieldDef("version", 1, "uint32"),
                FieldDef("digest", 2, "D3.Hero.Digest"),
            ],
        ),
        MessageDef(
            "D3.Account.SavedDefinition",
            [
                FieldDef("version", 1, "uint32"),
            ],
        ),
    ]
    return {m.name: m for m in msgs}


_PROTO_FIELD_RE = re.compile(
    r"^\s*(optional|required|repeated)\s+([.\w]+)\s+(\w+)\s*=\s*(\d+)"
)


def load_proto_dir(proto_dir: Path) -> dict[str, MessageDef]:
    """Parse proto2 message definitions from a directory of .proto files (e.g. desktop-save-v1)."""
    messages: dict[str, MessageDef] = {}
    for path in sorted(proto_dir.glob("*.proto")):
        package = ""
        stack: list[str] = []
        current_fields: dict[str, list[FieldDef]] = {}
        for raw_line in path.read_text(errors="replace").splitlines():
            line = raw_line.split("//", 1)[0].strip()
            if not line:
                continue
            m_pkg = re.match(r"^package\s+([\w.]+)\s*;", line)
            if m_pkg:
                package = m_pkg.group(1)
                continue
            m_msg = re.match(r"^message\s+(\w+)\s*\{", line)
            if m_msg:
                prefix = ".".join(([package] if package else []) + stack)
                full = f"{prefix}.{m_msg.group(1)}" if prefix else m_msg.group(1)
                stack.append(m_msg.group(1))
                current_fields[full] = []
                if "}" in line:
                    messages[full] = MessageDef(full, current_fields.pop(full))
                    stack.pop()
                continue
            if line.startswith("}"):
                if stack:
                    prefix = ".".join(([package] if package else []) + stack[:-1])
                    full = f"{prefix}.{stack[-1]}" if prefix else stack[-1]
                    if full in current_fields:
                        messages[full] = MessageDef(full, current_fields.pop(full))
                    stack.pop()
                continue
            if not stack:
                continue
            m_fld = _PROTO_FIELD_RE.match(line)
            if m_fld:
                label, ftype, fname, num_s = m_fld.groups()
                prefix = ".".join(([package] if package else []) + stack[:-1])
                full = f"{prefix}.{stack[-1]}" if prefix else stack[-1]
                if ftype not in SCALAR_TYPES:
                    if ftype.startswith("."):
                        ftype = ftype.lstrip(".")
                    elif "." not in ftype and package:
                        ftype = f"{package}.{ftype}"
                if full in current_fields:
                    current_fields[full].append(
                        FieldDef(fname, int(num_s), ftype, repeated=(label == "repeated"))
                    )
    if not messages:
        raise SystemExit(f"no .proto messages found in {proto_dir}")
    return messages


class Schema:
    def __init__(self, proto_dir: Path | None = None):
        self.messages = load_proto_dir(proto_dir) if proto_dir else builtin_console_schema()

    def message(self, name: str) -> MessageDef:
        resolved = ALIASES.get(name, name).lstrip(".")
        if resolved not in self.messages:
            raise SystemExit(f"unknown message type {name!r}")
        return self.messages[resolved]

    def decode(self, msg: MessageDef, data: bytes) -> list[tuple[str, object]]:
        by_num = msg.by_number()
        out: list[tuple[str, object]] = []
        for num, wire, val in parse_wire_fields(data):
            f = by_num.get(num)
            if f is None:
                out.append((f"#{num}", val))
                continue
            out.append((f.name, self._decode_value(f, wire, val)))
        return out

    def _decode_value(self, f: FieldDef, wire: int, val: int | bytes) -> object:
        t = f.ftype
        if t in self.messages:
            if not isinstance(val, bytes):
                raise ValueError(f"field {f.name} expects wire type 2 (message), got {wire}")
            return self.decode(self.messages[t], val)
        if t == "string":
            if not isinstance(val, bytes):
                raise ValueError(f"field {f.name} expects wire type 2 (string), got {wire}")
            return val.decode("utf-8", "replace")
        if t == "bytes":
            if not isinstance(val, bytes):
                raise ValueError(f"field {f.name} expects wire type 2 (bytes), got {wire}")
            return val
        if t in ("float", "sfixed32", "fixed32"):
            if wire != 5 or not isinstance(val, int):
                raise ValueError(f"field {f.name} expects wire type 5 ({t}), got {wire}")
            if t == "float":
                return struct.unpack("<f", val.to_bytes(4, "little"))[0]
            if t == "sfixed32":
                return struct.unpack("<i", val.to_bytes(4, "little"))[0]
            return val
        if t in ("double", "sfixed64", "fixed64"):
            if wire != 1 or not isinstance(val, int):
                raise ValueError(f"field {f.name} expects wire type 1 ({t}), got {wire}")
            if t == "double":
                return struct.unpack("<d", val.to_bytes(8, "little"))[0]
            if t == "sfixed64":
                return struct.unpack("<q", val.to_bytes(8, "little"))[0]
            return val
        if t in ("uint32", "uint64", "int32", "int64", "sint32", "sint64", "bool"):
            if wire != 0 or not isinstance(val, int):
                raise ValueError(f"field {f.name} expects wire type 0 ({t}), got {wire}")
            if t in ("sint32", "sint64"):
                return decode_zigzag(val)
            if t in ("int32", "int64"):
                return val - (1 << 64) if (val >> 63) else val
            if t == "bool":
                return bool(val)
            return val
        return val


def format_decoded(decoded: list[tuple[str, object]], indent: int = 0) -> list[str]:
    lines: list[str] = []
    pad = "  " * indent
    for name, val in decoded:
        if isinstance(val, list):
            lines.append(f"{pad}{name} {{")
            lines.extend(format_decoded(val, indent + 1))
            lines.append(f"{pad}}}")
        elif isinstance(val, bytes):
            preview = val[:24].hex()
            suffix = "..." if len(val) > 24 else ""
            lines.append(f"{pad}{name}: <{len(val)} bytes> {preview}{suffix}")
        elif isinstance(val, float):
            lines.append(f"{pad}{name}: {val:g}")
        elif isinstance(val, str):
            lines.append(f'{pad}{name}: "{val}"')
        else:
            lines.append(f"{pad}{name}: {val}")
    return lines


# ---- Strict validation ----


def validate_weekly(schema: Schema, data: bytes) -> tuple[list[str], dict[str, object]]:
    """Strictly validate a WeeklyChallengeData payload.

    Returns (errors, summary_dict). Checks both what src/mods/challenge.cpp requires and
    sanity constraints on the rift layout (tier, seed, boss, dungeon finder, 1..10 floors,
    0..5 pylons, completion time, non-empty hero/account snapshots).
    """
    errors: list[str] = []
    summary: dict[str, object] = {}
    if not data:
        return ["empty file"], summary

    weekly_msg = schema.message("weekly")
    try:
        top_raw = parse_wire_fields(data)
        top_decoded = schema.decode(weekly_msg, data)
    except (ValueError, OverflowError, struct.error, UnicodeDecodeError) as exc:
        return [f"protobuf parse error: {exc}"], summary

    by_name = weekly_msg.by_name()
    raw_by_num: dict[int, list[int | bytes]] = {}
    for num, _wire, val in top_raw:
        raw_by_num.setdefault(num, []).append(val)

    for req in ("rift_snapshot", "hero_snapshot", "account_snapshot"):
        fnum = by_name[req].number
        vals = raw_by_num.get(fnum, [])
        if not vals:
            errors.append(f"missing {req}")
        elif not isinstance(vals[-1], bytes) or len(vals[-1]) == 0:
            errors.append(f"empty {req}")

    top_map = {k: v for k, v in top_decoded}
    rift_list = top_map.get("rift_snapshot")
    if isinstance(rift_list, list):
        rift_map: dict[str, object] = {}
        floors: list[list[tuple[str, object]]] = []
        pylons: list[list[tuple[str, object]]] = []
        for k, v in rift_list:
            if k == "floors" and isinstance(v, list):
                floors.append(v)
            elif k == "pylons" and isinstance(v, list):
                pylons.append(v)
            else:
                rift_map[k] = v

        tier = rift_map.get("rift_tier")
        seed = rift_map.get("rift_seed")
        boss = rift_map.get("sno_boss")
        finder = rift_map.get("sno_dungeon_finder")
        time_ms = rift_map.get("completion_milliseconds")
        time_s = rift_map.get("deprecated_completion_seconds")

        summary.update(
            tier=tier,
            seed=seed,
            boss=boss,
            dungeon_finder=finder,
            floors=len(floors),
            pylons=len(pylons),
            time_ms=time_ms if isinstance(time_ms, int) and time_ms > 0 else (time_s * 1000 if isinstance(time_s, int) and time_s > 0 else None),
        )

        if not isinstance(tier, int) or tier < 0:
            errors.append("missing or invalid rift_tier (must be >= 0)")
        if not isinstance(seed, int) or seed == 0:
            errors.append("missing or zero rift_seed")
        if not isinstance(boss, int) or boss <= 0:
            errors.append("missing or invalid sno_boss (must be > 0)")
        if not isinstance(finder, int) or finder <= 0:
            errors.append("missing or invalid sno_dungeon_finder (must be > 0)")

        if len(floors) == 0:
            errors.append("missing floors (need 1..10)")
        elif len(floors) > MAX_FLOORS:
            errors.append(f"too many floors: {len(floors)} (game reads at most {MAX_FLOORS})")
        for idx, fl in enumerate(floors):
            fl_map = dict(fl)
            sno_world = fl_map.get("sno_world")
            if not isinstance(sno_world, int) or sno_world <= 0:
                errors.append(f"floor {idx}: missing or invalid sno_world")

        if len(pylons) > MAX_PYLONS:
            errors.append(f"too many pylons: {len(pylons)} (game reads at most {MAX_PYLONS})")
        for idx, py in enumerate(pylons):
            py_map = dict(py)
            sno_pylon = py_map.get("sno_pylon")
            rift_floor = py_map.get("rift_floor")
            if not isinstance(sno_pylon, int) or sno_pylon <= 0:
                errors.append(f"pylon {idx}: missing or invalid sno_pylon")
            if not isinstance(rift_floor, int) or rift_floor < 0 or (floors and rift_floor >= len(floors)):
                errors.append(f"pylon {idx}: invalid rift_floor {rift_floor!r}")

        has_ms = isinstance(time_ms, int) and time_ms > 0
        has_s = isinstance(time_s, int) and time_s > 0
        if not has_ms and not has_s:
            errors.append("missing completion time (completion_milliseconds or deprecated_completion_seconds)")

    hero_list = top_map.get("hero_snapshot")
    if isinstance(hero_list, list):
        hero_map = dict(hero_list)
        digest = hero_map.get("digest")
        if isinstance(digest, list):
            dmap = dict(digest)
            summary["hero_name"] = dmap.get("hero_name", "?")
            summary["hero_level"] = dmap.get("level", "?")

    return errors, summary


# ---- Commands ----


def cmd_decode(schema: Schema, args: argparse.Namespace) -> int:
    msg = schema.message(args.type)
    data = args.file.read_bytes()
    if args.save:
        data = save_decrypt(data)
    decoded = schema.decode(msg, data)
    print("\n".join(format_decoded(decoded)))
    if args.type in ("weekly", "D3.Leaderboard.WeeklyChallengeData"):
        errors, _ = validate_weekly(schema, data)
        if errors:
            print(f"# validation issues: {'; '.join(errors)}", file=sys.stderr)
            return 1
    return 0


def cmd_check(schema: Schema, args: argparse.Namespace) -> int:
    folder: Path = args.folder
    if not folder.is_dir():
        print(f"error: folder not found: {folder}", file=sys.stderr)
        return 2

    config = folder / "challengerift_config.dat"
    if config.is_file():
        try:
            decoded = schema.decode(schema.message("config"), config.read_bytes())
            desc = ", ".join(f"{k}={v}" for k, v in decoded)
            print(f"{config.name}: {desc}")
        except (OSError, ValueError, OverflowError, struct.error, UnicodeDecodeError) as exc:
            print(f"{config.name}: INVALID ({exc})")
            return 1
    else:
        print(f"{config.name}: absent (challenge.cpp supplies defaults)")

    weekly_files = sorted(
        p for p in folder.glob("challengerift_*.dat") if p.name != config.name
    )
    if not weekly_files:
        print(f"no challengerift_NN.dat files found in {folder}", file=sys.stderr)
        return 1

    seen_payloads: dict[bytes, str] = {}
    bad = 0
    for path in weekly_files:
        try:
            data = path.read_bytes()
        except OSError as exc:
            bad += 1
            print(f"{path.name}: FAIL - could not read file ({exc})")
            continue
        errors, summary = validate_weekly(schema, data)
        dup_of = seen_payloads.get(data)
        if dup_of is None:
            seen_payloads[data] = path.name
        dup_note = f" (duplicate of {dup_of})" if dup_of else ""
        if errors:
            bad += 1
            print(f"{path.name}: FAIL{dup_note} - {'; '.join(errors)}")
        else:
            hero_name = summary.get("hero_name", "?")
            hero_level = summary.get("hero_level", "?")
            print(
                f"{path.name}: OK{dup_note} - tier {summary.get('tier')}, "
                f"seed {summary.get('seed')}, boss {summary.get('boss')}, "
                f"{summary.get('floors')} floors, {summary.get('pylons')} pylons; "
                f'hero "{hero_name}" level {hero_level}'
            )

    if bad:
        print(f"{bad} of {len(weekly_files)} challenge file(s) failed validation", file=sys.stderr)
        return 1
    print(f"all {len(weekly_files)} challenge file(s) valid ({len(seen_payloads)} distinct)")
    return 0


def cmd_heroes(schema: Schema, args: argparse.Namespace) -> int:
    folder: Path = args.save_dir
    heroes_dir = folder / "heroes"
    if not heroes_dir.is_dir():
        print(f"error: no heroes/ directory in {folder}", file=sys.stderr)
        return 2
    hero_msg = schema.message("hero")
    found = sorted(heroes_dir.glob("*.dat"))
    if not found:
        print(f"no hero files in {heroes_dir}", file=sys.stderr)
        return 1
    bad = 0
    for path in found:
        try:
            decoded = schema.decode(hero_msg, save_decrypt(path.read_bytes()))
        except (OSError, ValueError, OverflowError, struct.error, UnicodeDecodeError) as exc:
            bad += 1
            print(f"{path.relative_to(folder)}  UNREADABLE ({exc})", file=sys.stderr)
            continue
        top = dict(decoded)
        digest = dict(top.get("digest", [])) if isinstance(top.get("digest"), list) else {}
        print(
            f'{path.relative_to(folder)}  "{digest.get("hero_name", "?")}"  '
            f'level {digest.get("level", "?")}  season {digest.get("season_created", 0)}'
        )
    return 1 if bad else 0


def next_free_challenge_path(folder: Path) -> Path:
    used: set[int] = set()
    if folder.is_dir():
        for p in folder.glob("challengerift_*.dat"):
            m = re.fullmatch(r"challengerift_(\d+)\.dat", p.name)
            if m:
                used.add(int(m.group(1)))
    num = 1
    while num in used:
        num += 1
    return folder / f"challengerift_{num:02d}.dat"


def build_rift_snapshot(schema: Schema, args: argparse.Namespace) -> bytes:
    rift_msg = schema.message("rift")
    floor_msg = schema.message("D3.Leaderboard.RiftFloor")
    pylon_msg = schema.message("D3.Leaderboard.RiftPylon")
    rf = rift_msg.by_name()
    ff = floor_msg.by_name()
    pf = pylon_msg.by_name()

    if args.snapshot:
        raw = args.snapshot.read_bytes()
        # Apply optional --tier / --time-ms overrides onto an existing snapshot.
        out = bytearray()
        for num, wire, val in parse_wire_fields(raw):
            if args.tier is not None and num == rf["rift_tier"].number:
                continue
            if args.time_ms is not None and num == rf["completion_milliseconds"].number:
                continue
            if wire == 0:
                out.extend(encode_varint((num << 3) | 0) + encode_varint(int(val)))
            elif wire == 1:
                out.extend(encode_varint((num << 3) | 1) + int(val).to_bytes(8, "little"))
            elif wire == 5:
                out.extend(encode_varint((num << 3) | 5) + int(val).to_bytes(4, "little"))
            elif wire == 2:
                b = bytes(val)  # type: ignore[arg-type]
                out.extend(encode_varint((num << 3) | 2) + encode_varint(len(b)) + b)
        if args.tier is not None:
            out.extend(encode_field(rf["rift_tier"].number, rf["rift_tier"].ftype, args.tier))
        if args.time_ms is not None:
            out.extend(
                encode_field(
                    rf["completion_milliseconds"].number,
                    rf["completion_milliseconds"].ftype,
                    args.time_ms,
                )
            )
        return bytes(out)

    parts: list[bytes] = [
        encode_field(rf["rift_tier"].number, rf["rift_tier"].ftype, args.tier),
        encode_field(rf["rift_seed"].number, rf["rift_seed"].ftype, args.seed),
        encode_field(rf["sno_boss"].number, rf["sno_boss"].ftype, args.boss),
        encode_field(
            rf["sno_dungeon_finder"].number,
            rf["sno_dungeon_finder"].ftype,
            args.dungeon_finder,
        ),
    ]
    for spec in args.floor or []:
        world_s, _, pop_s = spec.partition(":")
        floor_bytes = encode_field(ff["sno_world"].number, ff["sno_world"].ftype, int(world_s, 0))
        if pop_s:
            floor_bytes += encode_field(
                ff["population_hash"].number, ff["population_hash"].ftype, int(pop_s, 0)
            )
        parts.append(encode_field(rf["floors"].number, "bytes", floor_bytes))

    for spec in args.pylon or []:
        bits = spec.split(":")
        if len(bits) != 4:
            raise SystemExit(f"invalid --pylon {spec!r} (expected sno:floor:x:y)")
        pylon_bytes = (
            encode_field(pf["sno_pylon"].number, pf["sno_pylon"].ftype, int(bits[0], 0))
            + encode_field(pf["rift_floor"].number, pf["rift_floor"].ftype, int(bits[1], 0))
            + encode_field(pf["position_x"].number, pf["position_x"].ftype, float(bits[2]))
            + encode_field(pf["position_y"].number, pf["position_y"].ftype, float(bits[3]))
        )
        parts.append(encode_field(rf["pylons"].number, "bytes", pylon_bytes))

    time_ms = args.time_ms if args.time_ms is not None else 15 * 60 * 1000
    parts.append(
        encode_field(
            rf["deprecated_completion_seconds"].number,
            rf["deprecated_completion_seconds"].ftype,
            time_ms // 1000,
        )
    )
    if "num_deaths" in rf:
        parts.append(encode_field(rf["num_deaths"].number, rf["num_deaths"].ftype, 0))
    parts.append(
        encode_field(
            rf["completion_milliseconds"].number,
            rf["completion_milliseconds"].ftype,
            time_ms,
        )
    )
    return b"".join(parts)


def resolve_output_path(out_arg: str | None, game_dir: Path | None) -> Path:
    if out_arg is None:
        env_dir = os.environ.get("D3_CHALLENGE_DIR")
        if env_dir:
            folder = Path(env_dir)
        elif game_dir is not None:
            folder = game_dir / "rift_data"
        else:
            folder = Path("rift_data")
        return next_free_challenge_path(folder)
    out_path = Path(out_arg)
    if out_path.is_dir() or out_arg.endswith(("/", "\\")) or out_path.suffix.lower() != ".dat":
        return next_free_challenge_path(out_path)
    if out_path.exists():
        raise SystemExit(f"refusing to overwrite existing file: {out_path}")
    return out_path


def cmd_make(schema: Schema, args: argparse.Namespace) -> int:
    if args.tier is not None and args.tier < 0:
        raise SystemExit(f"invalid --tier {args.tier}: must be >= 0")
    if args.time_ms is not None and args.time_ms <= 0:
        raise SystemExit(f"invalid --time-ms {args.time_ms}: must be > 0")
    if not args.snapshot and (
        args.tier is None
        or args.seed is None
        or args.boss is None
        or args.dungeon_finder is None
        or not args.floor
    ):
        raise SystemExit(
            "give --snapshot, or all of --tier, --seed, --boss, --dungeon-finder, and at least one --floor"
        )

    hero_path: Path = args.hero
    account_path: Path = args.account if args.account else hero_path.parent.parent / "account.dat"
    if not hero_path.is_file():
        raise SystemExit(f"hero file not found: {hero_path}")
    if not account_path.is_file():
        raise SystemExit(f"account file not found: {account_path}")

    hero_bytes = hero_path.read_bytes()
    account_bytes = account_path.read_bytes()
    if not args.raw_save:
        hero_bytes = save_decrypt(hero_bytes)
        account_bytes = save_decrypt(account_bytes)

    try:
        rift_bytes = build_rift_snapshot(schema, args)
    except ValueError as exc:
        raise SystemExit(f"invalid rift parameter: {exc}") from None
    wf = schema.message("weekly").by_name()
    weekly_bytes = (
        encode_field(wf["rift_snapshot"].number, "bytes", rift_bytes)
        + encode_field(wf["hero_snapshot"].number, "bytes", hero_bytes)
        + encode_field(wf["account_snapshot"].number, "bytes", account_bytes)
    )

    errors, _ = validate_weekly(schema, weekly_bytes)
    if errors:
        raise SystemExit(f"not written: {'; '.join(errors)}")

    out_path = resolve_output_path(args.out, args.game_dir)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    if out_path.exists():
        raise SystemExit(f"refusing to overwrite existing file: {out_path}")
    out_path.write_bytes(weekly_bytes)
    print(f"wrote {out_path} ({len(weekly_bytes)} bytes)")
    print("note: this file contains your hero and account data; review before sharing")
    return 0


def build_parser() -> argparse.ArgumentParser:
    common = argparse.ArgumentParser(add_help=False)
    common.add_argument(
        "--proto-dir",
        type=Path,
        default=None,
        help="optional directory of .proto schemas (default: built-in console wire format)",
    )

    ap = argparse.ArgumentParser(
        description="Decode, validate, and build Challenge Rift files (challengerift_NN.dat)."
    )
    sub = ap.add_subparsers(dest="command", required=True)

    p_dec = sub.add_parser("decode", parents=[common], help="print a protobuf file as text")
    p_dec.add_argument("type", help="message name or alias: config, weekly, rift, hero, account")
    p_dec.add_argument("file", type=Path, help="file to decode")
    p_dec.add_argument("--save", action="store_true", help="decrypt console save cipher before decoding")
    p_dec.set_defaults(func=cmd_decode)

    p_chk = sub.add_parser("check", parents=[common], help="validate all challengerift_*.dat files in a folder")
    p_chk.add_argument("folder", type=Path, help="rift_data folder to check")
    p_chk.set_defaults(func=cmd_check)

    p_her = sub.add_parser("heroes", parents=[common], help="list heroes in a save profile folder")
    p_her.add_argument("save_dir", type=Path, help="profile folder containing account.dat and heroes/")
    p_her.set_defaults(func=cmd_heroes)

    p_mk = sub.add_parser("make", parents=[common], help="build a challengerift_NN.dat file from your own save")
    p_mk.add_argument("--hero", required=True, type=Path, help="path to heroes/<id>.dat")
    p_mk.add_argument("--account", type=Path, default=None, help="path to account.dat (default: beside heroes/)")
    p_mk.add_argument("--raw-save", action="store_true", help="treat --hero and --account as unencrypted protobuf")
    p_mk.add_argument(
        "--out",
        type=str,
        default=None,
        help="output .dat file or folder (default: D3_CHALLENGE_DIR or <game-dir>/rift_data; never overwrites)",
    )
    p_mk.add_argument("--game-dir", type=Path, default=None, help="game folder for default rift_data output")
    p_mk.add_argument("--snapshot", type=Path, default=None, help="recorded RiftSnapshot protobuf file")
    p_mk.add_argument("--tier", type=int, default=None, help="internal tier (0 for Greater Rift 1)")
    p_mk.add_argument("--seed", type=lambda s: int(s, 0), default=None, help="rift seed (non-zero)")
    p_mk.add_argument("--boss", type=lambda s: int(s, 0), default=None, help="rift guardian actor SNO")
    p_mk.add_argument("--dungeon-finder", type=lambda s: int(s, 0), default=None, help="dungeon finder SNO")
    p_mk.add_argument("--floor", action="append", help="floor world_sno[:population_hash] (repeatable, 1..10)")
    p_mk.add_argument("--pylon", action="append", help="pylon sno:floor:x:y (repeatable, 0..5)")
    p_mk.add_argument("--time-ms", type=int, default=None, help="target completion time in ms (default: 900000)")
    p_mk.set_defaults(func=cmd_make)

    return ap


def main(argv: list[str] | None = None) -> int:
    ap = build_parser()
    args = ap.parse_args(argv)
    schema = Schema(args.proto_dir)
    return args.func(schema, args)


if __name__ == "__main__":
    sys.exit(main())
