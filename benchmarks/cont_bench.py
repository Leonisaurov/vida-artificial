#!/usr/bin/env python3
"""Benchmark reproducible del universo continuo: tiempo/paso por tamano y memoria del estado."""
import csv, os, subprocess, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BIN = os.path.join(ROOT, "build-linux", "cont-sim")
OUT = os.path.join(ROOT, "benchmarks", "results", "cont_phase25.csv")

def main():
    rows = []
    for n, steps in [(300, 400), (2000, 200), (8000, 80)]:
        t0 = time.perf_counter()
        o = subprocess.check_output([BIN, "--particles", str(n), "--steps", str(steps),
                                     "--seed", "7", "--check"], text=True)
        ms = (time.perf_counter() - t0) * 1000.0
        d = dict(t.split("=", 1) for t in o.split() if "=" in t)
        # memoria aproximada del estado: 48B/particula (ver ContParticle) + enlaces
        mem = n * 48 + int(d.get("bonds", "0")) * 24
        rows.append({"particles": n, "steps": steps, "ms_total": round(ms, 2),
                     "us_per_step": round(ms * 1000.0 / steps, 1),
                     "state_bytes_approx": mem,
                     "bonds": d.get("bonds", ""), "reactions": d.get("reactions", ""),
                     "drift_per_particle": d.get("drift_per_particle", "")})
        print(rows[-1])
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=list(rows[0].keys()), lineterminator="\n"); w.writeheader(); w.writerows(rows)
    print(f"OK -> {OUT}")
if __name__ == "__main__":
    main()
