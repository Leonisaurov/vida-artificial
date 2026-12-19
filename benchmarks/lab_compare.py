#!/usr/bin/env python3
"""Comparable benchmarks for LifeWorld, AltWorld, and PCWorld (phase 24).

Separates:
  - Physics (base stepping without per-step audit / observer / trace)
  - Audit overhead (with per-step conservation audit)
  - Observation overhead (AltWorld --observe)
  - Tracing overhead (AltWorld --trace)
  - Rendering (SDL software frames in isolated dummy/Xvfb)
  - Memory (state + workspace bytes reported by engine when available)
"""
import csv
import os
import pathlib
import subprocess
import tempfile
import time

ROOT = pathlib.Path(__file__).resolve().parent.parent
BUILD = ROOT / "build-linux"
OUT = ROOT / "benchmarks" / "results" / "lab_compare_phase24.csv"


def measure(cmd, env=None):
    t0 = time.perf_counter()
    r = subprocess.run(cmd, capture_output=True, text=True, env=env)
    dt_ms = (time.perf_counter() - t0) * 1000.0
    if r.returncode != 0:
        raise RuntimeError(f"cmd failed: {cmd}\n{r.stderr}")
    return dt_ms, r.stdout


def main():
    rows = []
    with tempfile.TemporaryDirectory(prefix="bench24-") as tmp:
        tmp = pathlib.Path(tmp)
        for size in (32, 64, 128):
            steps = 80 if size <= 64 else 40
            # LifeWorld: physics (default) vs extended
            for label, extra in [
                ("physics_base", []),
                ("physics_extended", ["--extended", "--compartments"]),
            ]:
                ms, _ = measure([
                    str(BUILD / "life-sim"), "--headless",
                    "--width", str(size), "--height", str(size),
                    "--density", "250", "--seed", "7", "--steps", str(steps),
                    "--check", *extra,
                ])
                rows.append({
                    "engine": "LifeWorld", "category": label, "size": size,
                    "steps": steps, "ms_total": f"{ms:.2f}",
                    "us_per_step": f"{ms * 1000.0 / steps:.1f}",
                    "memory_bytes": size * size * 16,
                    "notes": "life-sim headless --check",
                })

            # AltWorld: physics_no_audit, with_audit, observe, trace
            for label, extra in [
                ("physics_no_audit", ["--no-step-audit"]),
                ("with_audit", ["--check"]),
                ("with_observe", ["--check", "--observe"]),
                ("with_trace", ["--check", "--trace"]),
            ]:
                csv_p = tmp / f"alt_{size}_{label}.csv"
                ms, _ = measure([
                    str(BUILD / "alt-sim"), "--mode", "D", "--size", str(size),
                    "--density", "250", "--seed", "7", "--steps", str(steps),
                    "--branched", "--csv", str(csv_p), *extra,
                ])
                mem = ""
                with csv_p.open(newline="") as f:
                    row = next(csv.DictReader(f), {})
                    mem = row.get("memory_bytes", "")
                rows.append({
                    "engine": "AltWorld", "category": label, "size": size,
                    "steps": steps, "ms_total": f"{ms:.2f}",
                    "us_per_step": f"{ms * 1000.0 / steps:.1f}",
                    "memory_bytes": mem,
                    "notes": f"alt-sim {' '.join(extra)}",
                })

            # PCWorld: physics_no_audit, with_audit, with_flux_audit
            for label, extra in [
                ("physics_no_audit", ["--no-audit"]),
                ("with_audit", ["--check"]),
                ("with_flux_audit", ["--check", "--audit-out", str(tmp / f"pc_aud_{size}.csv")]),
            ]:
                csv_p = tmp / f"pc_{size}_{label}.csv"
                ms, _ = measure([
                    str(BUILD / "pc-sim"), "--size", str(size),
                    "--density", "250", "--composition", "XYZPQW",
                    "--seed", "7", "--steps", str(steps),
                    "--csv", str(csv_p), *extra,
                ])
                mem = ""
                with csv_p.open(newline="") as f:
                    row = next(csv.DictReader(f), {})
                    mem = row.get("memory_bytes", "")
                rows.append({
                    "engine": "PCWorld", "category": label, "size": size,
                    "steps": steps, "ms_total": f"{ms:.2f}",
                    "us_per_step": f"{ms * 1000.0 / steps:.1f}",
                    "memory_bytes": mem,
                    "notes": f"pc-sim {' '.join(extra)}",
                })

        # Rendering benchmarks (isolated SDL software dummy / Xvfb)
        dummy_env = dict(os.environ)
        dummy_env.pop("WAYLAND_DISPLAY", None)
        dummy_env.pop("XDG_SESSION_TYPE", None)
        dummy_env["SDL_VIDEODRIVER"] = "dummy"
        dummy_env["SDL_AUDIODRIVER"] = "dummy"
        dummy_env["SDL_RENDER_DRIVER"] = "software"

        ms, _ = measure([str(BUILD / "life-sim"), "--scenario", "experimental-integrado", "--ui-frames", "12"], env=dummy_env)
        rows.append({"engine": "LifeWorld", "category": "render_12_frames", "size": 64, "steps": 12,
                     "ms_total": f"{ms:.2f}", "us_per_step": f"{ms * 1000.0 / 12:.1f}",
                     "memory_bytes": "", "notes": "SDL dummy software"})

        ms, _ = measure([str(BUILD / "alt-ui"), "--mode", "D", "--size", "48", "--seed", "7", "--frames", "12"], env=dummy_env)
        rows.append({"engine": "AltWorld", "category": "render_12_frames", "size": 48, "steps": 12,
                     "ms_total": f"{ms:.2f}", "us_per_step": f"{ms * 1000.0 / 12:.1f}",
                     "memory_bytes": "", "notes": "SDL dummy software"})

        ms, _ = measure([str(BUILD / "pc-ui"), "--scenario", "disperso", "--frames", "12"], env=dummy_env)
        rows.append({"engine": "PCWorld", "category": "render_12_frames", "size": 28, "steps": 12,
                     "ms_total": f"{ms:.2f}", "us_per_step": f"{ms * 1000.0 / 12:.1f}",
                     "memory_bytes": "", "notes": "SDL dummy software"})

    OUT.parent.mkdir(parents=True, exist_ok=True)
    with OUT.open("w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=["engine", "category", "size", "steps", "ms_total", "us_per_step", "memory_bytes", "notes"])
        w.writeheader()
        w.writerows(rows)

    print(f"Wrote {len(rows)} rows to {OUT}")
    for r in rows:
        print(f"{r['engine']:10s} | {r['category']:18s} | {r['size']:3}x{r['size']:<3} | "
              f"{float(r['ms_total']):7.2f} ms | {float(r['us_per_step']):7.1f} us/step | mem={r['memory_bytes']}")


if __name__ == "__main__":
    main()
