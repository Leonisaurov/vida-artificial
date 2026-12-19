# Informe consolidado — Fases 1 a 24 (`vida-artificial`)

Fecha de cierre: 19 de diciembre de 2026.  
Base de partida: `d782f44` (cierre de la fase 23).  
Alcance de la fase 24: auditoría científica de PCWorld sin alterar sus reglas, interfaz visual ligera para PCWorld (`pc-ui`), lanzador gráfico unificado (`lab-ui`), benchmarks comparables entre los tres motores, validación integral y cierre documental. No se añade un cuarto motor ni se abre una nueva secuencia de mecanismos experimentales.

> **Declaración científica explícita:** ningún universo del laboratorio demuestra vida espontánea, metabolismo autónomo, herencia biológica ni evolución. Los controles programados (`R`, fixtures de anillo/plantilla/ciclo, escenarios guiados) están separados de los mundos dispersos y los resultados negativos se publican sin maquillarse.

---

## 1. Arquitectura actual del laboratorio

El proyecto se consolida en **tres motores C17 independientes**, deterministas, de un solo hilo y con contabilidad energética entera exacta, sin mezclar sus estados ni sus formatos de guardado:

| Universo | Binarios | Estado / guardado | Propósito principal |
|---|---|---|---|
| **LifeWorld** (fases 1–17) | `life-sim` (CLI + SDL3) | `world.life` v1–v5 | Referencia estable: materia A/B/C/D, replicante `R` programado, enlaces, química extendida, carga útil, compartimentos térmicos, entorno espacial, propiedades de enlace y seguimiento observacional de familia/raíz. |
| **AltWorld** (fases 18–22) | `alt-sim`, `alt-ui`, `alt-search` | `ALT18` v1–v4 | Universo fisicoquímico direccional: `AltSite` de 8 bytes, energía de enlace como potencial, brazos/afinidades selectivas y ramificadas, estado químico elevado, observador temporal y trazabilidad elemental exacta. |
| **PCWorld** (fases 23–24) | `pc-sim`, `pc-ui` | `PC23` | Protocélulas abstractas: componentes X/Y (membrana), Z/W (par redox disipativo), P/Q (plantilla/complemento), auditoría de flujo/topología de solo lectura y visualización ligera SDL3. |
| **Lanzador común** (fase 24) | `lab-ui` | — | Entrada gráfica unificada para elegir universo y modo (`1. Aprendizaje guiado` frente a `2. Universo experimental`), mostrando física, fenómenos y límites antes de abrir cada binario. |

Todos los formatos y trayectorias anteriores (v1–v5, `ALT18` v1–v4, `PC23` y los 9 hashes de referencia de LifeWorld) se conservan intactos.

---

## 2. Fenómenos demostrados en controles frente a resultados negativos

### Demostrado (mecanismos locales y controles diseñados)

- **Conservación exacta e invariantes:** balance energético entero, masa/composición por tipo, valencia, compatibilidad de enlaces y no conversión de calor disperso en carga útil verificados en los tres motores (`audit_ok=1` en las baterías ejecutadas).
- **LifeWorld:** transporte, difusión entera, reacciones A+B↔C, formación de D trivalente y carga útil (`--extended`), retención térmica en el fixture `frontera` (`--compartments`), suministro/sumidero espacial contabilizado (`--spatial-energy`), química estructural (`--structural-chem`), contabilidad exacta de enlaces incidentes (`--bond-accounting`) y copia heredable programada únicamente en el control `copia`.
- **AltWorld:** separación entre energía de enlace potencial (`B`/`D`) y coste tipo motor (`A`/`C`), captación A/B/C con energía externa equivalente, selectividad direccional (`1↔3` peso 3, `2↔2` peso 1), ramificación de valencia 4, censo realizable (12 selectivas frente a 23 745 ramificadas en 5 sitios) y trazabilidad elemental exacta sin alterar el hash.
- **PCWorld (fixtures):** atenuación térmica local en aristas enlazadas X–Y, ciclo disipativo Z↔W contabilizado y copia local Q–Q con gasto de carga cuando concurren plantilla P–Q y condiciones de energía.

### Resultados negativos y hallazgos de la auditoría de fase 24

