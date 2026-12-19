#!/usr/bin/env python3
"""Experimentos reproducibles del universo continuo (fase 25).

Separa EXPLICITAMENTE:
- sembrado: cadena disenada + monomeros laterales junto a puertos libres.
  Crecimiento pasivo DISENADO sobre plantilla; NO es replicacion emergente.
- disperso: todo comienza disperso, sin estructuras.

Mide: conservacion de masa, deriva energetica NO corregida, enlaces formados/
rotos, reacciones, clusters (persistencia/diversidad estructural simple),
estabilidad ante dt. No declara vida, replicacion ni evolucion.
"""
import csv, os, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BIN = os.path.join(ROOT, "build-linux", "cont-sim")
OUT = os.path.join(ROOT, "experiments", "results", "cont_phase25.csv")

def run_case(args):
    o = subprocess.check_output([BIN] + args, text=True)
    d = {}
    for tok in o.strip().split():
        if "=" in tok:
            k, v = tok.split("=", 1)
            d[k] = v
    return d

def main():
    rows = []
    cases = []
    # disperso: 3 semillas x (base, sin enlaces, sin reacciones)
    for seed in (1, 7, 42):
        cases.append((f"dispersed_s{seed}", ["--scenario", "dispersed", "--particles", "300",
                                             "--steps", "600", "--seed", str(seed), "--check"]))
        cases.append((f"dispersed_noreact_s{seed}", ["--scenario", "dispersed", "--particles", "300",
                                                    "--steps", "600", "--seed", str(seed), "--check",
                                                    "--no-reactions"]))
        cases.append((f"dispersed_nobonds_s{seed}", ["--scenario", "dispersed", "--particles", "300",
                                                    "--steps", "600", "--seed", str(seed), "--check",
                                                    "--no-bonds", "--no-reactions"]))
    # sembrado/templado disenado (control separado del disperso; NO replicacion)
    for seed in (1, 7, 42):
        cases.append((f"seeded_s{seed}", ["--scenario", "seeded", "--steps", "3000",
                                          "--seed", str(seed), "--check"]))
        cases.append((f"seeded_noreact_s{seed}", ["--scenario", "seeded", "--steps", "3000",
                                                  "--seed", str(seed), "--check", "--no-reactions"]))
    # persistencia larga dispersa (crecimiento de clusters sin templado)
    cases.append(("dispersed_long_s7", ["--scenario", "dispersed", "--particles", "300",
                                        "--steps", "12000", "--seed", "7", "--check"]))
    # estabilidad dt: mismo escenario, dt y dt/2 (doble de pasos para igual tiempo fisico)
    cases.append(("dt_base_s7", ["--scenario", "dispersed", "--particles", "200", "--steps", "400",
                                 "--seed", "7", "--check", "--dt", "0.016"]))
    cases.append(("dt_half_s7", ["--scenario", "dispersed", "--particles", "200", "--steps", "800",
                                 "--seed", "7", "--check", "--dt", "0.008"]))
    fields = ["case", "particles_final", "bonds_final", "clusters", "largest_cluster",
              "reactions", "bonds_formed", "bonds_broken", "mass_milli", "mass0",
              "mass_conserved", "drift", "drift_per_particle", "kinetic",
              "potential", "internal", "thermal", "brownian_work", "damping_heat"]
    for name, args in cases:
        d = run_case(args)
        mass_ok = 1 if d.get("mass_milli") == d.get("mass0") else 0
        rows.append({
            "case": name,
            "particles_final": d.get("particles", ""),
            "bonds_final": d.get("bonds", ""),
            "clusters": d.get("clusters", ""),
            "largest_cluster": d.get("largest", ""),
            "reactions": d.get("reactions", ""),
            "bonds_formed": d.get("formed", ""),
            "bonds_broken": d.get("broken", ""),
            "mass_milli": d.get("mass_milli", ""),
            "mass0": d.get("mass0", ""),
            "mass_conserved": mass_ok,
            "drift": d.get("drift", ""),
            "drift_per_particle": d.get("drift_per_particle", ""),
            "kinetic": d.get("kinetic", ""),
            "potential": d.get("potential", ""),
            "internal": d.get("internal", ""),
            "thermal": d.get("thermal", ""),
            "brownian_work": d.get("brownian", ""),
            "damping_heat": d.get("damping", ""),
        })
        print(f"{name:26s} mass_ok={mass_ok} bonds={d.get('bonds')} rxn={d.get('reactions')} "
              f"largest={d.get('largest')} drift/p={d.get('drift_per_particle')}")
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=fields, lineterminator="\n")
        w.writeheader(); w.writerows(rows)
    print(f"OK -> {OUT} ({len(rows)} filas)")

if __name__ == "__main__":
    sys.exit(main())
