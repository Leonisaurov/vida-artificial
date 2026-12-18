import csv
import pathlib
import subprocess
import sys
import tempfile

binary = pathlib.Path(sys.argv[1]).resolve()


def run(*args, ok=True):
    p = subprocess.run([str(binary), *map(str, args)], text=True, capture_output=True)
    if (p.returncode == 0) != ok:
        raise AssertionError((p.args, p.returncode, p.stdout, p.stderr))
    return p


with tempfile.TemporaryDirectory() as tmp:
    root = pathlib.Path(tmp)
    state, final, metrics = root / "state.life", root / "final.life", root / "metrics.csv"
    frames = root / "frames"
    frames.mkdir()
    base = ["--headless", "--width", 17, "--height", 19, "--seed", 42,
            "--mode", "control", "--flux", 3, "--substeps", 4, "--check"]
    run(*base, "--steps", 50, "--save", state)
    run("--headless", "--load", state, "--steps", 50, "--check", "--save", final)
    direct = root / "direct.life"
    run(*base, "--steps", 100, "--save", direct, "--csv", metrics,
        "--snapshots", frames, "--every", 25)
    assert final.read_bytes() == direct.read_bytes()
    assert len(list(frames.glob("*.life"))) == 5
    with metrics.open(newline="") as f:
        rows = list(csv.DictReader(f))
    assert [int(r["tick"]) for r in rows] == [0, 25, 50, 75, 100]
    assert all(None not in r and None not in r.values() for r in rows)
    assert all(int(r["energy"]) == int(rows[0]["energy"]) + int(r["energy_in"]) - int(r["energy_out"]) for r in rows)
    run(*base, "--steps", 20, "--disturb", 5, "--disturb-at", 10)
    run("--headless", "--scenario", "reaccion", "--steps", 5, "--check")
    run("--headless", "--scenario", "copia", "--steps", 6, "--check", "--save", root / "copia.life")
    run("--headless", "--load", root / "copia.life", "--steps", 4, "--check")
    run("--headless", "--scenario", "no-existe", ok=False)
    run("--headless", "--scenario", "reaccion", "--width", 12, ok=False)
    run("--headless", "--width", 24, "--height", 24, "--density", 350, "--seed", 3,
        "--collective", "--steps", 40, "--check", "--save", root / "collective.life")
    run("--headless", "--load", root / "collective.life", "--steps", 20, "--check")
    run("--headless", "--width", 24, "--height", 24, "--density", 450, "--seed", 3,
        "--structural-copy", "--steps", 60, "--check", "--save", root / "struct.life")
    run("--headless", "--load", root / "struct.life", "--steps", 20, "--check")
    ext_csv = root / "extended.csv"
    run("--headless", "--width", 24, "--height", 24, "--density", 450, "--seed", 3,
        "--extended", "--steps", 80, "--check", "--csv", ext_csv, "--every", 20,
        "--save", root / "extended.life")
    run("--headless", "--load", root / "extended.life", "--steps", 20, "--check")
    with ext_csv.open(newline="") as f:
        reader = csv.DictReader(f)
        assert {"d_sites", "charge", "cycles", "branched"} <= set(reader.fieldnames)
        ext_rows = list(reader)
    assert len(ext_rows) == 5 and all("None" not in r for r in ext_rows)
    assert all(int(r["energy"]) == int(ext_rows[0]["energy"]) + int(r["energy_in"]) - int(r["energy_out"])
               for r in ext_rows)
    run("--headless", "--scenario", "ramificacion", "--steps", 80, "--check")
    run("--headless", "--scenario", "carga", "--steps", 80, "--check")
    run("--headless", "--scenario", "experimental-base", "--steps", 20, "--check")
    run("--headless", "--scenario", "experimental-extendido", "--steps", 20, "--check")
    run("--headless", "--scenario", "frontera", "--steps", 20, "--check")
    run("--headless", "--scenario", "reservorio", "--steps", 40, "--check",
        "--save", root / "reservorio.life")
    run("--headless", "--load", root / "reservorio.life", "--steps", 20, "--check")
    comp_csv = root / "compartments.csv"
    run("--headless", "--width", 24, "--height", 24, "--density", 450, "--seed", 3,
        "--extended", "--compartments", "--steps", 60, "--check",
        "--csv", comp_csv, "--every", 30, "--save", root / "compartments.life")
    run("--headless", "--load", root / "compartments.life", "--steps", 10, "--check")
    with comp_csv.open(newline="") as f:
        comp_reader = csv.DictReader(f)
        assert {"boundary_edges", "heat_max", "diffusion_events"} <= set(comp_reader.fieldnames)
        comp_rows = list(comp_reader)
    assert len(comp_rows) == 3 and all("None" not in r for r in comp_rows)
    assert all(int(r["energy"]) == int(comp_rows[0]["energy"]) + int(r["energy_in"])
               - int(r["energy_out"]) for r in comp_rows)
    assert any(int(r["boundary_edges"]) > 0 for r in comp_rows)
    open_csv = root / "open.csv"
    run("--headless", "--width", 24, "--height", 24, "--density", 450, "--heat", 6,
        "--seed", 3, "--open-energy", "--reservoir", 80, "--supply-xfer", 4,
        "--steps", 60, "--check", "--csv", open_csv, "--every", 30,
        "--save", root / "open.life")
    run("--headless", "--load", root / "open.life", "--steps", 20, "--check")
    with open_csv.open(newline="") as f:
        open_reader = csv.DictReader(f)
        assert {"reservoir", "reservoir_initial", "reservoir_inflow",
                "reservoir_supplied", "external_supply_units", "supply_events"} <= set(open_reader.fieldnames)
        open_rows = list(open_reader)
    assert len(open_rows) == 3 and all("None" not in r for r in open_rows)
    first = open_rows[0]
    for r in open_rows:
        assert (int(r["energy"]) + int(r["reservoir"]) ==
                int(first["energy"]) + int(first["reservoir"]) + int(r["energy_in"])
                + int(r["reservoir_inflow"]) - int(r["energy_out"]))
    assert int(open_rows[-1]["reservoir"]) < 80
    assert int(open_rows[-1]["reservoir_supplied"]) > 0
    assert int(open_rows[-1]["external_supply_units"]) == int(open_rows[-1]["reservoir_supplied"])
    const_csv = root / "const.csv"
    run("--headless", "--width", 16, "--height", 16, "--density", 350, "--heat", 4,
        "--seed", 5, "--extended", "--supply-mode", "constant", "--reservoir", 5,
        "--supply-rate", 3, "--supply-xfer", 2, "--steps", 20, "--check",
        "--csv", const_csv, "--every", 20)
    with const_csv.open(newline="") as f:
        crows = list(csv.DictReader(f))
    assert int(crows[-1]["reservoir_inflow"]) == 60
    var_csv = root / "var.csv"
    run("--headless", "--width", 16, "--height", 16, "--density", 350, "--heat", 4,
        "--seed", 5, "--extended", "--supply-mode", "variable", "--reservoir", 0,
        "--supply-rate", 5, "--supply-period", 10, "--supply-xfer", 1,
        "--steps", 30, "--check", "--csv", var_csv, "--every", 30)
    with var_csv.open(newline="") as f:
        vrows = list(csv.DictReader(f))
    assert int(vrows[-1]["reservoir_inflow"]) == 100
    run("--headless", "--supply-mode", "bogus", ok=False)
    run("--headless", "--supply-xfer", 5000, ok=False)
    run("--headless", "--load", root / "open.life", "--open-energy", ok=False)
    run("--headless", "--load", state, "--extended", ok=False)
    run("--headless", "--load", state, "--seed", 1, ok=False)
    run("--headless", "--width", 2, ok=False)
    run("--headless", "--substeps", 3, ok=False)
    run("--headless", "--video-driver", "x11", ok=False)
    run("--fps", 0, ok=False)
    run("--renderer", "invalid", ok=False)
    run("--headless", "--disturb", 2, ok=False)
    damaged = bytearray(state.read_bytes())
    damaged[-1] ^= 1
    state.write_bytes(damaged)
    run("--headless", "--load", state, ok=False)
print("CLI integration passed")
