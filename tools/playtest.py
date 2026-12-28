# SPDX-License-Identifier: GPL-3.0-or-later
"""playtest.py: runs the closed-loop playtest bot (D3_PLAYTEST=rift or rift-fight) on a copy of a save.

    python3 tools/playtest.py --exe <build>/d3.exe --save <adventure save folder>
        [--mode rift|rift-fight] [--fight-seconds 25] [--input "12:A 18:A"]
        [--timeout 180] [--log <file>] [--keep-save]

Copies the test save to a temporary folder (the original is never touched), starts the game
hidden (D3_WINDOW_HIDDEN=1) with D3_PLAYTEST=<mode>, and checks for "playtest: pass" and exit
code 0. Use --input to pass a D3_INPUT_SCRIPT that gets past the title and Continue menus into
an Adventure Mode town (Acts I-V).
"""
import argparse
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile


def copy_save(source: pathlib.Path, target: pathlib.Path) -> None:
    """Copy a test save to target and clear Windows Hidden/ReadOnly/System attributes."""
    shutil.rmtree(target, ignore_errors=True)
    shutil.copytree(source, target)
    if os.name == "nt":
        subprocess.run(
            ["attrib", "-h", "-r", "-s", str(target / "*"), "/s", "/d"],
            capture_output=True,
            check=False,
        )


def terminate_game(proc: subprocess.Popen) -> None:
    proc.terminate()
    try:
        proc.wait(timeout=15)
    except subprocess.TimeoutExpired:
        proc.kill()
        proc.wait(timeout=5)


def run_playtest(
    exe: pathlib.Path,
    save_dir: pathlib.Path,
    mode: str,
    input_script: str,
    timeout: float,
    log_path: pathlib.Path,
    extra_env: dict[str, str],
) -> tuple[int, bool]:
    env = dict(os.environ)
    env.update(extra_env)
    env["D3_PLAYTEST"] = mode
    env["D3_WINDOW_HIDDEN"] = "1"
    env["D3_SAVE_DIR"] = str(save_dir)
    if input_script:
        env["D3_INPUT_SCRIPT"] = input_script

    timed_out = False
    with open(log_path, "wb") as out:
        proc = subprocess.Popen(
            [str(exe)],
            cwd=str(exe.parent),
            env=env,
            stdout=out,
            stderr=subprocess.STDOUT,
        )
        try:
            rc = proc.wait(timeout=timeout)
        except subprocess.TimeoutExpired:
            timed_out = True
            terminate_game(proc)
            rc = -1
    return rc, timed_out


def main() -> int:
    ap = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    ap.add_argument("--exe", type=pathlib.Path, required=True, help="path to the built d3 executable")
    ap.add_argument("--save", type=pathlib.Path, required=True, help="Adventure Mode save folder (copied, never modified)")
    ap.add_argument("--mode", choices=["rift", "rift-fight"], default="rift", help="playtest mode (default: rift)")
    ap.add_argument("--fight-seconds", type=int, default=None, help="override D3_PLAYTEST_FIGHT_SECONDS in rift-fight mode")
    ap.add_argument("--input", default="10:A 16:A 22:A", help="D3_INPUT_SCRIPT to reach town from the title screen")
    ap.add_argument("--timeout", type=float, default=180.0, help="hard timeout in seconds (default: 180)")
    ap.add_argument("--log", type=pathlib.Path, default=None, help="where to save the full game log")
    ap.add_argument("--game-dir", type=pathlib.Path, default=None, help="optional D3_GAME_DIR override")
    ap.add_argument("--shader-cache", type=pathlib.Path, default=None, help="optional D3_SHADER_CACHE override")
    ap.add_argument("--keep-save", action="store_true", help="keep the copied save folder after the run")
    args = ap.parse_args()

    exe = args.exe.resolve()
    save_src = args.save.resolve()
    if not exe.is_file():
        print(f"playtest: fail setup: executable not found: {exe}", file=sys.stderr)
        return 2
    if not save_src.is_dir():
        print(f"playtest: fail setup: save folder not found: {save_src}", file=sys.stderr)
        return 2

    extra_env: dict[str, str] = {}
    if args.fight_seconds is not None:
        extra_env["D3_PLAYTEST_FIGHT_SECONDS"] = str(args.fight_seconds)
    if args.game_dir:
        extra_env["D3_GAME_DIR"] = str(args.game_dir.resolve())
    if args.shader_cache:
        extra_env["D3_SHADER_CACHE"] = str(args.shader_cache.resolve())

    work = pathlib.Path(tempfile.mkdtemp(prefix="d3-playtest-"))
    save_copy = work / "save"
    log_path = args.log.resolve() if args.log else (work / "playtest.log")
    log_path.parent.mkdir(parents=True, exist_ok=True)

    try:
        copy_save(save_src, save_copy)
        rc, timed_out = run_playtest(exe, save_copy, args.mode, args.input, args.timeout, log_path, extra_env)

        text = log_path.read_text(errors="replace")
        playtest_lines = [line for line in text.splitlines() if line.startswith("playtest: ")]
        for line in playtest_lines:
            print(line, flush=True)

        passed = any(line.strip() == "playtest: pass" for line in playtest_lines)
        if timed_out:
            print(f"playtest: fail runner: timed out after {args.timeout:.0f} s", flush=True)
            return 1
        if passed and rc == 0:
            return 0

        if not any(line.startswith("playtest: fail ") for line in playtest_lines):
            tail = text.strip().splitlines()[-10:]
            print(f"playtest: fail runner: game exited with code {rc} without pass", flush=True)
            if tail:
                print("last log lines:", flush=True)
                for line in tail:
                    print(f"    {line}", flush=True)
        return 1
    finally:
        if not args.keep_save:
            shutil.rmtree(save_copy, ignore_errors=True)
            if args.log:
                shutil.rmtree(work, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
