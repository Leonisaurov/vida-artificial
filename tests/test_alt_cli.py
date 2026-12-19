#!/usr/bin/env python3
"""CLI checks for alt-sim: determinism, ALT18 save/load, audit, identities."""
import csv
import pathlib
import subprocess
import sys
import tempfile


def main():
    binary = pathlib.Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(prefix="altcli-") as tmp:
        root = pathlib.Path(tmp)
        def run(args, out):
            cmd = [str(binary), *map(str, args), "--csv", str(out)]
            subprocess.run(cmd, check=True, capture_output=True, text=True)
            with out.open(newline="") as f:
                return list(csv.DictReader(f))[0]
        base = ["--mode", "D", "--size", "24", "--steps", "160", "--seed", "5",
                "--density", "400", "--heat", "5", "--budget", "120",
                "--supply-rate", "2", "--supply-period", "3",
                "--sink-rate", "1", "--sink-period", "4", "--check"]
        a = run(base, root / "a.csv")
        b = run(base, root / "b.csv")
        assert a["hash"] == b["hash"], "misma semilla/config no determinista"
        assert a["audit_ok"] == "1"
        # Supply attempt identity.
        assert int(a["supply_attempts"]) == (
            int(a["supplied"]) + int(a["supply_rejected_zone"]) +
            int(a["supply_rejected_ineligible"]) +
            int(a["supply_rejected_bonded"]) + int(a["supply_rejected_full"]) +
            int(a["supply_rejected_active"]) +
            int(a["supply_rejected_empty_reservoir"])), a
        # Save and reload must preserve hash and state exactly.
        save = root / "state.alt18"
        run(base + ["--save", str(save)], root / "c.csv")
        c = run(["--load", str(save), "--steps", "0", "--check"], root / "d.csv")
        assert c["hash"] == a["hash"], "hash distinto tras cargar ALT18"
        assert c["audit_ok"] == "1"
        # Different seeds diverge.
        other = list(base)
        other[other.index("5")] = "6"
        d = run(other, root / "e.csv")
        assert d["hash"] != a["hash"]
        # Legacy save magic is not accepted by alt loader.
        bad = root / "bad.alt18"
        bad.write_bytes(b"LIFE17\r\n" + b"\0" * 64)
        cp = subprocess.run([str(binary), "--load", str(bad)], capture_output=True)
        assert cp.returncode != 0, "alt-sim acepto un archivo ajeno"
        # Phase 21: scenario list has 17 entries and observer is read-only.
        cp = subprocess.run([str(binary), "--list-scenarios"],
                            check=True, capture_output=True, text=True)
        lines = [l for l in cp.stdout.splitlines() if l.strip()]
        assert len(lines) == 17, lines
        args6 = ["--scenario", "6", "--steps", "120", "--seed", "3",
                 "--check", "--observe"]
        o1 = run(args6, root / "o1.csv")
        o2 = run(args6, root / "o2.csv")
        assert o1["audit_ok"] == "1" and o1["hash"] == o2["hash"]
        assert o1["obs_initial"] == "1" and o1["selective"] == "1"
        assert o1["alignment"] == "0" and o1["catalysis"] == "1"
        # Phase 20 flags reach the config and stay deterministic.
        p20 = base + ["--selective", "--alignment", "--catalysis",
                      "--supply-limit", "30", "--observe"]
        r1 = run(p20, root / "p1.csv")
        r2 = run(p20, root / "p2.csv")
        assert r1["hash"] == r2["hash"], "fase 20 no determinista"
        assert r1["audit_ok"] == "1" and r1["selective"] == "1"
        assert r1["alignment"] == "1" and r1["catalysis"] == "1"
        assert r1["supply_limit"] == "30" and r1["obs_updates"] != "0"
        # Supply limit stops external energy at the requested ceiling.
        assert int(r1["supplied"]) + int(r1["excitation_energy"]) <= 30, r1
        assert int(r1["supply_attempts"]) == (
            int(r1["supplied"]) + int(r1["supply_rejected_zone"]) +
            int(r1["supply_rejected_ineligible"]) +
            int(r1["supply_rejected_bonded"]) + int(r1["supply_rejected_full"]) +
            int(r1["supply_rejected_active"]) +
            int(r1["supply_rejected_empty_reservoir"]) +
            int(r1["supply_rejected_limit"])), r1
        # v3 save/load preserves phase 20 flags and counters.
        save3 = root / "state3.alt18"
        run(p20 + ["--save", str(save3)], root / "p3.csv")
        loaded = run(["--load", str(save3), "--steps", "0",
                      "--observe", "--check"], root / "p4.csv")
        assert loaded["hash"] == r1["hash"], "hash distinto tras v3"
        assert loaded["selective"] == "1" and loaded["supply_limit"] == "30"
        assert loaded["audit_ok"] == "1"
        # Phase 21: branched chemistry, recommended preset and observer
        # particle IDs do not alter physics/hash.
        p21 = base + ["--branched", "--observe", "--observe-ids"]
        b1 = run(p21, root / "b1.csv")
        b2 = run(p21, root / "b2.csv")
        base_run = run(base + ["--branched"], root / "b0.csv")
        assert b1["hash"] == b2["hash"], "fase 21 no determinista"
        assert b1["audit_ok"] == "1" and b1["branched"] == "1"
        assert b1["hash"] == base_run["hash"], \
            "observador/IDs no debe alterar el hash de la fisica"
        assert int(b1["obs_pid_assigned"]) > 0
        assert int(b1["obs_sig_comparisons"]) >= 0
        assert int(b1["obs_track_created"]) >= 0
        assert int(b1["obs_history_classes"]) >= 0
        # Branched flag preserved in ALT18 v4.
        save4 = root / "state4.alt18"
        run(p21 + ["--save", str(save4)], root / "b3.csv")
        loaded4 = run(["--load", str(save4), "--steps", "0",
                       "--observe", "--check"], root / "b4.csv")
        assert loaded4["hash"] == b1["hash"] and loaded4["branched"] == "1"
        assert loaded4["audit_ok"] == "1"
        # Recommended preset enables branched chemistry and alignment.
        rec = base + ["--recommended", "--observe"]
        rr = run(rec, root / "r1.csv")
        assert rr["audit_ok"] == "1" and rr["branched"] == "1"
        assert rr["alignment"] == "1" and rr["catalysis"] == "1"
        # New branched scenarios run and audit cleanly.
        for sc in (13, 14, 15, 16):
            sr = run(["--scenario", str(sc), "--steps", "40", "--seed", "2",
                      "--check", "--observe", "--observe-ids"],
                     root / f"s{sc}.csv")
            assert sr["audit_ok"] == "1" and sr["branched"] == "1", sr
            assert sr["hash"] == run(
                ["--scenario", str(sc), "--steps", "40", "--seed", "2",
                 "--check", "--observe", "--observe-ids"],
                root / f"s{sc}b.csv")["hash"]
        # Dynamic no-seed scenario (14) may create structures after start.
        d14 = run(["--scenario", "14", "--steps", "80", "--seed", "4",
                   "--check", "--observe", "--observe-ids"],
                  root / "d14.csv")
        assert d14["obs_initial"] == "0" and d14["audit_ok"] == "1"
        assert int(d14["obs_track_created"]) >= 1
        # Functional star vs chain control: same composition and energy.
        star = run(["--scenario", "15", "--steps", "0", "--seed", "1",
                    "--observe"], root / "star.csv")
        chain = run(["--scenario", "16", "--steps", "0", "--seed", "1",
                     "--observe"], root / "chain.csv")
        assert star["energy_total"] == chain["energy_total"]
        assert star["bonded_sites"] == chain["bonded_sites"]
        assert star["max_degree"] == "4" and chain["max_degree"] == "2"
    print("alt-cli checks passed")


if __name__ == "__main__":
    main()
