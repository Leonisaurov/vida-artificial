#!/usr/bin/env python3
"""Prueba PRE-REGISTRADA de reclutamiento sin precolocacion (continuacion fase 25).

Criterio fijado ANTES de ejecutar el barrido: reclutamiento genuino si
  recruit.largest >= recruit-ctrl.largest + 4  Y  recruit.largest > 16
en al menos 4/6 semillas, con masa conservada, a igual pool/pasos/semilla.
`recruit`: cadena disenada + piscina A/B uniforme en toda la caja.
`recruit-ctrl`: misma cadena y misma semilla; piscina A/B/C/D (especies aleatorias).

Resultado (ver CSV): 0/6 en (pool=200,3000), (200,12000) y (600,12000).
La cadena sembrada aislada (16) ni siquiera se mantiene integra en recruit
(largest 14-18 con fondo denso compitiendo), y el control agrega tanto como
el fondo complementario. Conclusion honesta: los puertos laterales NO reclutan
complementarios desde un fondo comun sin precolocacion en estas condiciones;
el templado de `seeded` era crecimiento disenado, no reclutamiento emergente.
No se anade ningun mecanismo nuevo: el negativo no justifica mas leyes sin
una hipotesis distinta (p. ej. estabilidad de la plantilla antes que recluta).
"""
import csv, os, subprocess, sys
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BIN = os.path.join(ROOT, "build-linux", "cont-sim")
OUT = os.path.join(ROOT, "experiments", "results", "cont_recruit.csv")

def run(sc, seed, steps, pool):
    o = subprocess.check_output([BIN, "--scenario", sc, "--particles", str(pool),
                                 "--steps", str(steps), "--seed", str(seed), "--check"], text=True)
    return dict(t.split("=", 1) for t in o.split() if "=" in t)

def main():
    rows = []
    for pool, steps in [(200, 3000), (200, 12000), (600, 12000)]:
        for seed in (1, 2, 3, 7, 42, 99):
            a = run("recruit", seed, steps, pool); b = run("recruit-ctrl", seed, steps, pool)
            ok = int(a["largest"]) >= int(b["largest"]) + 4 and int(a["largest"]) > 16
            mass_ok = a.get("mass_milli") == a.get("mass0") and b.get("mass_milli") == b.get("mass0")
            rows.append({"pool": pool, "steps": steps, "seed": seed,
                         "recruit_largest": a["largest"], "ctrl_largest": b["largest"],
                         "delta": int(a["largest"]) - int(b["largest"]),
                         "recruit_bonds": a["bonds"], "ctrl_bonds": b["bonds"],
                         "recruit_reactions": a["reactions"], "ctrl_reactions": b["reactions"],
                         "recruit_drift_per_particle": a["drift_per_particle"],
                         "ctrl_drift_per_particle": b["drift_per_particle"],
                         "criterion_met": int(ok), "mass_conserved": int(mass_ok)})
            print(f"pool={pool} steps={steps} seed={seed:3d} recruit={a['largest']:>3s} ctrl={b['largest']:>3s} "
                  f"d={int(a['largest'])-int(b['largest']):+d} criterion={'SI' if ok else 'no'} mass_ok={mass_ok}")
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=list(rows[0].keys()), lineterminator="\n")
        w.writeheader(); w.writerows(rows)
    for pool, steps in [(200, 3000), (200, 12000), (600, 12000)]:
        sel = [r for r in rows if r["pool"] == pool and r["steps"] == steps]
        print(f"pool={pool} steps={steps}: criterion {sum(r['criterion_met'] for r in sel)}/{len(sel)} seeds")
    print(f"OK -> {OUT} ({len(rows)} filas)")

if __name__ == "__main__":
    sys.exit(main())
