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
    props_csv = root / "bond_props.csv"
    run("--headless", "--scenario", "propiedades-enlace", "--steps", 5, "--check",
        "--csv", props_csv, "--every", 1, "--save", root / "bond_props.life")
    with props_csv.open(newline="") as f:
        props_rows = list(csv.DictReader(f))
    assert {"bond_energy", "bond_prop_formations", "bond_prop_breaks",
            "energy_shares"} <= set(props_rows[0])
    assert all("None" not in r for r in props_rows)
    assert int(props_rows[-1]["bond_energy"]) > int(props_rows[-1]["bonds"])
    assert int(props_rows[-1]["energy_shares"]) > 0
    assert all(int(r["energy"]) == int(props_rows[0]["energy"])
               for r in props_rows)
    # El guardado v5 conserva las propiedades de enlace y su trayectoria.
    run("--headless", "--load", root / "bond_props.life", "--steps", 5, "--check")
    run("--headless", "--scenario", "seguimiento-fragmentos", "--steps", 5,
        "--check")
    run("--headless", "--scenario", "propiedades-enlace", "--steps", 2, "--check",
        "--save", root / "bond_props_direct.life")
    run("--headless", "--load", root / "bond_props_direct.life", "--steps", 3,
        "--check")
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
    # External inflows are per virtual-time unit and coherent with --substeps.
    sub_csv = {}
    for sub, steps in ((1, 12), (4, 48)):
        path = root / f"sub{sub}.csv"
        run("--headless", "--width", 12, "--height", 10, "--density", 250, "--heat", 4,
            "--seed", 9, "--extended", "--supply-mode", "constant", "--reservoir", 0,
            "--supply-rate", 3, "--supply-xfer", 4, "--substeps", sub,
            "--steps", steps, "--check", "--csv", path, "--every", steps)
        with path.open(newline="") as f:
            sub_csv[sub] = list(csv.DictReader(f))[-1]
    assert int(sub_csv[1]["reservoir_inflow"]) == 36
    assert int(sub_csv[4]["reservoir_inflow"]) == 36
    var_sub = {}
    for sub, steps in ((1, 12), (4, 48)):
        path = root / f"varsub{sub}.csv"
        run("--headless", "--width", 12, "--height", 10, "--density", 250, "--heat", 4,
            "--seed", 9, "--extended", "--supply-mode", "variable", "--reservoir", 0,
            "--supply-rate", 5, "--supply-period", 4, "--supply-xfer", 1,
            "--substeps", sub, "--steps", steps, "--check", "--csv", path, "--every", steps)
        with path.open(newline="") as f:
            var_sub[sub] = list(csv.DictReader(f))[-1]
    assert int(var_sub[1]["reservoir_inflow"]) == 40
    assert int(var_sub[4]["reservoir_inflow"]) == 40
    spatial_csv = root / "spatial.csv"
    run("--headless", "--width", 24, "--height", 24, "--density", 0, "--heat", 10,
        "--seed", 7, "--spatial-energy", "--reservoir", 80, "--supply-xfer", 4,
        "--supply-zone", "left", "--sink-zone", "right", "--sink-rate", 3,
        "--steps", 60, "--check", "--csv", spatial_csv, "--every", 30,
        "--save", root / "spatial.life")
    run("--headless", "--load", root / "spatial.life", "--steps", 20, "--check")
    with spatial_csv.open(newline="") as f:
        spatial_reader = csv.DictReader(f)
        assert {"wall_blocked_edges", "permeable_boundary_edges", "interior_regions",
                "exterior_regions", "interior_sites", "exterior_sites",
                "interior_heat", "exterior_heat", "largest_interior",
                "heat_sink_events", "heat_sink_units"} <= set(spatial_reader.fieldnames)
        spatial_rows = list(spatial_reader)
    assert len(spatial_rows) == 3 and all("None" not in r for r in spatial_rows)
    sfirst = spatial_rows[0]
    for r in spatial_rows:
        assert (int(r["energy"]) + int(r["reservoir"]) ==
                int(sfirst["energy"]) + int(sfirst["reservoir"]) + int(r["energy_in"])
                + int(r["reservoir_inflow"]) - int(r["energy_out"]))
    assert int(spatial_rows[-1]["heat_sink_units"]) > 0
    assert int(spatial_rows[-1]["heat_sink_events"]) == int(spatial_rows[-1]["heat_sink_units"])
    assert int(spatial_rows[-1]["heat_sink_units"]) == int(spatial_rows[-1]["energy_out"])
    integrated_csv = root / "integrated.csv"
    run("--headless", "--scenario", "experimental-integrado", "--steps", 60, "--check",
        "--csv", integrated_csv, "--every", 30, "--save", root / "integrated.life")
    run("--headless", "--load", root / "integrated.life", "--steps", 20, "--check")
    with integrated_csv.open(newline="") as f:
        integrated_rows = list(csv.DictReader(f))
    assert len(integrated_rows) == 3 and all("None" not in r for r in integrated_rows)
    assert int(integrated_rows[-1]["wall_blocked_edges"]) == int(integrated_rows[-1]["boundary_edges"])
    assert int(integrated_rows[-1]["permeable_boundary_edges"]) == 0
    assert int(integrated_rows[-1]["heat_sink_units"]) > 0
    assert int(integrated_rows[-1]["reservoir_inflow"]) == 60
    ifirst = integrated_rows[0]
    for r in integrated_rows:
        assert (int(r["energy"]) + int(r["reservoir"]) ==
                int(ifirst["energy"]) + int(ifirst["reservoir"]) + int(r["energy_in"])
                + int(r["reservoir_inflow"]) - int(r["energy_out"]))
    # Fase 12: escenarios de química estructural y topología periódica.
    run("--headless", "--scenario", "quimica-estructural", "--steps", 120, "--check",
        "--save", root / "estruct.life")
    run("--headless", "--load", root / "estruct.life", "--steps", 20, "--check")
    topo_csv = root / "topologia.csv"
    run("--headless", "--scenario", "topologia-periodica", "--steps", 1, "--check",
        "--csv", topo_csv, "--every", 1)
    with topo_csv.open(newline="") as f:
        treader = csv.DictReader(f)
        assert {"periodic_regions", "periodic_sites", "periodic_heat",
                "interior_regions", "exterior_regions"} <= set(treader.fieldnames)
        trows = list(treader)
    assert len(trows) == 2 and all("None" not in r for r in trows)
    assert int(trows[-1]["periodic_regions"]) == 2
    assert int(trows[-1]["interior_regions"]) == 1
    assert int(trows[-1]["exterior_regions"]) == 0
    assert int(trows[-1]["interior_regions"]) > 0
    run("--headless", "--scenario", "experimental-integrado-estructural",
        "--steps", 60, "--check", "--save", root / "integrado_estruct.life")
    run("--headless", "--load", root / "integrado_estruct.life", "--steps", 20, "--check")
    targ_csv = root / "targeted.csv"
    run("--headless", "--width", 24, "--height", 24, "--density", 450, "--heat", 12,
        "--seed", 4, "--spatial-energy", "--supply-targeted", "--reservoir", 80,
        "--supply-xfer", 4, "--supply-zone", "center", "--steps", 40, "--check",
        "--csv", targ_csv, "--every", 20)
    with targ_csv.open(newline="") as f:
        trows = list(csv.DictReader(f))
    for r in trows:
        assert int(r["supply_rejected_zone"]) == 0
        assert (int(r["external_supply_units"]) + int(r["supply_rejected_zone"]) +
                int(r["supply_rejected_full"]) +
                int(r["supply_rejected_ineligible"]) == int(r["supply_attempts"]))
    bond_acc_csv = root / "bond_accounting.csv"
    run("--headless", "--width", 24, "--height", 24, "--density", 400,
        "--heat", 12, "--seed", 4, "--steps", 60, "--check",
        "--bond-accounting", "--csv", bond_acc_csv, "--every", 30)
    with bond_acc_csv.open(newline="") as f:
        acc_rows = list(csv.DictReader(f))
    assert len(acc_rows) == 3
    for r in acc_rows:
        assert int(r["struct_events"]) == (
            int(r["struct_incorporations"]) + int(r["struct_releases"]) +
            int(r["struct_transmutes"]))
    struct_csv = root / "structchem.csv"
    run("--headless", "--width", 24, "--height", 24, "--density", 450, "--heat", 12,
        "--seed", 4, "--structural-chem", "--steps", 60, "--check",
        "--csv", struct_csv, "--every", 30)
    with struct_csv.open(newline="") as f:
        srows = list(csv.DictReader(f))
    assert len(srows) == 3
    for r in srows:
        assert (int(r["struct_incorporations"]) + int(r["struct_releases"]) +
                int(r["struct_transmutes"]) == int(r["struct_events"]))
    seeded_csv = root / "seeded.csv"
    run("--headless", "--width", 24, "--height", 24, "--density", 0, "--heat", 0,
        "--mutation", 0, "--boundary", "periodic", "--seed-structure", "ring",
        "--structure-size", "5", "--no-transport", "--no-diffusion",
        "--no-reactions", "--no-bonds", "--steps", 5, "--check",
        "--csv", seeded_csv, "--every", 5)
    with seeded_csv.open(newline="") as f:
        seed_rows = list(csv.DictReader(f))
    assert int(seed_rows[0]["bonds"]) == 16 and int(seed_rows[0]["ring_groups"]) == 1
    run("--headless", "--seed-structure", "ring", ok=False)
    run("--headless", "--seed-structure", "chain", "--structure-size", "5",
        "--mode", "control", ok=False)
    run("--headless", "--width", 8, "--height", 8, "--density", 0,
        "--seed-structure", "ring", "--structure-size", "2", ok=False)
    tracked_csv = root / "tracked.csv"
    tracked_metrics = root / "tracked_metrics.csv"
    plain_metrics = root / "plain_metrics.csv"
    track_base = ["--headless", "--width", "24", "--height", "24", "--density", "0",
                  "--heat", "0", "--mutation", "0", "--boundary", "periodic",
                  "--seed", "1", "--steps", "40", "--every", "1", "--check",
                  "--structural-chem", "--no-transport", "--no-diffusion",
                  "--no-reactions", "--no-bonds", "--seed-structure", "chain",
                  "--structure-size", "7", "--supply-targeted", "--supply-mode",
                  "finite", "--reservoir", "60", "--supply-xfer", "16",
                  "--supply-zone", "center", "--sink-zone", "none"]
    run(*track_base, "--csv", tracked_metrics, "--track-csv", tracked_csv)
    run(*track_base, "--csv", plain_metrics)
    with tracked_csv.open(newline="") as f:
        treader = csv.DictReader(f)
        assert {"tick", "track_id", "active", "size", "bonds", "cycles", "a", "b",
                "c", "d", "charge", "heat", "internal", "energy", "splits",
                "merges", "moves", "family_active", "primary_active",
                "root_active", "family_size", "last_active_tick",
                "bond_energy", "family_bonds", "family_a", "family_b",
                "family_c", "family_d", "family_charge", "family_heat",
                "family_internal", "family_energy",
                "family_bond_energy"} <= set(treader.fieldnames)
        trows = list(treader)
    assert len(trows) >= 3 and all("None" not in r for r in trows)
    assert int(trows[0]["track_id"]) == 1 and int(trows[0]["active"]) == 1
    assert int(trows[0]["size"]) == 7 and int(trows[0]["bonds"]) == 6
    assert any(int(r["active"]) for r in trows)
    for r in trows:
        if int(r["active"]):
            assert int(r["energy"]) == (int(r["internal"]) + int(r["heat"]) +
                                        int(r["charge"]) + int(r["bond_energy"]))
        assert int(r["family_energy"]) == (
            int(r["family_internal"]) + int(r["family_heat"]) +
            int(r["family_charge"]) + int(r["family_bond_energy"]))
        assert (int(r["family_a"]) + int(r["family_b"]) +
                int(r["family_c"]) + int(r["family_d"]) <=
                int(r["family_size"]))
    with tracked_metrics.open(newline="") as f:
        tracked_hash = list(csv.DictReader(f))[-1]["hash"]
    with plain_metrics.open(newline="") as f:
        plain_hash = list(csv.DictReader(f))[-1]["hash"]
    assert tracked_hash == plain_hash
    # Sembrar una estructura es un objetivo válido para el seguimiento
    # (se elige el primer sitio enlazado).
    run("--headless", "--width", "24", "--height", "24", "--density", "0",
        "--seed-structure", "chain", "--structure-size", "7", "--steps", "2",
        "--track-csv", root / "seeded_track.csv")
    # Sin objetivo no se puede iniciar el seguimiento.
    run("--headless", "--width", "24", "--height", "24", "--density", "0",
        "--track-csv", root / "bad_track.csv", ok=False)
    # Un sitio vacío o sin enlaces no es una agrupación.
    run("--headless", "--width", "24", "--height", "24", "--density", "0",
        "--track-site", "2,2", "--track-csv", root / "bad_track.csv", ok=False)
    # Coordenadas fuera del mundo también se rechazan.
    run("--headless", "--width", "24", "--height", "24", "--density", "0",
        "--track-site", "99,2", "--track-csv", root / "bad_track.csv", ok=False)
    # --track-site exige --track-csv y --track-csv exige --headless.
    run("--headless", "--width", "24", "--height", "24", "--density", "0",
        "--track-site", "2,2", ok=False)
    run("--headless", "--width", "24", "--height", "24", "--density", "0",
        "--seed-structure", "chain", "--structure-size", "7",
        "--track-site", "2,2", "--track-csv", root / "bad_track.csv", ok=False)
    run("--headless", "--supply-zone", "bogus", ok=False)
    run("--headless", "--sink-zone", "bogus", ok=False)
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
