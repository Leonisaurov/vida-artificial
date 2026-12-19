#!/usr/bin/env python3
"""CLI checks for the third experimental engine pc-sim."""
import csv
import pathlib
import subprocess
import sys
import tempfile


def run(sim, args, tmp, name, check=True):
    out = pathlib.Path(tmp) / name
    cmd = [str(sim), *map(str, args), "--csv", str(out)]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if check:
        assert r.returncode == 0, r.stderr
    with out.open(newline="") as f:
        rows = list(csv.DictReader(f))
    assert rows, "sin filas"
    row = rows[0]
    assert len(row) == 73, len(row)
    assert row["audit_ok"] == "1", row
    return row


def main():
    sim = pathlib.Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(prefix="pc-") as tmp:
        base = ["--size", "12", "--steps", "40", "--seed", "4"]
        # Fixtures: designed positive controls.
        ring = run(sim, [*base, "--density", "0", "--fixture", "ring",
                         "--break", "0"], tmp, "ring.csv")
        assert ring["membranes"] == "1"
        assert ring["closed_membranes"] == "1"
        assert ring["edges"] == "16" and ring["cycles"] == "1"
        assert ring["bonded_sites"] == "16"
        # Selective flux attenuates heat/charge exchange across membrane bonds.
        a = run(sim, [*base, "--density", "100", "--composition", "XYZ",
                      "--fixture", "ring", "--heat", "6", "--budget", "30",
                      "--supply-rate", "2", "--supply-period", "2"],
                tmp, "flux.csv")
        b = run(sim, [*base, "--density", "100", "--composition", "XYZ",
                      "--fixture", "ring", "--heat", "6", "--budget", "30",
                      "--supply-rate", "2", "--supply-period", "2",
                      "--no-flux"], tmp, "noflux.csv")
        assert a["heat_blocked"] != b["heat_blocked"] or \
               a["charge_blocked"] != b["charge_blocked"]
        # Cycle mechanism: Z -> W uses charge and dissipates heat; W -> Z
        # returns charge; no heat-to-charge path.  Off toggle gives zero.
        cyc = run(sim, [*base, "--density", "0", "--fixture", "cycle",
                        "--cycle-rate", "100", "--steps", "60"],
                  tmp, "cycle.csv")
        assert int(cyc["cycle_zw"]) > 0 and int(cyc["cycle_wz"]) > 0
        off = run(sim, [*base, "--density", "0", "--fixture", "cycle",
                        "--no-cycle", "--steps", "60"], tmp, "nocycle.csv")
        assert off["cycle_zw"] == "0" and off["cycle_wz"] == "0"
        # Template copy: local Q-Q bond costs 2 charge and needs pairing.
        tpl = run(sim, [*base, "--size", "12", "--density", "0",
                        "--fixture", "template", "--budget", "40",
                        "--supply-rate", "2", "--supply-period", "1",
                        "--form", "10", "--break", "0", "--copy", "60",
                        "--move", "0", "--rotate", "0", "--steps", "80"],
                  tmp, "template.csv")
        assert int(tpl["copy_attempts"]) > 0
        nocopy = run(sim, [*base, "--size", "12", "--density", "0",
                           "--fixture", "template", "--budget", "40",
                           "--supply-rate", "2", "--supply-period", "1",
                           "--form", "10", "--break", "0", "--no-copy",
                           "--move", "0", "--rotate", "0", "--steps", "80"],
                     tmp, "nocopy.csv")
        assert nocopy["copy_success"] == "0"
        notpl = run(sim, [*base, "--size", "12", "--density", "0",
                          "--fixture", "template", "--budget", "40",
                          "--supply-rate", "2", "--supply-period", "1",
                          "--form", "10", "--break", "0", "--no-template",
                          "--copy", "60", "--move", "0", "--rotate", "0",
                          "--steps", "80"], tmp, "notpl.csv")
        assert notpl["copy_success"] == "0"
        # Determinism and save/load round trip.
        args = ["--size", "16", "--steps", "50", "--seed", "7", "--density",
                "250", "--composition", "XYZPQW", "--budget", "80",
                "--supply-rate", "3", "--supply-period", "2", "--sink-rate",
                "1", "--sink-period", "3", "--heat", "2", "--charge", "3"]
        d1 = run(sim, args, tmp, "d1.csv")
        d2 = run(sim, args, tmp, "d2.csv")
        assert d1["hash"] == d2["hash"]
        save = pathlib.Path(tmp) / "world.pcsave"
        r = subprocess.run([str(sim), *map(str, args), "--save", str(save),
                            "--csv", str(pathlib.Path(tmp) / "sv.csv")],
                           capture_output=True, text=True)
        assert r.returncode == 0, r.stderr
        loaded = run(sim, ["--load", str(save), "--steps", "0"], tmp,
                     "ld.csv")
        saved = list(csv.DictReader((pathlib.Path(tmp) / "sv.csv").open()))[0]
        assert loaded["hash"] == saved["hash"], "carga altera el estado"
        resumed = run(sim, ["--load", str(save), "--steps", "10"], tmp,
                      "rs.csv")
        direct_args = list(args)
        direct_args[3] = "60"
        direct = run(sim, direct_args, tmp, "dr.csv")
        assert resumed["hash"] == direct["hash"], "misma trayectoria tras carga"
        # Supply ledger and counters identity.
        assert int(d1["flow_in"]) == int(d1["supplied"])
        assert int(d1["reservoir_final"]) == \
            int(d1["reservoir_initial"]) - int(d1["supplied"])
        # Conservation: energy + reservoir + sink output is constant.
        e0 = int(d1["energy_total"]) + int(d1["reservoir_final"]) + \
            int(d1["flow_out"])
        z = run(sim, [*args, "--steps", "0"], tmp, "z.csv")
        assert e0 == int(z["energy_total"]) + int(z["reservoir_final"])
        # Fixtures are audited; unknown fixture fails cleanly.
        bad = subprocess.run([str(sim), "--fixture", "x", "--size", "8"],
                             capture_output=True, text=True)
        assert bad.returncode != 0
    print("pc-cli checks passed")


if __name__ == "__main__":
    main()
