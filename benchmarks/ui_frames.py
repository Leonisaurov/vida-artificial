#!/usr/bin/env python3
"""Measure forced UI frames under an isolated Xvfb or the current session.

By default it starts an isolated Xvfb and uses the software renderer. With
--no-xvfb and --video-driver wayland/x11 it can measure a real GPU/vsync
window in the current session. It reports wall time, process CPU time per
frame, peak RSS and the SDL video/renderer actually selected.
"""
import argparse
import csv
import os
import pathlib
import re
import subprocess
import tempfile
import time


def free_display():
    for n in range(80, 120):
        if not pathlib.Path(f"/tmp/.X11-unix/X{n}").exists() and not pathlib.Path(f"/tmp/.X{n}-lock").exists():
            return n
    raise RuntimeError("no free X display")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=pathlib.Path, default=pathlib.Path("build-linux/life-sim"))
    parser.add_argument("--scenario", default="disperso")
    parser.add_argument("--frames", type=int, default=300)
    parser.add_argument("--label", default="x11-software")
    parser.add_argument("--output", type=pathlib.Path, required=True)
    parser.add_argument("--video-driver", choices=["x11", "wayland"], default="x11")
    parser.add_argument("--renderer", choices=["auto", "software"], default="software")
    parser.add_argument("--no-xvfb", action="store_true",
                        help="use the current display/Wayland session instead of starting Xvfb")
    args = parser.parse_args()
    if args.frames < 1:
        parser.error("frames must be positive")
    xvfb = None
    env = os.environ.copy()
    if not args.no_xvfb:
        if args.video_driver != "x11":
            parser.error("--no-xvfb is required for Wayland measurement")
        display = f":{free_display()}"
        xvfb = subprocess.Popen(["Xvfb", display, "-screen", "0", "1440x900x24",
                                 "-nolisten", "tcp", "-ac"],
                                stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        deadline = time.monotonic() + 5.0
        sock = pathlib.Path("/tmp/.X11-unix") / ("X" + display[1:])
        while time.monotonic() < deadline and not sock.exists():
            if xvfb.poll() is not None:
                raise RuntimeError("Xvfb exited early")
            time.sleep(0.05)
        env["DISPLAY"] = display
        env.pop("WAYLAND_DISPLAY", None)
    env.pop("SDL_VIDEODRIVER", None)
    try:
        cmd = [str(args.binary.resolve()), "--video-driver", args.video_driver,
               "--renderer", args.renderer, "--scenario", args.scenario,
               "--ui-frames", str(args.frames)]
        start = time.perf_counter()
        with tempfile.TemporaryFile(mode="w+") as log:
            proc = subprocess.Popen(cmd, env=env, stdout=log, stderr=subprocess.STDOUT)
            _, status, usage = os.wait4(proc.pid, 0)
            wall = time.perf_counter() - start
            log.seek(0)
            text = log.read()
        code = os.waitstatus_to_exitcode(status)
        if code != 0:
            raise RuntimeError(f"life-sim exited with {code}\n{text}")
        video = re.search(r"^SDL video: (.+)$", text, re.MULTILINE)
        renderer = re.search(r"^SDL renderer: (.+)$", text, re.MULTILINE)
        row = {
            "label": args.label, "scenario": args.scenario, "frames": args.frames,
            "video_driver": video.group(1) if video else "",
            "renderer": renderer.group(1) if renderer else "",
            "wall_seconds": round(wall, 4),
            "user_seconds": round(usage.ru_utime, 4),
            "sys_seconds": round(usage.ru_stime, 4),
            "wall_ms_per_frame": round(1000.0 * wall / args.frames, 3),
            "cpu_ms_per_frame": round(1000.0 * (usage.ru_utime + usage.ru_stime) / args.frames, 3),
            "peak_rss_kib": usage.ru_maxrss,
        }
        exists = args.output.exists() and args.output.stat().st_size > 0
        if exists:
            with args.output.open(newline="") as f:
                old_fields = next(csv.reader(f))
            if old_fields != list(row):
                raise RuntimeError("output CSV has an incompatible header; use a fresh output file")
        with args.output.open("a", newline="") as f:
            writer = csv.DictWriter(f, list(row))
            if not exists:
                writer.writeheader()
            writer.writerow(row)
        print(" ".join(f"{k}={v}" for k, v in row.items()))
    finally:
        if xvfb is not None:
            xvfb.terminate()
            try:
                xvfb.wait(timeout=3.0)
            except subprocess.TimeoutExpired:
                xvfb.kill()


if __name__ == "__main__":
    main()