- **Sin emergencia ni evolución:** en mundos dispersos no aparecen organismos vivos, metabolismo autónomo, herencia sostenida ni reproducción diferencial. En LifeWorld el encogimiento de estructuras sembradas refleja fragmentación/pérdida de raíz mientras las métricas globales pueden seguir creciendo. En AltWorld el barrido acotado (`alt-search`) no muestra ventaja funcional robusta de estructuras ramificadas sobre cadenas ni ensamblaje dirigido del objetivo (0/14 en `assemble`).
- **Tres correcciones científicas en PCWorld** (evidencia en `experiments/pc_phase24_audit.py` → `experiments/results/pc_phase24_audit.csv`, 45 corridas, 45/45 `audit_ok=1`, pruebas en `tests/test_pc.c`):
  1. **Flujo tangencial frente a transversal (`membrane_pair`):** la atenuación térmica comprobaba solo enlaces X–Y entre los propios sitios que intercambian calor/carga (**a lo largo** de la pared), no el cruce transversal. En `ring_selective` frente a `ring_no_flux` (medianas de 5 semillas): `heat_blocked_along` 581 vs 0, `heat_across_wall_in/out` 2/12 vs 2/11 y `heat_blocked_across=0`.
  2. **Q–Q ordinario sin plantilla (`pc_try_bond`):** `pc_try_bond` sí forma enlaces ordinarios Q–Q (`2↔2`, peso 1) sin P cuando `template_bonds` está activo. En `qq_only_no_p`: `qq_bond_ordinary=48`, `qq_bond_template_copy=0`. Con `--no-template` (`qq_only_notpl_flag`) ambos caen a `0`. En `pq_dispersed_nocopy` vs `pq_dispersed_copy`: `qq_bond_ordinary` 11 vs 13 y `qq_bond_template_copy` 0 vs 1. En `fixture_tpl_copy_on` vs `fixture_tpl_copy_off`: ambos con `qq_bond_ordinary=3`, `pq_bond_ordinary=4`, mediana `qq_bond_template_copy=0` (éxito `1` solo en semillas 1 y 5).
  3. **Ciclo geométrico frente a región cerrada (`closed_membranes`):** un ciclo sólido 2×2 se contaba como membrana cerrada aunque no encierre ninguna celda interior. En `xy_high_density`: mediana `cycle_membranes=1`, `enclosing_membranes=0`.

Las reglas de PCWorld **no** se modificaron para forzar positivos; las métricas nuevas (`PcRegionSummary`, `PcFluxAudit`, `--audit-out FILE`) son de solo lectura y no afectan a `pc_step`, al RNG ni a `pc_hash`.

---

## 3. Interfaz gráfica y comprensibilidad (fase 24)

- **`lab-ui` (`src/graphics/lab_ui.c`):** selector unificado para LifeWorld, AltWorld y PCWorld con dos pestañas explícitas (`1. Aprendizaje guiado` y `2. Universo experimental`), resumen de física, fenómenos observables y límites en cada tarjeta con ajuste de línea (`TTF_RenderText_Blended_Wrapped`), además de `--print-cmd` para inspección y pruebas automatizadas.
- **`pc-ui` (`src/graphics/pc_ui.c`):** visualización SDL3 ligera de PCWorld con formas/colores/letras para X/Y/Z/W/P/Q, enlaces y afinidades dibujados bajo los glifos para mantener legibles las letras, 5 vistas (`Materia`, `Calor`, `Carga`, `Energia`, `Regiones`), overlay de clasificación de regiones en vivo, inspector de sitio, controles de pausa/paso/velocidad/zoom/pan/reinicio, guardado/carga `PC23` (`S`/`L`), panel opcional de detalles avanzados (`D`) y ayuda/leyenda (`H`/`F1`).

Capturas verificadas visualmente en Xvfb aislado:

- ![Selector unificado del laboratorio](capturas/11-lab-ui-selector.png "width=640")
- ![PCWorld SDL3 en vista Regiones](capturas/12-pc-ui-regiones.png "width=640")

---

## 4. Benchmarks comparables (fase 24)

Fuente reproducible: `python3 benchmarks/lab_compare.py` → `benchmarks/results/lab_compare_phase24.csv` (30 filas). Resumen para **128×128** (40 pasos, densidad 250‰, semilla 7):

