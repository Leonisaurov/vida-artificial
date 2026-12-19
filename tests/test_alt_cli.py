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
    print("alt-cli checks passed")


if __name__ == "__main__":
    main()
