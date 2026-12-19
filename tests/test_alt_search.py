#!/usr/bin/env python3
"""CLI checks for the phase-22 external instrument alt-search and trace."""
import csv
import pathlib
import subprocess
import sys
import tempfile


def run_csv(binary, args, tmp, name):
    out = pathlib.Path(tmp) / name
    cmd = [str(binary), *map(str, args), "--out", str(out)]
    subprocess.run(cmd, check=True, capture_output=True, text=True)
    with out.open(newline="") as f:
        return list(csv.DictReader(f))


def main():
    search = pathlib.Path(sys.argv[1]).resolve()
    sim = pathlib.Path(sys.argv[2]).resolve()
    with tempfile.TemporaryDirectory(prefix="altsearch-") as tmp:
        root = pathlib.Path(tmp)
        # Exact realizable census: selective table has zero branched
        # realizations; branched table has degree 3 and degree 4 realizations.
        sel = run_csv(search, ["census", "--selective", "--max-n", "5"], tmp,
                      "sel.csv")
        by_n = {int(r["n"]): r for r in sel}
        assert int(by_n[5]["realizable_configs"]) > 0
        assert int(by_n[5]["maxdeg3"]) == 0 and int(by_n[5]["maxdeg2"]) > 0
        assert int(by_n[4]["realizable_configs"]) == 11
        br = run_csv(search, ["census", "--branched", "--max-n", "5"], tmp,
                     "br.csv")
        b = {int(r["n"]): r for r in br}
        assert int(b[4]["realizable_configs"]) == 2162
        assert int(b[5]["realizable_configs"]) == 23745
        assert int(b[5]["maxdeg3"]) > 0 and int(b[5]["maxdeg4"]) > 0
        # Evaluate bounded candidate set: equal composition and equal total
        # energy, differing geometry; all audited; no fitness in engine.
        rows = run_csv(search, ["evaluate", "--size", "5", "--composition", "D",
                                "--budget", "4", "--steps", "20", "--seeds", "1",
                                "--density", "300"], tmp, "ev.csv")
        assert len(rows) == 4, rows
        assert all(r["audit_ok"] == "1" for r in rows)
        energies = {r["energy_total"] for r in rows}
        assert len(energies) == 1, energies
        assert len({r["max_degree"] for r in rows}) >= 2
        # Perturbation + no-flow controls remain audited and deterministic.
        d1 = run_csv(search, ["evaluate", "--size", "4", "--composition", "D",
                              "--budget", "2", "--steps", "15", "--seeds", "1",
                              "--no-flow", "--disturb-at", "5",
                              "--disturb-count", "2"], tmp, "d1.csv")
        d2 = run_csv(search, ["evaluate", "--size", "4", "--composition", "D",
                              "--budget", "2", "--steps", "15", "--seeds", "1",
                              "--no-flow", "--disturb-at", "5",
                              "--disturb-count", "2"], tmp, "d2.csv")
        assert all(r["audit_ok"] == "1" and r["perturbed"] == "1" for r in d1)
        assert [r["hash"] for r in d1] == [r["hash"] for r in d2]
        # Assembly probe from dispersed matter with and without a seed.
        for extra in ([], ["--seed"], ["--seed", "--no-prebond"]):
            a = run_csv(search, ["assemble", "--size", "4", "--composition", "D",
                                 "--steps", "25", "--seeds", "2",
                                 "--density", "300", "--types", "mixed", *extra],
                        tmp, "asm.csv")
            assert len(a) == 2 and all(r["audit_ok"] == "1" for r in a)
        # Trace instrumentation: exact provenance audit and no hash change.
        base = ["--mode", "D", "--size", "24", "--steps", "40", "--seed", "5",
                "--density", "400", "--heat", "5", "--budget", "120",
                "--supply-rate", "2", "--supply-period", "3",
                "--sink-rate", "1", "--sink-period", "4", "--check",
                "--branched"]
        c0 = root / "c0.csv"
        c1 = root / "c1.csv"
        subprocess.run([str(sim), *map(str, base), "--csv", str(c0)],
                       check=True, capture_output=True)
        subprocess.run([str(sim), *map(str, base), "--trace", "--observe",
                        "--csv", str(c1)], check=True, capture_output=True)
        r0 = list(csv.DictReader(c0.open()))[0]
        r1 = list(csv.DictReader(c1.open()))[0]
        assert r0["hash"] == r1["hash"], "trace altero el hash"
        assert r1["audit_ok"] == "1" and r1["trace_audit_ok"] == "1"
        assert int(r1["trace_events"]) > 0
        # Observer sampling frequency: skipped updates reduce extraction work
        # and decimated observation keeps physics identical.
        c2 = root / "c2.csv"
        subprocess.run([str(sim), *map(str, base), "--observe-every", "5",
                        "--observe", "--csv", str(c2)], check=True,
                       capture_output=True)
        r2 = list(csv.DictReader(c2.open()))[0]
        assert r2["hash"] == r0["hash"]
        assert int(r2["obs_updates"]) < int(r1["obs_updates"])
    print("alt-search checks passed")


if __name__ == "__main__":
    main()