| Motor | Categoría | ms total | µs/paso | Memoria |
|---|---|---:|---:|---:|
| **PCWorld** | `physics_no_audit` | 24,81 | 620,2 | 671 808 B |
| **PCWorld** | `with_audit` | 31,58 | 789,6 (+27 %) | 671 808 B |
| **PCWorld** | `with_flux_audit` (`--audit-out`) | 57,37 | 1434,2 (+131 %) | 671 808 B |
| **AltWorld** | `physics_no_audit` | 34,67 | 866,8 | 656 376 B |
| **AltWorld** | `with_audit` | 45,36 | 1134,0 (+31 %) | 656 376 B |
| **AltWorld** | `with_trace` | 46,45 | 1161,2 (+2,4 % sobre `with_audit`) | 656 376 B |
| **AltWorld** | `with_observe` | 94,43 | 2360,7 (+108 % sobre `with_audit`) | 656 376 B |
| **LifeWorld** | `physics_base` | 39,27 | 981,8 | 262 144 B |
| **LifeWorld** | `physics_extended` | 42,46 | 1061,4 (+8 %) | 262 144 B |

Renderizado de 12 fotogramas en `SDL_VIDEODRIVER=dummy`, `SDL_RENDER_DRIVER=software` (incluye temporización de bucle/espera):

- `AltWorld` (48×48): 71,29 ms (`5940,7 µs/frame`)
- `LifeWorld` (64×64): 222,06 ms (`18505,3 µs/frame`)
- `PCWorld` (28×28): 403,30 ms (`33608,0 µs/frame`)

La auditoría de flujo de PCWorld es estrictamente opcional (`--audit-out`), por lo que el coste habitual de `pc_step` no sufre sobrecarga. No se justifican optimizaciones invasivas adicionales (SIMD, paralelismo o GPU) para esta etapa.

---

## 5. Validación integral

Ejecutada sobre el árbol de fase 24 en Linux (Arch Linux, GCC 16.2.1, SDL3/SDL3_ttf, Xvfb y Weston headless aislados sin tocar la sesión de escritorio):

- `cmake --build build-linux && ctest --test-dir build-linux --output-on-failure`: **18/18 superadas** (`life-tests`, `alt-tests`, `pc-tests`, `view-tests`, `camera-tests`, `cli-integration`, `prototype17-check`, `alt-cli`, `pc-cli`, `alt-search`, `accessibility`, `alt-ui-x11`, `pc-ui-x11`, `lab-ui-x11`, `x11-ui`, `wayland-smoke` y el resto de pruebas registradas).
- Compilación estricta con `-Werror` + ASan/UBSan/LSan (`-DLIFE_GRAPHICS=OFF -DLIFE_SANITIZE=ON -DCMAKE_BUILD_TYPE=Debug -DCMAKE_C_FLAGS="-Werror"`, `ASAN_OPTIONS=detect_leaks=1`): **11/11 superadas**, cero advertencias y cero fugas propias.
- Pruebas de regresión de auditoría científica de PCWorld en `tests/test_pc.c`: `test_audit_along_vs_transversal`, `test_audit_ordinary_qq_vs_copy`, `test_audit_cycle_vs_enclosing_membrane` y `test_audit_periodic_seam_and_hash_equiv`.

---

## 6. Guía rápida de uso

```sh
# Compilar todo (requiere SDL3 y SDL3_ttf opcional)
cmake -S . -B build-linux -G Ninja -DCMAKE_BUILD_TYPE=Release -DLIFE_REQUIRE_SDL=ON
cmake --build build-linux

# Lanzador gráfico unificado
./build-linux/lab-ui

# Cada universo directamente
./build-linux/life-sim
./build-linux/alt-ui --mode D --size 48 --seed 3
./build-linux/pc-ui --scenario puente-termico --view 4 --details

# Auditoría reproducible de PCWorld y benchmarks comparables
python3 experiments/pc_phase24_audit.py
python3 benchmarks/lab_compare.py
```

---

## 7. Limitaciones y líneas futuras de investigación

1. **Aislamiento transversal de membrana:** si en el futuro se retoma el estudio de protocélulas, habría que diseñar explícitamente (como nueva hipótesis separada, nunca alterando PCWorld v1) una regla local de barrera transversal distinta del enlace tangencial actual.
2. **Separación de enlaces Q–Q y linaje verificable:** se necesita un mecanismo explícito que impida confundir dimerización ordinaria Q–Q con copia dirigida por plantilla y un observable de linaje multigeneracional antes de evaluar herencia o reproducción diferencial.
3. **Interacción y accesibilidad:** las capturas e interacción automatizada se validaron en Xvfb y Weston headless; HiDPI multipantalla real con varios monitores físicos y lector de pantalla siguen fuera de alcance.
4. **Rendimiento:** el proyecto prioriza determinismo en un hilo y verificabilidad contable; el renderizado software de `pc-ui` es suficiente para inspección didáctica en rejillas pequeñas/medianas.
