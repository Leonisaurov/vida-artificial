#!/usr/bin/env python3
"""Build the current sources with the bounded-RNG fast path removed."""
import argparse
import pathlib
import shutil
import subprocess

p = argparse.ArgumentParser()
p.add_argument("--output", type=pathlib.Path, required=True)
p.add_argument("--cc", default="cc")
args = p.parse_args()
root = pathlib.Path(__file__).resolve().parents[1]
work = args.output.resolve().parent / "baseline-sources"
work.mkdir(parents=True, exist_ok=False)
shutil.copytree(root / "src", work / "src")
shutil.copytree(root / "include", work / "include")
rng = work / "src/core/rng.c"
line = "    if ((bound & (bound-1u)) == 0) return life_rng_next(rng) & (bound-1u);\n"
source = rng.read_text()
if source.count(line) != 1:
    raise RuntimeError("Baseline optimization marker changed")
rng.write_text(source.replace(line, ""))
subprocess.run([args.cc, "-O2", "-g", "-std=c17", "-Wall", "-Wextra", "-Wpedantic",
                "-I" + str(work / "include"), str(work / "src/core/rng.c"),
                str(work / "src/core/world.c"), str(work / "src/io/save.c"),
                str(work / "src/cli/main.c"), "-o", str(args.output.resolve())], check=True)
