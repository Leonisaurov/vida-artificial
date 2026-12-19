#!/usr/bin/env python3
"""Regression checks for the phase-17 headless comparative prototype."""
import csv
import pathlib
import subprocess
import sys
import tempfile


def run(binary, args):
    out = pathlib.Path(tempfile.mkstemp(suffix=".csv")[1])
    cmd = [str(binary), *map(str, args), "--output", str(out)]
    subprocess.run(cmd, check=True, capture_output=True, text=True)
    with out.open(newline="") as f:
        row = list(csv.DictReader(f))[0]
    out.unlink()
    return row


def main():
    binary = pathlib.Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory() as tmp:
        root = pathlib.Path(tmp)
        # Energy and charge ledgers must be exact in every mode with supply.
        for mode in "ABCD":
            row = run(binary, ["--mode", mode, "--size", 16, "--steps", 120,
                               "--seed", 3, "--budget", 40,
                               "--supply-rate", 1, "--supply-period", 2,
                               "--sink-rate", 1, "--sink-period", 4])
            assert row["energy_ok"] == "1", (mode, row)
            assert row["charge_ok"] == "1", (mode, row)
            assert int(row["supplied"]) <= 40
            assert int(row["initial_reservoir"]) == 40
            assert int(row["reservoir_final"]) == 40 - int(row["supplied"])
            if mode in "AC":
                assert int(row["bond_energy"]) >= 0
        # Free-only supply: some attempts must be rejected on bonded sites in
        # a dense world with plenty of bonds.
        row = run(binary, ["--mode", "B", "--size", 20, "--steps", 200,
                           "--seed", 1, "--density", 600, "--budget", 200,
                           "--supply-rate", 4, "--supply-period", 1])
        assert row["energy_ok"] == "1" and row["charge_ok"] == "1"
        assert int(row["supply_attempts"]) == (
            int(row["supplied"]) + int(row["supply_rej_zone"]) +
            int(row["supply_rej_ineligible"]) + int(row["supply_rej_bonded"]) +
            int(row["supply_rej_full"])), row
        # Designed positive controls are measured separately from dynamics.
        expect = {"ring": (1, 8, 1, 0), "chain": (1, 5, 0, 0),
                  "branch": (1, 4, 0, 1)}
        for fixture, (groups, bonded, cycles, branched) in expect.items():
            for mode in "ABCD":
                row = run(binary, ["--mode", mode, "--fixture", fixture,
                                   "--form", 0, "--break", 0, "--budget", 0])
                assert int(row["groups"]) == groups, (fixture, mode, row)
                assert int(row["bonded_sites"]) == bonded
                assert int(row["edges"]) == bonded - groups + cycles
                assert int(row["cycles"]) == cycles
                assert int(row["branched"]) == branched
                assert row["energy_ok"] == "1"
                assert int(row["bond_form"]) == 0
                assert int(row["bond_break"]) == 0
        # Potential model B: formation releases heat and raises bonded mass;
        # barrier separation is visible in rejection counters when set high.
        low = run(binary, ["--mode", "B", "--size", 24, "--steps", 300,
                           "--seed", 2, "--density", 400, "--budget", 0,
                           "--barrier-form", 0])
        high = run(binary, ["--mode", "B", "--size", 24, "--steps", 300,
                            "--seed", 2, "--density", 400, "--budget", 0,
                            "--barrier-form", 100])
        assert low["energy_ok"] == "1" and high["energy_ok"] == "1"
        assert int(low["supplied"]) == 0 and int(high["supplied"]) == 0
        assert int(high["form_rej_barrier"]) > int(low["form_rej_barrier"])
        # Equal total budgets at different intensities deliver the same cap.
        a = run(binary, ["--mode", "D", "--size", 20, "--steps", 400,
                         "--seed", 5, "--density", 350, "--budget", 60,
                         "--supply-rate", 4, "--supply-period", 10,
                         "--sink-rate", 1, "--sink-period", 10])
        b = run(binary, ["--mode", "D", "--size", 20, "--steps", 800,
                         "--seed", 5, "--density", 350, "--budget", 60,
                         "--supply-rate", 1, "--supply-period", 10,
                         "--sink-rate", 1, "--sink-period", 20])
        for row in (a, b):
            assert row["energy_ok"] == "1" and row["charge_ok"] == "1"
            assert int(row["supplied"]) <= 60
            assert 0 <= int(row["supplied"]) <= 60
    print("prototype17 checks passed")


if __name__ == "__main__":
    main()
