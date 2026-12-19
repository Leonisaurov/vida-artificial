# Experimentos

## Condiciones

El lote de referencia usa mundos de 48 × 48, 300 pasos, muestras cada 30 pasos y semillas 1 a 5; se añadió un lote ampliado `reference10` con semillas 1 a 10. El programa registra las condiciones y comandos en `manifest.json`.

| Condición | Cambio respecto al mundo disperso |
|---|---|
| dispersed | Reglas locales predeterminadas |
| no_bonds | Sin formación ni ruptura de enlaces |
| no_reactions | Sin transformaciones A, B y C |
| open | Intercambio térmico de hasta 4 unidades por paso |
| disturbed | Ruptura de hasta 10 enlaces antes del paso desde el tick 150 |
| control | Un R inicial, mutación predeterminada |
| control_no_mutation | Un R inicial, mutación desactivada |
| control_driven | Control, mutación 500 por mil y flujo 16 |
| control_driven_no_mutation | Control con flujo 16 y mutación desactivada |

La perturbación rompe enlaces existentes y conserva energía. Su selección recorre la cuadrícula desde una posición determinada por el tick. El número realmente roto queda en `stderr.txt`. Las trayectorias posteriores pueden divergir por el consumo distinto de números aleatorios.

## Métricas

`metrics.csv` registra balances, grupos, descendencia, mutaciones, muertes, entradas y salidas. Las columnas finales `d_sites`, `charge`, `cycles` y `branched` resumen la química extendida y la estructura del grafo; `structural_copies`, `branch_events`, `charge_events`, `discharge_events`, `relax_events`, `charge_bonds`, `paid_moves` y `paid_move_sites` cuentan eventos aceptados cuando la CLI activa las máscaras de instrumentación correspondientes (`STRUCT`, `EXTENDED`, `BOND`, `COLLECTIVE`) y son 0 si no hay fases activas. `exposure_g` cuenta visitas de progenitores con gen g y `offspring_g` cuenta sus descendientes. La tasa correspondiente se obtiene dividiendo descendencia por exposición cuando esta es positiva.

`tracking.csv` identifica grupos por enlaces. Entre muestras se compara el conjunto de pares sitio-tipo. Una coincidencia con Jaccard ≥ 0,5 puede conservar identidad mediante emparejamiento voraz uno a uno. Se registran candidatos a separación y fusión, edad máxima en muestras y similitud media de coincidencias. Los empates se resuelven de manera determinista.

La firma estructural resume cantidades de sitios por tipo y grado, además de enlaces por pareja de tipos. La fracción de parejas con firma idéntica mide similitud gruesa entre grupos. Dos topologías diferentes pueden compartir firma. El método de seguimiento espacial puede perder estructuras que se desplazan o cambian mucho entre muestras.

`summarize.py` produce rangos y medianas por condición, resultados por corrida, tasas por gen y series de grupos y enlaces para comparar la perturbación con la referencia. Los cambios tras una perturbación son observaciones exploratorias. El lote no establece por sí solo una recuperación funcional.

## Resultados de referencia

En el lote original de cinco semillas, el modo disperso terminó con 344 a 380 grupos enlazados. No hay mecanismo de copia de R en ese modo. La presencia de grupos no demuestra replicación espontánea.

El control con flujo 16 y mutación 500 por mil produjo entre 0 y 14 nacimientos y entre 0 y 5 mutaciones por corrida. Algunas poblaciones se extinguieron. El control con el mismo flujo y sin mutación produjo entre 0 y 37 nacimientos. Las diferencias entre estas pocas trayectorias no permiten concluir una ventaja adaptativa.

Se amplió el lote a diez semillas (`experiments/results/reference10`, 90 corridas con `--check`) y después a veinte (`experiments/results/reference20`, 180 corridas con `--check`, todas balanceadas). En el lote de 20 semillas: el control con flujo 16 y mutación 500 produjo entre 0 y 35 nacimientos (mediana 8,5, 127 mutaciones en total) y se extinguió en 9 de 20 corridas; el mismo control sin mutación produjo entre 0 y 42 nacimientos (mediana 16) y se extinguió en 4 de 20; el control base produjo entre 0 y 33 nacimientos (mediana 13, 7 mutaciones) y el control base sin mutación entre 0 y 36 (mediana 16). Las tasas por gen progenitor siguen siendo muy dispersas (en el lote de 20, mediana 0,0129 para el gen 1 con mutación frente a 0,0108 sin mutación; el gen 3 con mutación mediana 0,0120 en 13 corridas con progenitores). El tamaño de muestra sigue siendo pequeño y no se interpreta como ventaja adaptativa.

Los datos por semilla están en `experiments/results/reference`, `experiments/results/reference10` y `experiments/results/reference20`. Para repetir el lote

```sh
python3 experiments/run.py --binary build-linux/life-sim --output experiments/results/repeated --size 48 --steps 300 --every 30 --seeds 1 2 3 4 5
python3 experiments/summarize.py experiments/results/repeated
```

## Sensibilidad

```sh
python3 experiments/sensitivity.py --output experiments/results/sensitivity-repeat.csv --duration 120 --seeds 1 2 3 4 5
```

La prueba compara lados de 24, 48 y 96 sitios y 1, 2 o 4 subpasos por unidad virtual. Registra enlaces horizontales y verticales al final. El desequilibrio de orientación se calcula como (horizontales − verticales) / total. Los resultados están en `experiments/results/sensitivity.csv`.

En el tamaño 48, las medianas de grupos fueron 360, 350 y 322 para 1, 2 y 4 subpasos. Las medianas del desequilibrio fueron −0,020, −0,033 y −0,013. Las diferencias muestran sensibilidad numérica en estas corridas. Hacen falta más semillas y pruebas con configuraciones rotadas para caracterizar el sesgo.

### Sensibilidad del movimiento colectivo

```sh
python3 experiments/collective_sensitivity.py --binary build-linux/life-sim --output experiments/results/collective_sensitivity.csv --duration 120 --seeds 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20 --sizes 24 48 96 --substeps 1 2 4 --boundaries periodic closed
```

Compara las reglas predeterminadas (`dispersed`) con `--collective` en la rejilla ampliada de 2 condiciones × 2 bordes × 3 tamaños × 3 subpasos × 20 semillas = 720 corridas, todas con `--check` y balance correcto. Resultados en `experiments/results/collective_sensitivity.csv` y su resumen `collective_sensitivity_summary.csv` (columna `boundary`). En el tamaño 48, para 1, 2 y 4 subpasos:

| Borde | Condición | Grupos (mediana) | Enlaces (mediana) | Desequilibrio de orientación (mediana) |
|---|---|---:|---:|---:|
| closed | dispersed | 341,5 / 343,0 / 329,0 | 409,5 / 409,0 / 393,5 | 0,0022 / 0,0000 / 0,0149 |
| closed | collective | 345,5 / 341,0 / 328,0 | 412,0 / 406,0 / 392,0 | 0,0035 / 0,0192 / −0,0260 |
| periodic | dispersed | 351,5 / 347,0 / 339,5 | 416,0 / 412,5 / 396,5 | −0,0111 / −0,0293 / −0,0141 |
| periodic | collective | 351,5 / 340,5 / 337,0 | 421,5 / 408,5 / 403,5 | −0,0166 / 0,0156 / 0,0013 |

Las diferencias siguen siendo pequeñas y no sistemáticas; el movimiento colectivo no muestra un sesgo de orientación grande ni altera la conservación. Sigue siendo una fase experimental y no se interpreta como selección adaptativa.

### Propiedades de enlace: prototipo comparativo

`experiments/prototype_bond_props.py` compara cinco variantes abstractas sobre una rejilla periódica 10×10 con materia, calor, carga y enlaces simétricos (`uniform`, `compatibility`, `weighted`, `stable`, `full`; 5 variantes × 10 semillas × 120 pasos) auditando masa, átomos, energía (`interna + calor + carga + energía de enlace ponderada`), conservación de carga y simetría tras cada operación. Resultados en `experiments/results/prototype_bond_props.csv`: **0 violaciones** en las 50 corridas. Medianas por variante: uniforme 88 formaciones aceptadas, 21 enlaces finales; compatibilidad 77 y 20; pesos 72 y 19 (rechaza ~20 pares incompatibles); estabilidad 72 y 19 con estabilidad media 1,24; completa (con reparto de carga) 72 y 19, 11 intercambios de carga y varianza de carga final 0,75 frente a 1,21 en las demás. La compatibilidad y el peso aportan expresividad sin romper la conservación; el reparto sin pérdida reduce el gradiente de carga dentro de las estructuras conectadas y se incorporó junto con compatibilidad, peso y estabilidad como `LIFE_BOND_PROPS`.

### Crecimiento y estabilidad con propiedades de enlace (métricas corregidas)

```sh
python3 experiments/growth_stability.py --binary build-linux/life-sim \
  --output experiments/results/growth_stability.csv \
  --summary experiments/results/growth_stability_summary.csv \
  --seeds 1 2 3 4 5 --steps 160 --horizons 40 80 160
```

10 condiciones × 5 semillas = 50 corridas base (35 con estructura sembrada) × 3 horizontes progresivos = 150 filas; todas con `--check` y conservación global comprobada, las 35 sembradas con invariantes del tracker y hash idéntico con/sin tracker 35/35. Mundo 24×24 periódico, calor 4, mutación 0, sin transporte/difusión/reacciones libres, con química estructural y enlaces; cadena sembrada de 7 C; densidad 250 (o 0 en controles aislados); cuando hay suministro, el mismo presupuesto configurado (reservorio finito 240, 16 intentos/paso, zona central, sin sumidero). Condiciones emparejadas: positivas (`props_supply_chain`, `props_nosupply_chain`), controles negativos legacy (`legacy_supply_chain`, `legacy_nosupply_chain`), controles aislados sin materia libre (`props_supply_chain_isolated`, `props_nosupply_chain_isolated`, `legacy_supply_chain_isolated`) y controles sin estructura inicial (`props_supply_dispersed`, `props_nosupply_dispersed`, `legacy_supply_dispersed`).

Disciplina de métricas: los campos `track_*` y `outside_world_energy` valen `N/A` cuando no hay identidad seguida (nunca 0 ni atribuidos a una estructura); los contadores `global_*` son del mundo entero y se reportan aparte; enlaces (aristas) y sitios enlazados (sitios) se separan; la energía de la selección, de la familia completa (`family_energy = family_internal + family_heat + family_charge + family_bond_energy`), del mundo y del reservorio son columnas distintas; el crecimiento transitorio (máximo > inicial) se separa del sostenido (tamaño final > inicial en la selección o la familia al horizonte); las condiciones sembradas se etiquetan `designed_seed` y las no sembradas `dispersed_no_seed`.

Medianas al horizonte 160 (5 semillas; recuentos entre paréntesis):

| Condición | Raíz / familia activas | Tamaño sel. final (máx.) | Tamaño familia final (máx.) | Crecimiento sel. transitorio / sostenido | Crecimiento familia transitorio / sostenido | Inc. / lib. / transm. globales | Form. / rupt. props | Intercambios | Enlaces / sitios enlazados globales | Energía mundo / reservorio suministrado |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| `props_supply_chain` | 5/5 · 5/5 | 3 (8) | 7 (9) | 5/5 · 0/5 | 5/5 · 0/5 | 10 / 9 / 19 | 46 / 25 | 68 | 32 / 57 | 1696 / 240 |
| `props_nosupply_chain` | 5/5 · 5/5 | 3 (8) | 7 (8) | 5/5 · 0/5 | 5/5 · 0/5 | 4 / 0 / 26 | 47 / 24 | 0 | 30 / 55 | 1456 / 0 |
| `legacy_supply_chain` | 5/5 · 5/5 | 2 (8) | 5 (8) | 5/5 · 0/5 | 5/5 · 0/5 | 24 / 19 / 41 | 0 / 0 | 0 | 34 / 65 | 1696 / 240 |
| `legacy_nosupply_chain` | 3/5 · 3/5 | 2 (7) | 3 (7) | 4/5 · 0/5 | 4/5 · 0/5 | 8 / 0 / 43 | 0 / 0 | 0 | 30 / 56 | 1456 / 0 |
| `props_supply_chain_isolated` | 5/5 · 5/5 | 3 (7) | 4 (7) | 0/5 · 0/5 | 0/5 · 0/5 | 6 / 8 / 0 | 1 / 5 | 42 | 3 / 5 | 1342 / 210 |
| `props_nosupply_chain_isolated` | 5/5 · 5/5 | 4 (7) | 5 (7) | 0/5 · 0/5 | 0/5 · 0/5 | 0 / 0 / 0 | 2 / 5 | 0 | 3 / 5 | 1132 / 0 |
| `legacy_supply_chain_isolated` | 5/5 · 5/5 | 2 (7) | 3 (7) | 0/5 · 0/5 | 0/5 · 0/5 | 9 / 13 / 4 | 0 / 0 | 0 | 3 / 6 | 1325 / 192 |
| `props_supply_dispersed` | `N/A` (sin semilla) | `N/A` | `N/A` | `N/A` | `N/A` | 5 / 2 / 16 | 50 / 17 | 28 | 29 / 53 | 1691 / 240 |
| `props_nosupply_dispersed` | `N/A` | `N/A` | `N/A` | `N/A` | `N/A` | 4 / 0 / 15 | 42 / 17 | 0 | 25 / 46 | 1451 / 0 |
| `legacy_supply_dispersed` | `N/A` | `N/A` | `N/A` | `N/A` | `N/A` | 12 / 9 / 38 | 0 / 0 | 0 | 29 / 56 | 1691 / 240 |

Resultados y límites: con propiedades la raíz y la familia sobreviven 5/5 a los tres horizontes, con o sin suministro; legacy sin suministro pierde la raíz en 2/5 y extingue la familia en 2/5 al horizonte 160. Sin embargo, **ninguna** condición muestra crecimiento sostenido (0/5 en selección y familia en todos los grupos; el máximo transitorio es 8–9 en selección/familia con materia libre y 7 en aislados). La familia conserva 3–7 sitios mientras la selección/raíz baja a 2–4: mirar solo la raíz confunde fragmentación con extinción, y mirar solo totales globales atribuye al experimento eventos de todo el mundo. Con materia libre, las propiedades muestran formaciones/rupturas ponderadas e intercambios de carga (68 con suministro) que no existen en legacy; los controles sin estructura inicial también forman enlaces y muestran recambio, de modo que parte del cambio global no requiere semilla. Los controles aislados retienen 4–5 sitios de familia sin crecimiento (0/5) y el suministro dirigido entrega 210–240 unidades según condición, con el mismo presupuesto configurado. Las cifras son exploratorias (5 semillas, un tamaño, tres horizontes anidados) y no demuestran mantenimiento autónomo, crecimiento sostenido, adaptación ni vida.

### Auditoría del “encogimiento” de estructuras sembradas

```sh
python3 experiments/audit_shrinkage.py --binary build-linux/life-sim \
  --output experiments/results/audit_shrinkage.csv \
  --summary experiments/results/audit_shrinkage_summary.csv --seeds 1 2 3 4 5 --steps 160
```

20 condiciones × 5 semillas = 100 corridas con `--check`, tracker y hash idéntico con/sin tracker 100/100. Mundo 24×24 periódico, calor 4, sin transporte/difusión/reacciones libres, cadena sembrada de 7 C; condiciones congeladas (sin enlaces), química sola (sin enlaces), enlaces solos legacy/props, y química completa legacy / props (control duro) / props+contabilidad exacta (`--bond-accounting`), con/sin materia libre (densidad 0/250) y con/sin suministro dirigido finito (240 unidades en el centro). Definiciones corregidas: **raíz** es solo la identidad original (id 1; 0 si se pierde); **selección** es el componente que sigue el tracker, que puede ser un descendiente; **descendientes** son los miembros activos de la familia distintos de la raíz; **familia** es raíz activa + descendientes. Resultados y medianas finales (5 semillas; resumen en `experiments/results/audit_shrinkage_summary.csv`):

| Condición | Tamaño raíz final (selección si difiere) | Tamaño familia final | Raíz activa | Inc. / lib. / transm. globales | Enlaces / sitios enlazados globales |
|---|---:|---:|---:|---:|---:|
| `frozen_seed` / `frozen_seed_with_matter` | 7 | 7 | 5/5 | 0 / 0 / 0 | 6 / 7 |
| `chem_only_no_matter` | 7 | 7 | 5/5 | 0 / 0 / 0 | 6 / 7 |
| `chem_only_matter_nosupply` | 7 | 7 | 5/5 | 0 / 0 / 6 | 6 / 7 |
| `chem_only_matter_finite_supply` | 7 | 7 | 5/5 | 4 / 4 / 6 | 6 / 7 |
| `chem_props_only_no_matter` | 7 | 7 | 5/5 | 0 / 0 / 0 | 6 / 7 |
| `chem_props_only_matter_finite_supply` | 7 | 7 | 5/5 | 5 / 5 / 6 | 6 / 7 |
| `bonds_props_only_no_matter` | 3 | 5 | 5/5 | 0 / 0 / 0 | 3 / 5 |
| `bonds_props_only_matter` | 2 (sel. 3) | 5 | 4/5 | 0 / 0 / 0 | 32 / 55 |
| `bonds_legacy_only_matter` | 3 | 7 | 4/5 | 0 / 0 / 0 | 34 / 65 |
| `full_props_no_matter_supply` / `full_props_no_matter_nosupply` | 3 / 4 | 4 / 5 | 5/5 | 6 / 8 / 0 · 0 / 0 / 0 | 3 / 5 |
| `full_props_matter_nosupply` | 3 | 7 | 5/5 | 4 / 0 / 26 | 30 / 55 |
| `full_props_matter_finite_supply` | 3 | 7 | 5/5 | 10 / 9 / 19 | 32 / 57 |
| `full_accounted_no_matter_supply` | 3 | 4 | 5/5 | 6 / 8 / 1 | 3 / 5 |
| `full_accounted_no_matter_nosupply` | 4 | 5 | 5/5 | 0 / 0 / 0 | 3 / 5 |
| `full_accounted_matter_nosupply` | 3 | 6 | 5/5 | 6 / 0 / 33 | 29 / 52 |
| `full_accounted_matter_finite_supply` | 2 (sel. 4) | 6 | 4/5 | 15 / 15 / 30 | 31 / 55 |
| `full_legacy_matter_nosupply` | 2 | 3 | 3/5 | 8 / 0 / 43 | 30 / 56 |
| `full_legacy_matter_finite_supply` | 2 | 5 | 5/5 | 24 / 19 / 41 | 34 / 65 |

Corrección de atribución registrada: antes el resumen usaba la fila seleccionada como si fuera la raíz. Ahora `final_root_*` sale de `root_*` y valen 0 si `root_active=0`; `final_selected_*` y `final_descendants_*` se reportan por separado y `selection_is_descendant` marca cuando la selección ya no es la identidad original. Los tres casos afectados quedan explícitos: `bonds_props_only_matter` semilla 2 pierde la raíz en el tick 148 (raíz final 0 sitios; selección descendiente #3 con 5 sitios; familia 5); `bonds_legacy_only_matter` semilla 4 pierde la raíz en el tick 72 (raíz 0; selección descendiente #2 con 3; dos descendientes con 5 en total; familia 5); `full_accounted_matter_finite_supply` semilla 3 pierde la raíz en el tick 51 (raíz 0; selección descendiente #3 con 4; familia 4). En los 100 casos se cumple la identidad raíz + descendientes = familia.

Lectura honesta: sin enlaces (congelada o química sola) el tamaño de la raíz y de la familia permanece en 7 aunque cambie la composición/masa de la familia; con dinámica de enlaces la **identidad original** puede perderse por fragmentación (raíz activa 3/5–5/5 según condición, mediana de raíz final 2–4 cuando se pierde en algunas semillas) mientras la familia suele conservar 5–7 sitios y el mundo global mantiene 30–65 sitios enlazados. No es extinción ni “encogimiento” de toda la estructura, y los eventos globales (incorporación/liberación/transmutación) ocurren también fuera de la familia. La contabilidad exacta restaura intercambios (33/30 frente a 26/19 con control duro) y conserva la energía sin cambiar el cuadro de fragmentación. Los controles aislados con suministro (`full_props_no_matter_supply`, `full_accounted_no_matter_supply`) muestran recambio y cierta fragmentación con solo 5 sitios enlazados globales; los controles sin materia libre no tienen química global si no hay suministro. Resultado negativo registrado: ninguna variante produce crecimiento sostenido ni evita la pérdida de la identidad original al fragmentarse.

### Química estructural dependiente del contexto: prototipo comparativo

`experiments/prototype_context_chem.py` compara cinco variantes sobre una rejilla periódica 10×10 con densidad 400, calor, carga, cadena sembrada y enlaces dependientes de componentes (5 variantes × 10 semillas, 800 pasos; 50 corridas): `uniform` (química estructural legacy), `props_hard_share` (control duro de energía de enlace + reparto de carga actual), `accounted_share` (contabiliza exactamente la diferencia de energía de enlace incidente en calor local), `catalyzed_accounted_share` (añade puerta catalítica por tipo vecino) y `accounted_weighted_share` (umbral de reparto = peso del enlace). Cada operación aceptada audita energía total, valencia, compatibilidad y simetría. Resultados en `experiments/results/prototype_context_chem.csv`: **0 violaciones** en las 50 corridas (conservación, valencia e incompatibilidad). Medianas por variante: uniforme 2,0 inc. / 1,5 lib. / 58,5 transm.; control duro 4,5 / 3,5 / 9,5 con 44 rechazos por puerta energética; contabilidad exacta 4,5 / 3,5 / 57,5 con 0 rechazos por esa puerta; catalítica 2,0 / 1,5 / 0 con 117,5 rechazos por catálisis; ponderada 6,5 / 6,0 / 57,0 con 444 intercambios. La contabilidad exacta conserva energía y restaura la actividad sin crear energía; la puerta catalítica sobre-restringe y el reparto ponderado añade eventos sin mejorar la varianza, por lo que se implementó solo la contabilidad exacta como fase opcional 15 (`--bond-accounting`), conservando el control duro de `--bond-props` como referencia.

### Perfilado del rastreador

`benchmarks/tracker_profile.py --binary build-linux/life-sim --output experiments/results/tracker_profile.csv --repeats 3` compara tiempo con y sin `--track-csv` y registra `tracker_seconds` por `--profile` (hash idéntico en los 6 casos). Resultados en `experiments/results/tracker_profile.csv`: anillo de 24 sitios en 64×64 ~2–3 ms totales, 11,6–14,7 µs/paso; anillo de 120 sitios en 256×256 ~19 ms totales, 182–194 µs/paso; mundo denso 256×256 con 100 pasos ~240 ms de tracker (2,4 ms/paso; mundo 0,53 → 0,72 s); 512×512 denso con 50 pasos ~306 ms de tracker (6,1 ms/paso; mundo 0,99 → 1,11 s). El coste crece con el número de sitios/componentes del mundo (recorrido por paso) y la búsqueda de firmas solo se activa para componentes sin solapamiento; el índice hash y la contabilidad lineal de solapamiento evitan comparaciones cuadráticas entre componentes. Son mediciones de una máquina compartida, orientativas.

## Rendimiento

Los benchmarks usan mundos de 64, 256 y 512 sitios por lado, densidades iniciales de 100, 450 y 900 por mil, tres repeticiones y 100 pasos. Las filas contienen la mediana del tiempo y de los tiempos CPU por fase. El pico RSS se obtiene de VmHWM en Linux. El campo de `wait4` puede incluir la memoria heredada del proceso lanzador. `heap_world_bytes` contabiliza los arrays del motor y excluye la sobrecarga del asignador.

Las dos tablas de `benchmarks/results` comparan el generador con y sin la ruta rápida. Los nueve hashes coinciden. Para reproducir la variante anterior en un directorio nuevo

```sh
mkdir -p /tmp/life-baseline
python3 benchmarks/build_baseline.py --output /tmp/life-baseline/life-sim
python3 benchmarks/run.py --binary /tmp/life-baseline/life-sim --output /tmp/life-baseline/before.csv
```

Los tiempos dependen de la máquina, del compilador y de la carga. En las pruebas cortas hay variación apreciable. Los perfiles incluyen el coste de medir las fases.

## Emergencia estructural y movimiento colectivo (fase 7)

`experiments/emergence.py` mantiene separados el control programado y los mundos dispersos. En una corrida piloto de 32×32 con los criterios iniciales se observó que emparejar solo la firma estructural contaba dimeros y trimeros formados de forma independiente como si fueran copias; por eso se separó la **recurrencia de firma** (descriptiva) del criterio conservador de **replicación estructural**, definido antes de interpretar el lote de referencia. Los criterios completos también figuran en la cabecera del script y en `manifest.json`:

- **Persistencia independiente de posición:** un grupo de sitios enlazados en la muestra `t` es persistente si existe un grupo con la misma firma estructural (conteos de tipo/grado de sitio y de parejas de tipos enlazadas) en `t-1`, sin exigir solapamiento espacial.
- **Mantenimiento:** grupo persistente de tamaño ≥ 2 que conserva la firma.
- **Recurrencia de firma (descriptiva, no replicación):** grupo nuevo sin solapamiento con una firma ya vista; dimeros y trimeros pueden formarse de forma independiente.
- **Candidato de replicación estructural (conservador):** grupo nuevo no emparejado de tamaño ≥ 4 con la firma del único grupo que la tenía en `t-1`, cuya firma estuvo presente ≥ 3 muestras consecutivas y cuyo grupo progenitor sigue presente; solapamiento Jaccard < 0,2 con todos los grupos previos de esa firma; el número de grupos con esa firma aumenta; sin R ni control de copia.
- **Confirmación estructural:** el candidato conserva su firma en la muestra siguiente.
- El control con copia programada (`control_driven`) se reporta aparte y se excluye del conteo espontáneo.

También se añadieron métricas de **recambio de componentes** (`type_changes_mean`: sitios cuyo tipo cambió entre muestras consecutivas; `bond_changes_mean`: sitios cuya máscara de enlaces cambió) y de **recuperación funcional exploratoria** (`recovery_groups_ratio`, `recovery_bonds_ratio`: grupos y enlaces finales de la condición perturbada divididos entre la línea base colectiva sin perturbar con la misma semilla). El control programado no calcula ni escribe candidatos de replicación en `summary.json`, de modo que coincide con `summary.csv` y `aggregate.json`.

Comando ejecutado (48×48, 300 pasos, muestras cada 30, 10 semillas, `--check` en todas las corridas; 40 corridas con código 0):

```sh
python3 experiments/emergence.py --binary build-linux/life-sim --output experiments/results/emergence10 --size 48 --steps 300 --every 30 --seeds 1 2 3 4 5 6 7 8 9 10
```

Resultados del lote ampliado (`experiments/results/emergence10/aggregate.json`, `summary.csv`, `manifest.json`); el lote previo de 5 semillas sigue en `experiments/results/emergence`:

| Condición | Grupos finales (mediana) | Persistentes por muestra (mediana) | Racha máx. de firma | Recurrencia de firma (total 10 semillas) | Candidatos conservadores | Candidatos con ≥ 6 sitios | Nacimientos R | Recambio de tipo (mediana) | Recambio de enlaces (mediana) |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| dispersed | 360 | 261,5 | 10 | 707 | 18 | 0 | 0 | 865,0 | 351,3 |
| dispersed_collective | 366,5 | 266,8 | 10 | 1152 | 35 | 0 | 0 | 1388,6 | 1010,0 |
| dispersed_collective_disturbed | 366,5 | 264,6 | 10 | 1215 | 30 | 0 | 0 | 1388,8 | 1001,9 |
| control_driven (programado) | 356 | 261,7 | 10 | 0 | 0 (excluido) | 0 | 45 | 860,5 | 355,0 |

La recuperación funcional exploratoria tras la perturbación dio medianas de ratio 1,015 en grupos y 1,001 en enlaces (n=10): el número de grupos y enlaces volvió a un nivel cercano al de la línea base, pero esto no mide una función ni demuestra recuperación adaptativa.

Interpretación honesta: la mayoría de los grupos enlazados son pares y cadenas cortas; la persistencia por firma es alta porque muchas firmas pequeñas se repiten. Los 18–35 candidatos conservadores observados en mundos dispersos tienen todos 4–5 sitios y 3–4 enlaces (árboles pequeños), sin ningún caso con ≥ 6 sitios; son compatibles con formación independiente de la misma forma a partir de componentes libres, no con copia de una plantilla. No hay evidencia de replicación estructural espontánea ni de organismos. El movimiento colectivo conserva masa y energía por construcción y en las corridas con `--check`, pero no genera replicación. El control programado produjo 45 nacimientos en total (mediana 1 por corrida), como mecanismo diseñado; no se cuenta como emergencia.

## Copia estructural experimental (controles)

```sh
python3 experiments/structural_copy.py --binary build-linux/life-sim --output experiments/results/structural_copy --seeds 1 2 3 4 5 6 7 8 9 10 --steps 300
```

El script genera mundos válidos (formato `.life` v1) con una plantilla enlazada y componentes libres al este, y ejecuta 7 condiciones × 10 semillas = 70 corridas con `--check`. Resultados en `experiments/results/structural_copy/aggregate.json` y `summary.csv`:

| Condición | Grupos finales | Tamaño de copia | Copias formadas (de 10) |
|---|---|---|---|
| positive_dimer (mutación 0) | 2 en 10/10 | 2 | 10 |
| positive_chain (mutación 0) | 2 en 10/10 | 3 | 10 |
| control_phase_off (sin bit 32) | 1 en 10/10 | 0 | 0 |
| control_wrong_types | 1 en 10/10 | 0 | 0 |
| control_no_heat | 1 en 10/10 | 0 | 0 |
| control_lethal_mutation (1000‰) | 1 en 10/10 | 0 | 0 |
| mutated_chain_500 (500‰) | 2 en 10/10 | 3 (6/10) o 2 (4/10) | 10 |

Las copias exactas conservan masa y energía (el calor baja una unidad por enlace formado). Con mutación 500‰ sobre una cadena de tres sitios aparecen copias exactas de tres sitios y copias mutantes de dos sitios; con 1000‰ no sobrevive ningún enlace y no se registra copia. Este mecanismo es diseñado y opcional; no altera los hashes predeterminados ni demuestra replicación espontánea.

### Mundo disperso grande con copia estructural

```sh
python3 experiments/structural_dispersed.py --binary build-linux/life-sim --output experiments/results/structural_dispersed.csv --seeds 1 2 3 4 5 6 7 8 9 10 --sizes 24 48 96 --steps 300 --density 450
```

60 corridas (2 condiciones × 3 tamaños × 10 semillas) con `--check`; todas balanceadas. Resultados en `experiments/results/structural_dispersed.csv` y resumen:

| Tamaño | Condición | Grupos (mediana) | Enlaces (mediana) | Copias estructurales (media por corrida) | Corridas con copias |
|---:|---|---:|---:|---:|---:|
| 24 | dispersed | 87,0 | 105,0 | 0 | 0/10 |
| 24 | structural_copy | 91,5 | 112,0 | 14,3 | 10/10 |
| 48 | dispersed | 360,0 | 429,5 | 0 | 0/10 |
| 48 | structural_copy | 369,5 | 438,0 | 55,4 | 10/10 |
| 96 | dispersed | 1443,0 | 1714,5 | 0 | 0/10 |
| 96 | structural_copy | 1461,5 | 1731,5 | 223,6 | 10/10 |

La fase activa produce copias en todos los mundos dispersos probados, con aumentos moderados de grupos y enlaces y sin pérdida de conservación. El número de copias crece con el tamaño del mundo. Sigue siendo un mecanismo diseñado y opcional: no se usa para afirmar emergencia espontánea. Durante estas pruebas se detectó y corrigió un caso de plantillas con enlaces que cruzan el borde periódico; ahora se rechazan en lugar de trasladarse con coordenadas lineales incorrectas (cubierto por `tests/test_life.c`).

## Auditoría energética y química extendida (fases opcionales 8, 128 y 256)

**Hallazgo y corrección (Prioridad 1).** La implementación anterior permitía la ruta indirecta calor → carga: la reacción inversa C → A + B consumía 1 de calor, el par A + B formado junto a un enlace existente formaba D sin coste y D → C almacenaba 1 de carga. La prueba `test_energy_audit` en `tests/test_life.c` lo reproduce de forma determinista (con solo calor la reacción inversa extendida se rechaza; con 1 de carga se acepta) y comprueba la corrección: en química extendida la reacción inversa y la formación de R se pagan con carga (nunca con calor), de modo que la energía química útil (interna + carga) nunca aumenta en trayectorias extendidas, mientras la química base conserva su regla de calor como referencia. La prueba recorre además 4 semillas con mezcla de fases y verifica en cada paso `energia_interna + carga` no creciente; un control negativo en base confirma que la regla antigua sí podía aumentar la carga desde calor.

Las fases opcionales nuevas (`--carried` = carga viaja con la materia; `--reorganize` = migración local de enlaces conservando número de enlaces y energía) se probaron en `test_carried_and_reorganize` con controles positivos y negativos. Los contadores científicos (`LifeCounters`, prueba `test_counters` con 6000 operaciones, muy por encima del anillo visual de 2048) son independientes del anillo y de su máscara, no se guardan ni alteran hashes.

### Lote principal

```sh
python3 experiments/extended_chemistry.py --binary build-linux/life-sim \
  --output experiments/results/extended_chemistry_v2.csv \
  --steps 300 --seeds 1 2 3 4 5 6 7 8 9 10 --sizes 48 96 --boundaries periodic closed
```

5 condiciones (`base`, `extended`, `extended_collective`, `extended_carried`, `extended_reorganize`) × 2 bordes × 2 tamaños × 10 semillas = 200 corridas con `--check`. Cada corrida verifica en cada muestra masa y energía, la identidad de carga `carga final = eventos_carga − descargas − enlaces_pagados_con_carga − sitios_movidos_con_carga − reacción_inversa_con_carga − estructura_con_carga` y (en extendidas) que la energía química útil no aumenta: 200/200 identidades y 160/160 corridas extendidas con `usable_non_increasing = 1` (las 40 base son el control negativo: pueden ganar carga desde calor). Resultados en `experiments/results/extended_chemistry_v2.csv` y `_summary.csv`. Medianas por condición (10 semillas):

| Condición | Borde | Tamaño | Grupos | Enlaces | Corridas con ciclos | Con D | Con inversa por carga | Con rewires | Con carry | Firmas distintas |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| base | cerrado | 48 | 347,5 | 423,0 | 0/10 | 0 | 0 | 0 | 0 | 17,0 |
| extended | cerrado | 48 | 227,5 | 373,5 | 8/10 | 10 | 10 | 0 | 0 | 26,0 |
| extended_collective | cerrado | 48 | 227,0 | 383,0 | 4/10 | 9 | 10 | 0 | 0 | 28,0 |
| extended_carried | cerrado | 48 | 232,0 | 376,5 | 5/10 | 10 | 10 | 0 | 10 | 27,0 |
| extended_reorganize | cerrado | 48 | 217,0 | 370,5 | 5/10 | 10 | 10 | 10 | 0 | 27,0 |
| base | periódico | 48 | 360,0 | 429,5 | 0/10 | 0 | 0 | 0 | 0 | 17,0 |
| extended | periódico | 48 | 228,5 | 379,5 | 3/10 | 10 | 10 | 0 | 0 | 26,0 |
| extended_collective | periódico | 48 | 224,5 | 376,5 | 6/10 | 10 | 10 | 0 | 0 | 26,5 |
| extended_carried | periódico | 48 | 231,0 | 379,0 | 4/10 | 10 | 10 | 0 | 10 | 27,0 |
| extended_reorganize | periódico | 48 | 220,5 | 383,5 | 5/10 | 9 | 10 | 10 | 0 | 26,0 |
| base | cerrado | 96 | 1432,0 | 1712,0 | 1/10 | 0 | 0 | 0 | 0 | 21,0 |
| extended | cerrado | 96 | 889,0 | 1499,0 | 10/10 | 10 | 10 | 0 | 0 | 39,0 |
| extended_collective | cerrado | 96 | 890,0 | 1482,5 | 10/10 | 10 | 10 | 0 | 0 | 38,5 |
| extended_carried | cerrado | 96 | 913,0 | 1499,0 | 10/10 | 10 | 10 | 0 | 10 | 37,0 |
| extended_reorganize | cerrado | 96 | 875,5 | 1480,0 | 10/10 | 10 | 10 | 10 | 0 | 38,0 |
| base | periódico | 96 | 1443,0 | 1714,5 | 1/10 | 0 | 0 | 0 | 0 | 20,0 |
| extended | periódico | 96 | 901,0 | 1502,5 | 8/10 | 10 | 10 | 0 | 0 | 36,5 |
| extended_collective | periódico | 96 | 886,0 | 1505,0 | 10/10 | 10 | 10 | 0 | 0 | 38,0 |
| extended_carried | periódico | 96 | 910,0 | 1513,0 | 10/10 | 10 | 10 | 0 | 10 | 38,5 |
| extended_reorganize | periódico | 96 | 885,0 | 1491,5 | 10/10 | 10 | 10 | 10 | 0 | 40,5 |

### Densidad baja y horizonte largo

```sh
python3 experiments/extended_chemistry.py --binary build-linux/life-sim \
  --output experiments/results/extended_chemistry_density.csv \
  --steps 200 --seeds 1 2 3 4 5 --sizes 48 --boundaries periodic --density 200
python3 experiments/extended_chemistry.py --binary build-linux/life-sim \
  --output experiments/results/extended_chemistry_long.csv \
  --steps 600 --seeds 1 2 3 4 5 --sizes 48 --boundaries closed --density 450
```

- **Densidad 200 (5 semillas por condición, 25 corridas):** identidad y restricción 25/25 correctas; en extendidas D aparece en 2/5 (`extended`, `extended_carried`), 5/5 (`collective`) y 4/5 (`reorganize`); reacción inversa pagada con carga en 4–5/5; carry en 5/5 y rewires en 5/5 cuando se activan. Los grupos bajan de 139 (base) a 79–88, con más firmas distintas (13–16 frente a 10). Resultados en `experiments/results/extended_chemistry_density.csv` y `_summary.csv`.
- **Horizonte 600 (5 semillas, 48×48 cerrado, 25 corridas):** identidad y restricción 25/25; D en 4–5/5, inversa por carga 5/5, carry 5/5 y rewires 5/5 en sus condiciones; ciclos en 2–5/5 corridas extendidas frente a 0/5 base; grupos 200–212 frente a 367 base; enlaces 366–376 frente a 437. Resultados en `experiments/results/extended_chemistry_long.csv` y `_summary.csv`.

**Lectura honesta (resultados negativos incluidos):** la química extendida reduce el número de grupos y enlaces a igual composición inicial (en 48×48 cerrado a 300 pasos, 227,5 grupos y 373,5 enlaces frente a 347,5 y 423,0 de la base; en 96×96, 889 frente a 1432 grupos), porque A+B junto a enlaces deriva a D en vez de liberar calor y la reacción inversa queda restringida a la carga disponible. No hay evidencia de ventaja adaptativa ni de emergencia de vida. La reorganización de enlaces (`--reorganize`) y la carga transportada (`--carried`) son mecanismos diseñados que funcionan según su especificación, no comportamientos emergentes: en el lote principal los rewires aparecen en 10/10 corridas cuando `--reorganize` está activo y carry en 10/10 cuando `--carried` está activo, siempre en número modesto (medianas de decenas a centenares de eventos). Los ciclos y las firmas estructurales distintas aumentan en los mundos extendidos, pero un mayor número de enlaces o de ciclos no se interpreta como complejidad funcional ni evolución; las medianas de grupos y enlaces son menores. Los lotes son exploratorios (5–10 semillas, uno o dos tamaños) y no establecen conclusiones generales.

## Reservorios externos y compartimentos térmicos (fases opcionales 9 y 10)

### Prototipo de la regla de compartimentos

Antes de integrar la fase se compararon cuatro reglas locales en un prototipo aislado (`experiments/prototype_compartments.py`, 120 pasos, mundo pequeño con un anillo enlazado y calor interior; resultados en `experiments/results/prototype_compartments.csv`). El prototipo no forma parte del motor; sirvió para decidir la regla con evidencia:

| Modo | Aristas bloqueadas | Calor interior final / inicial | Fracción retenida |
|---|---:|---:|---:|
| `none` (control) | 0 | 363 / 750 | 0,484 |
| `bond_pair` (solo aristas entre dos sitios enlazados) | 24 | 367 / 750 | 0,489 |
| `group_boundary` (arista sin enlace con un extremo enlazado) | 48 | 750 / 750 | 1,000 |
| `boundary_half` (mitad de la frontera) | 48 | 496 / 750 | 0,661 |

La regla `bond_pair` apenas aislaba; se adoptó `group_boundary` como regla local general del motor (`LIFE_COMPARTMENTS`).

### Lote del motor

```sh
python3 experiments/reservoirs_and_boundaries.py --binary build-linux/life-sim \
  --output experiments/results/reservoirs_and_boundaries.csv \
  --summary experiments/results/reservoirs_and_boundaries_summary.csv \
  --perf-output experiments/results/reservoirs_performance.csv
```

El script ejecuta 50 corridas con `--check`: 4 condiciones de energía × 10 semillas (48×48, 200 pasos, borde cerrado, química extendida) y 2 condiciones de compartimentos × 5 semillas (48×48, 150 pasos, calor inicial 30), más 4 corridas de perfilado en 128×128. En cada muestra de energía verifica conservación de masa y energía global incluyendo el reservorio, la identidad de carga y que `energía química útil + reservorio − inflow del reservorio` no aumente. **50/50 corridas** cumplen las tres comprobaciones (10/10 por condición; incluida la condición cerrada como control negativo).

Resultados energéticos (medianas de 10 semillas; 48×48, 200 pasos):

| Condición | Reservorio inicial | Entradas al reservorio | Transferido a carga | Reservorio final | Carga final | Energía química útil final | Corridas con conservación / identidad / útil no creciente |
|---|---:|---:|---:|---:|---:|---:|---:|
| `closed_extended` (control) | 0 | 0 | 0 | 0 | 11,0 | 2280 | 10/10 |
| `finite` (reservorio 200, sin entradas, 4 transferencias/tick) | 200 | 0 | 200,0 | 0 | 32,5 | 2330 | 10/10 |
| `constant` (entrada 2/tick, reservorio inicial 20, 4 transferencias/tick) | 20 | 400 | 320,5 | 99,5 | 94,5 | 2398 | 10/10 |
| `variable` (entrada 4/tick en bloques alternos de 25, reservorio inicial 20) | 20 | 400 | 320,5 | 99,5 | 94,5 | 2398 | 10/10 |

El reservorio finito se agota en las 10 semillas (200/200 unidades transferidas, 200 eventos `SUPPLY` por corrida). En los modos constante y variable el total de entradas y transferencias coincide al final de estas 200 corridas porque el periodo 25 produce cuatro bloques completos con el mismo total que el flujo constante equivalente; las trayectorias temporales y los hashes difieren entre sí (por ejemplo, semilla 1: `constant` `aba4650d92ec68ea` frente a `variable` `539a6afd92781082`), de modo que la coincidencia de medianas no significa que el suministro sea idéntico paso a paso. La carga final y la energía química útil aumentan con el suministro, pero la energía útil ajustada por las entradas nunca aumenta: el calor disperso no se recicla en carga. Los controles muestran además que la fase abierta no es necesaria para conservar: el mundo cerrado extendido mantiene su balance sin reservorio. Como resultado negativo, más energía disponible en estos mundos no produjo más grupos ni enlaces en esta muestra (grupos 241,5 con reservorio frente a 233,5 cerrado; enlaces 380 frente a 374,5), solo más carga y más recambio; no se interpreta como ventaja adaptativa ni sostenibilidad biológica.

Resultados de compartimentos (medianas de 5 semillas; 48×48, 150 pasos, calor inicial 30, química extendida y borde cerrado):

| Condición | Aristas de frontera | Eventos de difusión | Calor máximo | Grupos | Enlaces | Firmas distintas | Recambio de tipo | Recambio de enlaces |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| `no_compartments` (control) | 1494 | 6843 | 23 | 241 | 368 | 24 | 687 | 412 |
| `compartments` | 1494 | 6625 | 24 | 241 | 368 | 24 | 687 | 412 |

La fase de compartimentos reduce los eventos de difusión aceptados (mediana 6843 → 6625, ~3 %) sin cambiar grupos, enlaces, firmas ni recambio en estas corridas, y el calor máximo mediano pasa de 23 a 24. Es un efecto modesto y local en mundos mixtos grandes: la retención completa se observa en el escenario controlado `frontera` (anillo enlazado que rodea un interior caliente), no como una separación global del mundo. El resultado negativo se registra tal cual: bloquear fronteras de grupos pequeños no compartimenta el mundo entero ni aumenta la complejidad estructural observada.

Perfilado de las fases nuevas (`--profile`, 128×128, 100 pasos, semilla 42; `experiments/results/reservoirs_performance.csv`):

| Condición | Pared (s) | Pasos/s | `diffusion` (s) | `extended` (s) | `external` (s) |
|---|---:|---:|---:|---:|---:|
| `closed_extended` | 0,134 | 746 | 0,043 | 0,0045 | 0 |
| `finite` | 0,129 | 776 | 0,042 | 0,0043 | 0,00016 |
| `constant` | 0,136 | 736 | 0,042 | 0,0047 | 0,00016 |
| `compartments` | 0,128 | 780 | 0,045 | 0,0040 | 0 |

El coste de la fase externa es despreciable frente a difusión y transporte en estas corridas; el ruido de la máquina compartida supera las diferencias entre condiciones, así que no se afirma una ganancia de rendimiento. Los datos por corrida están en `experiments/results/reservoirs_and_boundaries.csv` y el resumen en `..._summary.csv`.

## Regiones espaciales, entorno energético e integración (fase 11)

```sh
python3 experiments/spatial_regions.py --binary build-linux/life-sim \
  --output experiments/results/spatial_regions.csv \
  --summary experiments/results/spatial_regions_summary.csv \
  --perf-output experiments/results/spatial_performance.csv
```

El script ejecuta 75 corridas con `--check` y comprueba en cada muestra: conservación global incluyendo reservorio y `energy_out`, identidad de carga, energía útil ajustada no creciente, `heat_sink_units == energy_out`, y partición de regiones bajo compartimentos (`interior_sites + exterior_sites + bonded_sites == ancho × alto`, aristas de frontera bloqueadas, permeables = 0). Resultados por condición (medianas de 5 semillas; CSV y resumen en `experiments/results/`).

### Regiones delimitadas frente a agrupaciones y ciclos

Mundo 32×32 cerrado, 120 pasos, muestreo cada 20 pasos; se comparan base/extendida y reorganización con y sin `--compartments`:

| Condición | Grupos | Ciclos / anillos | Sitios enlazados | Aristas frontera (bloq./perm.) | Regiones int./ext. | Sitios int./ext. | Calor int./ext. | Mayor int. | Corridas con interior | Permeabilidad media |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| base_permeable | 148 | 0 / 0 | 327 | 0 / 801 | 0 / 1 | 0 / 1024 | 0 / 5846 | 0 | 0/5 | 1,000 |
| base_walls | 150 | 0 / 0 | 338 | 811 / 0 | 5 / 5 | 9 / 678 | 52 / 3999 | 4 | 5/5 | 0,143 |
| extended_permeable | 102 | 0 / 0 | 262 | 0 / 635 | 0 / 1 | 0 / 1024 | 0 / 5972 | 0 | 0/5 | 1,000 |
| extended_walls | 102 | 0 / 0 | 262 | 635 / 0 | 2 / 3 | 4 / 759 | 23 / 4644 | 2 | 4/5 | 0,143 |
| extended_rewire_walls | 106 | 0 / 0 | 261 | 620 / 0 | 2 / 2 | 2 / 761 | 14 / 4585 | 1 | 3/5 | 0,143 |

En estas corridas los grupos son casi todos árboles abiertos (ciclos y anillos mediana 0) y las regiones interiores son huecos pequeños encerrados por paredes enlazadas, no anillos enlazados equivalentes a ciclos: la mediana de la mayor región interior es 1–4 sitios, con 2–5 regiones interiores. La permeabilidad media (fracción de aristas de frontera no bloqueadas) es 1 sin compartimentos y ~0,14 con compartimentos porque la muestra inicial aún no tiene enlaces (frontera vacía) y el resto de muestras tiene toda la frontera bloqueada por la regla. La reorganización de enlaces no aumenta el número de regiones interiores en esta muestra (3/5 corridas, mayor región 1). Resultado negativo: el aislamiento topológico es real y verificable, pero en mundos mixtos pequeños la mayoría son bolsas pequeñas y no aparece compartimentación global; con 5 semillas y un tamaño no se afirma estabilidad ni tendencia.

### Suministro espacial y sumideros contables

Mundo 32×32 cerrado, 120 pasos, calor inicial 30, química extendida:

| Condición | Reservorio final | Transferido | Eventos suministro | Sumidero (`energy_out`) | Carga final | Energía útil final | Grupos | Enlaces | Conservación / identidad / útil |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| closed_extended | 0 | 0 | 0 | 0 | 7 | 1018 | 102 | 154 | 5/5 |
| open_uniform | 17 | 183 | 183 | 0 | 85 | 1107 | 107 | 157 | 5/5 |
| spatial_uniform_no_sink | 17 | 183 | 183 | 0 | 85 | 1107 | 107 | 157 | 5/5 |
| spatial_left_no_sink | 101 | 99 | 99 | 0 | 43 | 1082 | 111 | 160 | 5/5 |
| spatial_left_sink_right | 94 | 106 | 106 | 122 | 55 | 1078 | 104 | 160 | 5/5 |
| spatial_center_sink_border | 174 | 26 | 26 | 27 | 17 | 1028 | 109 | 161 | 5/5 |

El suministro restringido a la mitad izquierda del mundo reduce las transferencias desde el mismo reservorio (183 → 99 en mediana) porque los intentos aleatorios fuera de la zona se descartan; añadir el sumidero derecho retira calor contabilizado (122 unidades medianas, exactamente `energy_out` y `heat_sink_units`) y deja algo más de reservorio disponible. El suministro centrado con sumidero en el borde es mucho menos efectivo en este horizonte (26 transferencias y 27 unidades retiradas), un resultado negativo sobre zonas estrechas con intentos aleatorios. En todas las condiciones la conservación global, la identidad de carga y la no-creciente energía útil ajustada se cumplen 30/30; el suministro no aumenta de forma sistemática grupos o enlaces (104–111 frente a 102 del control cerrado), por lo que no se interpreta como ventaja adaptativa. El sumidero nunca devuelve calor a carga ni al reservorio.

### Universo experimental integrado

Mundo 64×64 cerrado, 180 pasos, 5 semillas, mecanismos compatibles (`--extended --carried --collective --reorganize --compartments`), con/sin reservorio y entorno espacial; la copia estructural se añade solo en una condición separada:

| Condición | Grupos | Enlaces | Regiones int./ext. | Sitios int. | Mayor int. | Sumidero (`energy_out`) | Carga | Copias estructurales | Conservación / identidad / útil | Corridas con copias |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| integrated_closed_mechanisms | 411 | 665 | 7 / 8 | 13 | 3 | 0 | 12 | 0 | 5/5 | 0/5 |
| integrated_core | 428 | 666 | 8 / 8 | 17 | 4 | 91 | 48 | 0 | 5/5 | 0/5 |
| integrated_uniform_supply | 427 | 664 | 10 / 10 | 17 | 4 | 0 | 85 | 0 | 5/5 | 0/5 |
| integrated_plus_copy | 428 | 680 | 9 / 9 | 13 | 4 | 88 | 47 | 22 | 5/5 | 5/5 |

Las 20 corridas integradas conservan masa/energía y la identidad de carga, tienen energía útil ajustada no creciente y 0 nacimientos/replicantes `R` (modo disperso). El suministro espacial y el sumidero aumentan la carga disponible y retiran calor contabilizado sin cambiar sustancialmente la organización observada (grupos 428 frente a 411 cerrado, enlaces similares); las regiones interiores siguen siendo pequeñas (mediana 7–10 regiones, 13–17 sitios). La copia estructural programada, activada aparte, produjo copias en 5/5 corridas (mediana 22) y no crea `R`; se mantiene separada de las observaciones de autoorganización.

Perfilado (`--profile`, 128×128, 100 pasos, semilla 42; `experiments/results/spatial_performance.csv`):

| Condición | Pared (s) | Pasos/s | `reorganization` (s) | `collective` (s) | `structural_copy` (s) | `external` (s) | `spatial` (s) |
|---|---:|---:|---:|---:|---:|---:|---:|
| integrated_closed_mechanisms | 0,191 | 523 | 0,0198 | 0,0147 | 0 | 0 | 0 |
| integrated_core | 0,216 | 462 | 0,0218 | 0,0160 | 0 | 0,00020 | 0,00017 |
| integrated_plus_copy | 0,222 | 450 | 0,0214 | 0,0155 | 0,0146 | 0,00019 | 0,00017 |

El coste de las fases external y spatial es pequeño frente a transporte/difusión/reorganización en estas condiciones; la copia estructural añade ~7 % de tiempo de pared en esta medición única. El análisis de regiones se ejecuta al muestrear (CSV/UI), no dentro de `life_step`. Los tiempos son de una máquina compartida y sirven como orden de magnitud, no como comparación fina.

## Medición de la interfaz y regresión

Los benchmarks del motor con la configuración predeterminada se repitieron tras los cambios (`benchmarks/run.py`, 9 combinaciones, 100 pasos, 3 repeticiones): los 9 hashes coinciden exactamente con `benchmarks/results/reference.csv`. En una corrida local bajo X11/Xvfb con renderizador software, 300 fotogramas forzados de la interfaz sobre el escenario disperso (48×48) tardaron 8,93 s de pared y 14,23 s de CPU de usuario antes del cambio de caché (incluye el coste de `--ui-frames` forzando dibujo en pausa; no es una medida de GPU). Tras sustituir el vaciado completo de la caché de texto por un reemplazo circular de una entrada al llenarse, tres corridas con `benchmarks/ui_frames.py` dieron 6,65 s, 8,80 s y 6,68 s de pared (10,66 s, 13,81 s y 10,65 s de CPU); la varianza de la máquina compartida es alta, así que no se afirma una ganancia numérica concluyente. El script admite medir en la sesión gráfica actual con `--no-xvfb` y driver `wayland`/`x11`; los resultados finales están en `experiments/results/ui_frames.csv`:

```sh
python3 benchmarks/ui_frames.py --binary build-linux/life-sim --label xvfb-software --output experiments/results/ui_frames.csv --frames 300
python3 benchmarks/ui_frames.py --binary build-linux/life-sim --no-xvfb --video-driver wayland --renderer auto --label wayland-gpu-opengl --output experiments/results/ui_frames.csv --frames 120
```

Mediciones con GPU integrada AMD Radeon (sesión local, `benchmarks/ui_frames.py`, escenario `disperso`, vsync activado; `experiments/results/ui_frames.csv`):

| Entorno | Driver / renderer | Fotogramas | Pared (s) | CPU usuario (s) | Pared ms/fotograma | CPU ms/fotograma |
|---|---|---:|---:|---:|---:|---:|
| Xvfb aislado | x11 / software | 300 | 7,30 | 11,06 | 24,35 | 37,49 |
| Wayland real (sesión del host) | wayland / opengl | 120 | 3,02 | 0,49 | 25,13 | 5,47 |
| X11 (XWayland) | x11 / opengl | 120 | 3,31 | 0,37 | 27,56 | 4,11 |
| Wayland real, forzando software | wayland / software | 120 | 4,01 | 2,17 | 33,45 | 19,11 |

El coste de CPU por fotograma con `opengl` en GPU integrada es ~4–5 ms frente a ~37 ms del render software en Xvfb; el tiempo de pared (~25–28 ms/fotograma) está dominado por la presentación/vsync en la sesión real. Las filas Wayland/X11 con GPU de la tabla son mediciones del cierre anterior sobre la sesión del host y se conservan como referencia histórica; la validación Wayland local posterior usa exclusivamente Weston headless aislado (sin ventanas en el escritorio) y las capturas/mediciones nuevas se hicieron en Xvfb aislado. La interfaz reutiliza textura, sprites y caché de texto, dibuja solo el rango visible y no asigna memoria por sitio; en pausa espera eventos y no actualiza la textura si no cambia el estado.

## Química estructural, topología periódica y mantenimiento (fase 12)

### Prototipos comparados de reglas locales de química estructural

Antes de fijar `LIFE_STRUCT_CHEM` se compararon cuatro alternativas locales en un modelo pequeño aislado (`experiments/prototype_struct_chem.py`, sin modificar el motor) sobre cinco estructuras controladas en rejilla cerrada 7×7 sin `R`: dímero A–B con complementos libres a ambos lados, cadena C–C–C cargada, anillo cuadrado de 8 C cargados, dímero C–C con D libre y dímero A–A con C libre. El prototipo usa las mismas energías internas, valencias y contabilidad de enlaces que el motor y comprueba tras cada operación aceptada masa, átomos A/B, energía total (interna + enlaces + calor + carga), límites de valencia, sitios vacíos con enlaces y simetría de la máscara de enlaces; además mide tiempo en un bucle de repeticiones.

```sh
python3 experiments/prototype_struct_chem.py \
  --output experiments/results/prototype_struct_chem.csv \
  --fixtures-output experiments/results/prototype_struct_chem_fixtures.csv --repeats 200
```

| Alternativa local | Operaciones aceptadas | Conservación exacta | Violaciones de valencia | Sitios vacíos con enlaces | Grafo de enlaces | Acepta / rechaza por valencia | µs por fixture (200 repeticiones) |
|---|---:|---:|---:|---:|---|---:|---:|
| `general_bonded_reaction` (levantar la restricción de enlaces en la reacción ordinaria) | 17 (6 directas, 11 inversas) | 0 fallos | 49 | 16 | sin cambios de máscara, pero deja enlaces sobre vacíos | 0 / 0 | 744,6 |
| `valence_checked_bonded_reaction` (reacción enlazada con comprobación de valencia) | 4 (2 directas, 2 inversas) | 0 fallos | 0 | 0 | preservado | 19 rechazos | 390,0 |
| `current_structural_chem` (incorporación + liberación con carga + intercambio) | 6 (2 / 2 / 2) | 0 fallos | 0 | 0 | preservado | 0 / 0 | 511,0 |
| `bond_rewire` (migración local de un enlace) | 3 | 0 fallos | 0 | 0 | cambiado en 3/5 fixtures, por diseño | 0 / 0 | 223,7 |

Detalle relevante por fixture (`prototype_struct_chem_fixtures.csv`): la reacción enlazada general transforma un A libre junto a un B enlazado en C y deja el B enlazado como sitio vacío con enlaces (2 casos en el dímero), y al revertir C de grado 2 en la cadena y el anillo produce valencias superiores a 1 (2 + 47 violaciones acumuladas y 14 vacíos con enlaces en el anillo). La versión con valencia evita esos fallos pero rechaza 19 operaciones y no ofrece intercambio de composición con materia libre ni D. La química estructural actual acepta incorporación en el dímero, liberación en los extremos cargados de la cadena (rechazando el C central de grado 2 y el anillo completo), intercambio C↔D en el dímero con D y C↔A en el dímero A–A; conserva siempre el grafo de enlaces y la energía. El intercambio de enlaces conserva masa, energía, número de enlaces y valencias, pero cambia qué sitios están enlazados (3/5 fixtures), por lo que se mantuvo como fase separada `LIFE_REORGANIZE` en lugar de mezclarlo con los cambios de composición.

Selección: se adoptó `current_structural_chem` para `LIFE_STRUCT_CHEM` porque conserva exactamente masa, átomos y energía con coste comparable a las alternativas (511 µs/fixture en Python en la última corrida, frente a 390–745 µs de las otras alternativas (el tiempo de Python varía entre ejecuciones; es una comparación de orden de magnitud); el perfil del motor C da ~0,011 s por 100 pasos en 128×128), respeta valencia, nunca deja enlaces sobre sitios vacíos, preserva el grafo de enlaces y expresa tres operaciones de composición (incorporación, liberación pagada con carga e intercambio con materia libre) que la reacción con valencia no cubre. Levantar simplemente la restricción de enlaces se descartó por las violaciones de valencia y los enlaces huérfanos; la reorganización de enlaces se conservó separada porque modifica topología, no composición. El prototipo es una justificación de diseño en juguete, no una medición del motor ni evidencia de comportamiento emergente; las mediciones del motor están en la sección siguiente y en `spatial_performance.csv`.

Los escenarios nuevos (13 `quimica-estructural`, 14 `topologia-periodica` y 15 `experimental-integrado-estructural`) y las fases opcionales `LIFE_STRUCT_CHEM = 4096` y `LIFE_SUPPLY_TARGETED = 8192` se verificaron con pruebas unitarias, CLI, 140 corridas del lote espacial y 45 corridas de mantenimiento, todas con `--check`.

### Lote espacial ampliado

```sh
python3 experiments/spatial_regions.py --binary build-linux/life-sim \
  --output experiments/results/spatial_regions.csv \
  --summary experiments/results/spatial_regions_summary.csv \
  --perf-output experiments/results/spatial_performance.csv
```

El lote pasa de 75 a 140 corridas (5 semillas): 25 de regiones, 15 de topología periódica, 30 de energía espacial, 45 de controles de suministro equivalente y 25 integradas. En todas se comprueban conservación global con reservorio, identidad de carga (ahora restando también las liberaciones estructurales pagadas con carga), energía útil ajustada no creciente, contabilidad de intentos (`supply_attempts = external_supply_units + rejected_zone + rejected_full + rejected_ineligible`) y partición de regiones (`interior + exterior + periodic + bonded == ancho × alto` bajo compartimentos).

#### Topología periódica

Mundo 24×24 periódico sin dinámica (fases congeladas), estructura sembrada con `--seed-structure`:

| Condición | Regiones periódicas | Sitios periódicos | Regiones interiores | Sitios interiores | Regiones exteriores |
|---|---:|---:|---:|---:|---:|
| `periodic_chain_compartments` (cadena abierta de 7) | 1 | 569 | 0 | 0 | 0 |
| `periodic_ring_compartments` (anillo cerrado 7×7) | 1 | 527 | 1 | 25 | 0 |
| `periodic_ring_permeable` (anillo, sin compartimentos) | 1 | 576 | 0 | 0 | 0 |

La prueba unitaria `test_periodic_regions` cubre además el caso 8×8 con dos paredes verticales (dos franjas periódicas de 24 sitios y ninguna interior/exterior), un anillo cerrado 3×3 en el toro (1 interior de 1 sitio y 55 periódicos), dos anillos (dos interiores y 78 periódicos en 12×8), una cadena abierta (sin interiores) y un mundo sin compartimentos (todo periódico). La regla distingue ahora una región delimitada por paredes de una que cruza la costura periódica; es una clasificación operativa de la topología del toro, no una noción de compartimento biológico.

#### Controles de suministro con energía efectivamente equivalente

Mundo 32×32 cerrado, 120 pasos, calor inicial 30, química extendida con mutación 25‰ y reservorio finito de 60 unidades agotado en todas las condiciones (la misma energía total se suministra en todas, 60 unidades). Se comparan intentos aleatorios heredados (desperdician intentos fuera de la zona) con suministro dirigido uniforme dentro de la zona; mediana de 5 semillas:

| Condición | Intentos | Rechazos por zona | Suministrado | Intentos/suministrado | Suministrado/intento | Grupos | Enlaces | Carga final |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| `supply_random_all` | 137 | 0 | 60 | 2,28 | 0,44 | 111 | 163 | 11 |
| `supply_targeted_all` | 140 | 0 | 60 | 2,33 | 0,43 | 108 | 157 | 9 |
| `supply_random_left` | 272 | 136 | 60 | 4,53 | 0,22 | 109 | 163 | 15 |
| `supply_targeted_left` | 137 | 0 | 60 | 2,28 | 0,44 | 113 | 161 | 15 |
| `supply_random_center` | 921 | 784 | 60 | 15,35 | 0,07 | 105 | 160 | 17 |
| `supply_targeted_center` | 148 | 0 | 60 | 2,47 | 0,41 | 114 | 166 | 19 |
| `supply_targeted_border` | 115 | 0 | 60 | 1,92 | 0,52 | 108 | 155 | 17 |
| `supply_random_left_sink_right` | 232 | 106 | 60 | 3,87 | 0,26 | 107 | 157 | 16 |
| `supply_targeted_left_sink_right` | 127 | 0 | 60 | 2,12 | 0,47 | 107 | 158 | 14 |

Con energía efectivamente suministrada igual (60), el modo dirigido reduce los intentos necesarios entre 2,7 y 6,2 veces en las zonas pequeñas (izquierda, centro) y elimina los rechazos por zona; el número de intentos que fallan por sitio vacío/`R` o carga llena sigue existiendo en ambos modos. Esta comparación aísla la eficiencia de muestreo: no cambia la energía disponible ni produce un aumento sistemático de grupos o enlaces (108–114 frente a 102 del control cerrado del lote anterior), resultado negativo sobre ventaja estructural. El sumidero derecho retira calor contabilizado e iguala `heat_sink_units` y `energy_out`.

#### Universo integrado con química estructural

Condición nueva `integrated_structural_chem` (64×64, 180 pasos, 5 semillas): mecanismos integrados más `--structural-chem --supply-targeted`. Conservación, identidad de carga y energía útil 25/25 integradas en total; medianas: 395 grupos, 653 enlaces, 57 de carga, 5 regiones interiores (8 sitios), 86 unidades de sumidero, 720 intentos de suministro sin rechazos por zona y 1232 eventos estructurales (199 incorporaciones, 79 liberaciones, 948 transmutaciones). Frente a `integrated_core` (428 grupos, 666 enlaces) la química estructural reduce grupos y enlaces, como en la química extendida; no se interpreta como mejora funcional ni evidencia de adaptación.

Perfilado (`--profile`, 128×128, 100 pasos, semilla 42; `experiments/results/spatial_performance.csv`): `integrated_structural_chem` tardó 0,184 s (544 pasos/s) con `structural_chem` 0,0107 s y `spatial` 0,00013 s; `integrated_core` 0,178 s y `integrated_plus_copy` 0,185 s. El coste es del mismo orden que la copia estructural en esta medición única y las diferencias están dentro del ruido de la máquina compartida; no se afirma ganancia de rendimiento.

### Mantenimiento estructural: criterios y controles

`experiments/maintenance.py` define criterios operativos antes de interpretar las corridas, sin atribuir autonomía:

- **Estabilidad pasiva:** con las fases congeladas y sin perturbación, los enlaces, tipos y calor no cambian y no hay eventos estructurales ni suministro.
- **Degradación:** tras una perturbación contabilizada (`--disturb 2|4 --disturb-at 20`, que rompe enlaces y devuelve su calor al extremo canónico), el número final de enlaces es menor que el inicial.
- **Recuperación de enlaces:** tras la perturbación, el número final de enlaces supera el mínimo posterior a la perturbación (los enlaces pueden reformarse localmente con el calor disponible; no implica recuperar la estructura inicial).
- **Recambio de componentes:** hay al menos un evento de química estructural aceptado; el intercambio de componentes exige además incorporaciones y liberaciones.
- **Crecimiento:** aumentan los sitios enlazados o el grupo mayor respecto al inicio.
- **Mantenimiento dinámico observado (criterio exploratorio):** con perturbación, hay recambio y los sitios enlazados finales son al menos los iniciales. Se reporta como observación del modelo, no como mantenimiento autónomo.

Condiciones (`--check` en las 45 corridas; 24×24 periódico para estructuras sembradas, 32×32 para mundos dispersos; 5 semillas):

```sh
python3 experiments/maintenance.py --binary build-linux/life-sim \
  --output experiments/results/maintenance.csv \
  --summary experiments/results/maintenance_summary.csv
```

| Condición | Enlaces inicio → fin (mín. tras pert.) | Sitios enlaz. | Suministro | Eventos estructurales (inc./lib./trans.) | Estable / degrada / recupera / recambio / intercambio / crecimiento / dinámico (de 5) |
|---|---:|---:|---:|---:|---|
| `passive_ring` | 24 → 24 (24) | 24 → 24 | 0 | 0 / 0 / 0 | 5 / 0 / 0 / 0 / 0 / 0 / 0 |
| `passive_ring_perturbed` | 24 → 20 (20) | 24 → 21 | 0 | 0 / 0 / 0 | 0 / 5 / 0 / 0 / 0 / 0 / 0 |
| `recovery_bonds_ring` | 24 → 13 (9) | 24 → 19 | 0 | 0 / 0 / 0 | 0 / 5 / 5 / 0 / 0 / 0 / 0 |
| `turnover_chain_nosupply` | 6 → 6 (6) | 7 → 7 | 0 | 0 / 0 / 0 | 5 / 0 / 0 / 0 / 0 / 0 / 0 |
| `turnover_chain_supply` | 6 → 6 (6) | 7 → 7 | 60 | 13 (6/7/0) | 0 / 0 / 0 / 5 / 5 / 0 / 0 |
| `maintenance_chain_supply_perturbed` | 6 → 3 (2) | 7 → 6 | 60 | 21 (6/9/5) | 0 / 5 / 3 / 5 / 5 / 0 / 2 |
| `maintenance_chain_nosupply_perturbed` | 6 → 4 (1) | 7 → 6 | 0 | 0 / 0 / 0 | 0 / 5 / 5 / 0 / 0 / 0 / 0 |
| `seeded_dispersed_supply` | 6 → 74 (6) | 7 → 128 | 60 | 92 (21/6/63) | 0 / 0 / 0 / 5 / 5 / 5 / 0 |
| `dispersed_baseline_supply` | 0 → 67 (0) | 0 → 120 | 60 | 79 (11/4/65) | 0 / 0 / 0 / 5 / 5 / 5 / 0 |

Lectura honesta: la estabilidad pasiva se cumple en los anillos y cadenas congelados (5/5); la perturbación produce degradación en las cinco semillas. Con enlaces activos y sin suministro, los enlaces rotos se reforman parcialmente (recuperación en 5/5) pero el anillo no vuelve a su tamaño original (mediana 24 → 13 enlaces, 24 → 19 sitios). La química estructural no actúa sin carga en la cadena (0 eventos sin suministro); con suministro dirigido aparecen incorporación, liberación y transmutación en 5/5 (recambio e intercambio 5/5) sin cambiar los enlaces netos de la cadena aislada (6 → 6), y bajo perturbación los enlaces finales siguen siendo menores que los iniciales (mediana 6 → 3) aunque 3/5 recuperan parte de los enlaces rotos y 2/5 cumplen el criterio exploratorio de mantenimiento dinámico. En mundos dispersos con suministro, tanto el mundo sembrado como el disperso sin estructura crecen de forma similar (grupos enlazados y enlaces aumentan, con crecimiento 5/5 y recambio 5/5), sin nacimientos ni `R`; el crecimiento observado no depende de la estructura sembrada y no demuestra mantenimiento ni replicación. Ninguna corrida produjo `R` ni nacimientos (0/45). Los criterios son operativos y las muestras pequeñas; no establecen autonomía, adaptación ni sostenibilidad.

## Seguimiento individual, interacciones estructurales y simetría (fase 13)

### Interacciones estructurales y auditoría de simetría (prototipo abstracto)

`experiments/prototype_struct_interactions.py` conserva `prototype_struct_chem.py` como referencia y compara cuatro modos sobre ocho fixtures controladas (las cinco originales más tres de crecimiento/interacción con carga y calor): química estructural sola, química estructural + formación de enlaces, química estructural + formación + reorganización, y formación de enlaces sola. Cada operación aceptada verifica masa, átomos A/B, energía total (interna + calor + carga + enlaces), capacidad de carga por sitio [0, 15], valencia soportada, ausencia de vacíos con enlaces y simetría de la máscara de enlaces. La reorganización puede cambiar el grafo de enlaces por diseño y se reporta separada.

```sh
python3 experiments/prototype_struct_interactions.py \
  --output experiments/results/prototype_struct_interactions.csv \
  --fixtures-output experiments/results/prototype_struct_interactions_fixtures.csv \
  --symmetry-output experiments/results/prototype_struct_interactions_symmetry.csv \
  --repeats 100 --sweeps 3
```

| Modo | Operaciones aceptadas | Inc. / lib. / trans. / enlaces formados / rewires | Fallos conservación / carga / valencia / vacíos / simetría / capacidad | Cambia grafo | µs/fixture |
|---|---:|---|---|---|---:|
| `structural_chem_only` | 27 | 6 / 4 / 17 / 0 / 0 | 0 / 0 / 0 / 0 / 0 / 0 | no | ~700 |
| `structural_chem_bond_form` | 25 | 5 / 4 / 10 / 6 / 0 | 0 / 0 / 0 / 0 / 0 / 0 | sí | ~1170 |
| `structural_chem_bond_form_rewire` | 44 | 4 / 6 / 10 / 6 / 18 | 0 / 0 / 0 / 0 / 0 / 0 | sí | ~1430 |
| `bond_form_only` | 5 | 0 / 0 / 0 / 5 / 0 | 0 / 0 / 0 / 0 / 0 / 0 | sí | ~600 |

Los tiempos son de un prototipo Python en una máquina compartida (varían entre ejecuciones; solo indican orden de magnitud). La combinación de química + enlaces + reorganización amplía las transformaciones (incluye crecimiento/cierre de grafo y migración de enlaces) sin ninguna violación de los invariantes comprobados; no se añadió una fase nueva al motor porque la reorganización y la formación de enlaces ya existen como mecanismos separados y se conservan como referencias. La auditoría de simetría aplica la liberación en las cuatro direcciones sobre fixtures equivalentes: en todas direcciones se acepta, el sitio enlazado queda A, el vecino libre queda B, la carga baja de 1 a 0 y la energía se conserva (`release_symmetry_ok=True`). La corrección elimina la elección A/B dependiente de orientación horizontal/vertical del motor y del prototipo; los contadores del prototipo original no cambian.

### Seguimiento por estructura y controles de crecimiento aislado

`experiments/structure_tracking.py` usa el motor real con `--track-csv` y `--check` para medir la agrupación inicial concreta (no solo totales del mundo). Incluye controles aislados (densidad 0: el único material utilizable es la estructura sembrada) y el mundo disperso de `maintenance.py` (32×32, densidad 250, calor 8, mutación 25). Cada corrida comprueba conservación global, identidad de energía del tracker (`total = interna + calor + carga + enlaces`), capacidad de carga, consistencia de filas activas y que activar el tracker deja el hash final idéntico. 40 corridas (8 condiciones × 5 semillas):

```sh
python3 experiments/structure_tracking.py --binary build-linux/life-sim \
  --output experiments/results/structure_tracking.csv \
  --summary experiments/results/structure_tracking_summary.csv --seeds 1 2 3 4 5
```

| Condición | Tamaño inicio → fin (mín. tras pert.) | Enlaces inicio → fin (mín.) | Identidad original / familia / fragmento / extinción | Crecimiento | Recambio de composición | Recupera enlaces / tamaño | Global enlazados inicio → fin | Hash igual con/sin tracker |
|---|---|---:|---|---:|---:|---:|---:|---:|
| `tracked_passive_ring_frozen` | 24 → 24 (24) | 24 → 24 (24) | 5 / 5 / 0 / 0 | 0/5 | 0/5 | 0/0 | 24 → 24 | sí |
| `tracked_ring_perturbed_frozen` | 24 → 21 (21) | 24 → 20 (20) | 5 / 5 / 0 / 0 | 0/5 | 0/5 | 0/0 | 24 → 21 | sí |
| `tracked_ring_recovery_bonds` | 24 → 2 (2) | 24 → 1 (1) | 0 / 5 / 5 / 0 | 0/5 | 0/5 | 1/1 | 24 → 19 | sí |
| `tracked_chain_chem_nosupply` | 7 → 7 (7) | 6 → 6 (6) | 5 / 5 / 0 / 0 | 0/5 | 0/5 | 0/0 | 7 → 7 | sí |
| `tracked_chain_chem_supply_isolated` | 7 → 7 (7) | 6 → 6 (6) | 5 / 5 / 0 / 0 | 0/5 | 5/5 | 0/0 | 7 → 7 | sí |
| `tracked_chain_maintenance_supply_perturbed` | 7 → 2 (2) | 6 → 1 (1) | 5 / 5 / 0 / 0 | 0/5 | 5/5 | 0/0 | 7 → 6 | sí |
| `tracked_chain_maintenance_nosupply_perturbed` | 7 → 2 (2) | 6 → 1 (1) | 2 / 5 / 3 / 0 | 0/5 | 0/5 | 2/2 | 7 → 6 | sí |
| `tracked_seed_dispersed_supply` | 7 → 4 (4) | 6 → 3 (3) | 4 / 5 / 1 / 0 | 0/5 | 5/5 | 0/0 | 7 → 130 | sí |

Lectura honesta (revisión independiente corregida): cada corrida comprueba y registra individualmente `plain_hash == tracked_hash` (40/40 preservan el hash), la monotonicidad de ticks y la ausencia de resurrección de raíz o familia. El anillo con recuperación de enlaces conserva una familia activa 5/5, pero **pierde la identidad original 5/5** (mediana de pérdida de raíz en el tick 357): las filas finales muestran un fragmento (tamaño 2, 1 enlace) y no el anillo original de 24 sitios; la “recuperación” de enlaces en 1/5 es parcial. Confundir familia con estructura seleccionada habría ocultado esta pérdida. La cadena sin suministro con perturbación pierde la identidad original en 3/5 (conserva familia 5/5 mediante fragmentos) y la dispersa pierde la raíz en 1/5. El resto de condiciones mantiene la raíz 5/5. El control aislado con suministro muestra recambio 5/5 sin crecimiento de tamaño (0/5); en el mundo disperso la cadena sembrada queda en 4 sitios mientras el total global crece a 130 sitios enlazados. La química estructural sin suministro no produce recambio (0/5). Ninguna corrida muestra crecimiento sostenido ni replicación; las métricas individuales separan último estado activo, estado real final, familia y extinción.

### Experiencia visual de seguimiento

La pestaña **Estructura** se validó en Xvfb aislado con renderizador software y captura revisada (selección de cadena sembrada, `G`, `T`, un paso): muestra identidad observada `#1`, tamaño 7 / enlaces 6 / ciclos 0, composición `A 0 · B 0 · C 7 · D 0`, energía, transiciones 0, tres gráficas individuales con máximo compartido y el historial observado con cambios de composición; los marcadores de división/fusión se dibujan con anillos rosa/naranja en los sitios representativos de eventos reales del tracker. La prueba SDL añade una comprobación de que activar la pestaña y avanzar con seguimiento deja el hash idéntico y el mundo balanceado; `tests/test_cli.py` comprueba columnas, invariantes de energía/capacidad, hash idéntico y rechazos de argumentos inválidos. El inspector se compacta en esta pestaña para evitar solapamiento con las gráficas; el resto de pestañas (Actividad, Detalles, Serie) conserva su comportamiento.

### Rendimiento tras el seguimiento

Se ejecutó `python3 benchmarks/run.py --binary build/life-sim --output /tmp/opencode/bench_new.csv --steps 100 --repeats 3`: los 9 hashes (tamaños 64/256/512 × densidades 100/450/900 permille) coinciden exactamente con `benchmarks/results/reference.csv`. En esta máquina compartida el rendimiento observado fue ~4467/2355/3151 pasos/s para 64×64, ~246/202/226 para 256×256 y ~91/76/80 para 512×512, con RSS pico entre 4,6 y 6,7 MiB; son cifras orientativas de esta corrida (las de referencia en `reference.csv` se conservan). El tracker solo se activa explícitamente y no participa en los benchmarks por defecto.

## Experimentos integrados, energía indirecta y seguimiento observacional (fase 16)

Esta fase amplía los controles estrechos anteriores (24×24 con transporte, difusión y reacciones desactivados) con mundos donde esos mecanismos están activos. No se añadió ninguna fase nueva al motor: primero se miden los mecanismos existentes, se compara el prototipo probabilístico y se conserva evidencia negativa antes de decidir. Todos los lotes usan `--check`, conservación global, identidad de carga, energía útil ajustada no creciente y ausencia de `R`/nacimientos; no se usa copia estructural.

### Matriz progresiva integrada (`experiments/integrated_matrix.py`)

Diez condiciones construidas sobre la base activa (transporte, difusión, reacciones y enlaces) más `active_legacy`, en 24×24, 48×48 y 96×96. El cribado usó semillas 1–3 (24/48) y 1–2 (96); las condiciones que superaron en al menos un tamaño cualquier mediana de sitios enlazados, diversidad de firmas, eventos estructurales, rewires, carga transportada o movimientos pagados frente a `active_legacy` se confirmaron con semillas independientes 11–15 (24), 11–14 (48) y 11–13 (96). Se confirmaron las 11 condiciones (220 corridas: 88 de cribado y 132 de confirmación); esto es una selección amplia de cribado, no una jerarquía de rendimiento.

```sh
python3 experiments/integrated_matrix.py --binary build-linux/life-sim \
  --output experiments/results/integrated_matrix.csv \
  --summary experiments/results/integrated_matrix_summary.csv \
  --perf-output experiments/results/integrated_matrix_performance.csv \
  --tracker-output experiments/results/integrated_matrix_tracker.csv \
  --sizes 24 48 96 --steps 120 --perf-steps 120 \
  --tracker-size 96 --tracker-steps 120
```

Medianas de confirmación a 96×96 (3 semillas; 24/48 en el CSV):

| Condición | Sitios enlaz. fin (máx.) | Firmas | Eventos estr. | Rewires | Carga transp. | Movs. pagados | Suministro / sumidero |
|---|---:|---:|---:|---:|---:|---:|---:|
| `active_legacy` | 1516 (1516) | 16 | 0 | 0 | 0 | 0 | 0 / 0 |
| `active_extended` | 1123 (1123) | 24 | 0 | 0 | 0 | 0 | 0 / 0 |
| `active_carried` | 1085 (1085) | 25 | 0 | 0 | 542 | 0 | 0 / 0 |
| `active_structural_chem` | 1032 (1036) | 26 | 646 | 0 | 0 | 0 | 0 / 0 |
| `active_bond_props` | 1028 (1028) | 27 | 0 | 0 | 0 | 0 | 0 / 0 |
| `active_bond_accounting` | 1022 (1022) | 27 | 526 | 0 | 0 | 0 | 0 / 0 |
| `active_accounting_reorganize` | 1060 (1060) | 28 | 533 | 182 | 0 | 0 | 0 / 0 |
| `active_accounting_compartments` | 1033 (1033) | 28 | 559 | 0 | 0 | 0 | 0 / 0 |
| `active_accounting_gradient` | 1060 (1060) | 31 | 555 | 0 | 0 | 0 | 120 / 63 |
| `active_accounting_collective` | 1005 (1005) | 26 | 538 | 0 | 0 | 0 | 0 / 0 |
| `active_integrated_all` | 1005 (1005) | 27 | 565 | 197 | 2378 | 2 | 116 / 63 |

Conservación, identidad de carga, energía útil ajustada no creciente, partición de regiones y contabilidad de suministro pasaron en 220/220 corridas; 0/220 produjeron `R` o nacimientos. Las condiciones con suma de mecanismos muestran más diversidad de firmas y actividad estructural que `active_legacy` (16 → 24–31 firmas), pero **menos sitios enlazados** (1516 → ~1005–1123): no se interpreta como mejora funcional. El movimiento colectivo es una fase diseñada explícitamente (`designed_collective` en el CSV), no emergencia. La bandera `sustained_bonded_growth` fue 220/220 porque la muestra inicial (tick 0) aún no tiene enlaces y los enlaces se forman después; `transient_bonded_growth` fue 0/220, así que el indicador no demuestra crecimiento sostenido ni automantenimiento y debe leerse junto al estado inicial. En `active_integrated_all` aparecen rewires, carga transportada y movimientos pagados, pero las regiones interiores observadas siguen siendo 0 (mediana) en 96×96: los compartimentos no producen compartimentación global observable en este horizonte.

Perfilado (`--profile`, 96×96, 120 pasos, semilla 42; `integrated_matrix_performance.csv`): `active_legacy` 0,066 s (1805 pasos/s), `active_structural_chem` 0,061 s, `active_bond_accounting` 0,072 s, `active_integrated_all` 0,084 s (1424 pasos/s); RSS pico ~4,7–4,9 MiB; heap del mundo idéntico (129 024 bytes). El tracker en 96×96 añadió ~0,012 s de motor (0,082 → 0,097 s) y elevó el RSS de ~4720 a ~5012 KiB, con hash final idéntico (`hash_equal=1`). Son mediciones de una máquina compartida y una sola semilla; no son comparaciones de rendimiento finas.

### Captura indirecta de energía mediada por materia libre (`experiments/indirect_energy.py`)

Mundo cerrado de 48×48 (también 24×24 y 96×96), densidad 250, calor 8, mutación 25, 240 pasos, química estructural con contabilidad exacta, transporte/difusión/reacciones activos y reservorio espacial finito de **200 unidades agotado en todas las corridas con suministro**. Cinco condiciones × 5 semillas × 3 tamaños = 75 corridas: `no_supply` (reservorio 0), `direct_all` (suministro en todo el mundo + `--carried`), `direct_all_uncarried` (control sin transporte de carga), `distant_left` (suministro solo en la mitad izquierda, sin `--carried`) y `mediated_left` (mitad izquierda + `--carried`, para que la carga viaje con materia libre). Comparación con agrupamiento aleatorio equivalente: por cada instantánea se sortean grupos disjuntos del mismo número y tamaños que los grupos enlazados, sobre los mismos sitios ocupados (16 repeticiones deterministas por semilla/instantánea).

```sh
python3 experiments/indirect_energy.py --binary build-linux/life-sim \
  --output experiments/results/indirect_energy.csv \
  --summary experiments/results/indirect_energy_summary.csv \
  --sizes 24 48 96 --seeds 1 2 3 4 5 --steps 240 --every 40 --random-repeats 16
```

Medianas (5 semillas) a 48×48; el CSV conserva 24/96:

| Condición | Suministrado | Carga total final | Carga en grupos | Mediana aleatoria | Exceso medio grupos−aleatorio | Deriva carga derecha | Unidades de carga transportadas | Grupos | Eventos estr. |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| `no_supply` | 0 | 0 | 0 | 0 | −0,07 | 0 | 151 | 110 | 256 |
| `direct_all` | 200 | 2 | 1 | 1 | −0,93 | +1 | 5209 | 110 | 326 |
| `direct_all_uncarried` | 200 | 6 | 0 | 1 | +1,93 | +3 | 0 | 106 | 299 |
| `distant_left` | 200 | 7 | 0 | 1 | +2,07 | +1 | 0 | 106 | 288 |
| `mediated_left` | 200 | 2 | 1 | 1 | −1,43 | +1 | 5625 | 114 | 329 |

Lectura honesta: el oráculo de agrupamiento aleatorio no favorece de forma sistemática a los grupos enlazados; el exceso es negativo o pequeño y cambia de signo entre tamaños (24: `direct_all` −2,64, `mediated_left` −0,71; 96: −0,29 y −2,14). Aunque `--carried` mueve miles de unidades de carga con materia libre (y el suministro dirigido agota las 200 unidades en 60/60 corridas con presupuesto), la carga final total y la capturada en grupos enlazados son pequeñas (0–11 unidades) y no muestran ventaja robusta de la mediación por materia libre frente a los controles equivalente-aleatorio o sin transporte. No hay conversión calor→carga: `heat_to_internal=0`, energía útil ajustada no creciente, conservación global, masa y átomos A/B conservados, e identidad de carga en 75/75 corridas. La carga transportada se dispersa, se comparte o se gasta; no demuestra captura eficiente ni adaptación.

### Prototipo de cinética probabilística dependiente de contexto (`experiments/prototype_probabilistic_kinetics.py`)

Prototipo abstracto independiente del motor que conserva `prototype_context_chem.py` como referencia. Se añade una sola variante `prob_context_accounted`: tabla compacta de probabilidades de aceptación por operación (incorporación/liberación/transmutación), clase de composición de vecinos enlazados (A/B, C/D, mixta, ninguno), estado de carga (con/sin) y penalización por coordinación (baja/media/alta), con probabilidad mínima del 5 % para mantener actividad basal; el reparto de carga también usa una tabla compacta de probabilidad por peso de enlace y gradiente (umbral conservado). No hay sistema genético, intérprete de comportamiento ni código específico por organismo, y no se reintrodujo la compuerta catalítica que suprimía transmutaciones. Cada operación mantiene la contabilidad exacta de la fase 15 y se audita energía total, valencia, compatibilidad y simetría de enlaces cada paso.

```sh
python3 experiments/prototype_probabilistic_kinetics.py \
  --output experiments/results/prototype_probabilistic_kinetics.csv \
  --summary experiments/results/prototype_probabilistic_kinetics_summary.csv \
  --seeds 1 2 3 4 5 6 7 8 9 10 --steps 600 --density 400
```

Mediana de 10 semillas (600 pasos, 10×10, densidad 400):

| Variante | Aceptadas no-reparto | Inc./lib./trans. | Repartos | Rechazos contextuales | Basal | Violaciones cons./val./incompat. |
|---|---:|---|---:|---:|---:|---:|
| `uniform` | 51,5 | 2,0 / 1,5 / 45,5 | 0 | — | sí | 0 / 0 / 0 |
| `props_hard_share` | 19,5 | 4,5 / 3,5 / 6,0 | 5,5 | — | no | 0 / 0 / 0 |
| `accounted_share` | 56,0 | 4,5 / 3,5 / 45,5 | 5,5 | — | sí | 0 / 0 / 0 |
| `catalyzed_accounted_share` | 3,5 | 2,0 / 1,5 / 0,0 | 4,5 | — | no | 0 / 0 / 0 |
| `accounted_weighted_share` | 57,0 | 6,0 / 5,5 / 44,0 | 380 | — | sí | 0 / 0 / 0 |
| `prob_context_accounted` | 42,5 | 4,0 / 4,0 / 35,5 | 234 | 68 (suma) | sí | 0 / 0 / 0 |

La variante probabilística conserva actividad basal y las tres operaciones (incorporación, liberación y transmutación), con menos aceptaciones que `accounted_share` (56 → 42,5) y más repartos de carga (5,5 → 234) gracias a la tabla de gradiente; no hay violaciones de conservación, valencia ni compatibilidad en 60/60 corridas. La diversidad estructural final sigue siendo 1 grupo/1 firma en todas las variantes porque este prototipo parte de una única cadena sembrada y no incluye formación de enlaces: no se afirma ventaja de diversidad estructural. La comparación no justifica añadir una fase probabilística al motor; se conserva como referencia reproducible y las reglas actuales de la fase 15 permanecen sin cambios.

### Seguimiento observacional de estructuras formadas y sembradas (`experiments/observational_followup.py`)

30 corridas (6 condiciones × 5 semillas) en 48×48, 240 pasos, muestreo cada 20 pasos, con transporte/difusión/reacciones activos, contabilidad exacta, reorganización, gradiente espacial izquierda→sumidero derecha y reservorio finito de 120 (o 0 en las condiciones sin suministro). La mitad son mundos dispersos (sin estructura sembrada; todas las agrupaciones son espontáneas por definición) y la otra mitad parten de una cadena de 7 sitios. El análisis de instantáneas es de solo lectura: agrupa componentes enlazados, los empareja entre muestras por solapamiento de sitios y separa la línea sembrada (la agrupación inicial de 7 sitios y sus fragmentos por solapamiento) de las formaciones espontáneas nuevas (sin solapamiento previo). El tracker del motor solo se activa en las condiciones sembradas; cada corrida sembrada se ejecuta también sin `--track-csv` y se exige hash final y número de muestras idénticos.

```sh
python3 experiments/observational_followup.py --binary build-linux/life-sim \
  --output experiments/results/observational_followup.csv \
  --summary experiments/results/observational_followup_summary.csv \
  --seeds 1 2 3 4 5 --size 48 --steps 240 --every 20
```

Medianas de 5 semillas salvo los recuentos de banderas (n/5):

| Condición | Grupos finales | Grupos línea sembrada | Grupos espontáneos | Persist./formados/desaparecidos (totales de corrida) | Fragmentaciones | Cambios compos./topol. | Recambio de sitios | Familia tracker | Fractura / recupera / mant. por flujo | Hash igual |
|---|---:|---:|---:|---|---:|---:|---:|---:|---|---:|
| `dispersed_integrated` | 113 | 0 | 113 | 1009 / 203 / 123 | 27 | 401 / 401 | 6664 | — | 5 / 0 / 0 | N/A |
| `dispersed_no_supply` | 106 | 0 | 106 | 963 / 196 / 117 | 24 | 356 / 358 | 6550 | — | 5 / 0 / 0 | N/A |
| `seeded_integrated` | 110 | 3 | 105 | 981 / 198 / 118 | 19 | 385 / 385 | 6705 | 10 | 5 / 0 / 0 | 5/5 |
| `seeded_no_supply` | 106 | 3 | 103 | 1040 / 197 / 119 | 29 | 392 / 396 | 6505 | 7 | 5 / 0 / 0 | 5/5 |
| `seeded_integrated_disturbed` | 109 | 2 | 107 | 992 / 208 / 123 | 22 | 372 / 372 | 6726 | 4 | 5 / 5 / 3 | 5/5 |
| `seeded_no_supply_disturbed` | 106 | 2 | 103 | 1028 / 202 / 123 | 23 | 368 / 369 | 6542 | 7 | 5 / 4 / 0 | 5/5 |

Lectura honesta: en mundos activos no se observa estabilidad pasiva (0/30), sino formación, desaparición, fragmentación, fusión y recambio de composición/topología en todas las condiciones; la mayoría de los grupos finales son formaciones espontáneas (103–113) y solo una minoría procede de la línea sembrada (2–3 grupos al final, que pueden ser fragmentos). El seguimiento del tracker (solo lectura, 20/20 hashes idénticos) muestra que la familia sembrada puede sobrevivir como fragmentos aunque la raíz original se pierda; la familia final mediana es 10 (integrada), 7 (sin suministro), 4 (integrada perturbada) y 7 (sin suministro perturbada). Tras la perturbación, la recuperación parcial (sitios enlazados finales > mínimo posterior) ocurre 5/5 con suministro y 4/5 sin suministro; el criterio emparejado exploratorio de mantenimiento dependiente del flujo de energía se cumple en 3/5 semillas (diferencia mediana de sitios enlazados +9 frente a la misma semilla sin suministro, pero la familia mediana emparejada es 0 y en 2/5 el suministro rinde menos): resultado mixto, no evidencia de mantenimiento autónomo. Los criterios de conservación global, masa/átomos por instantánea y energía útil ajustada no creciente pasaron en 30/30 corridas; 0/30 produjeron `R` o nacimientos. Las métricas de persistencia dependen de coincidencia por solapamiento y no identifican replicación; los fragmentos y las formaciones independientes se cuentan por separado y nunca como descendencia reproductiva.

### Límites de la fase 16

- Los lotes usan 5 semillas por condición (10 en el prototipo), horizontes cortos (120–240 pasos) y tamaños 24/48/96 como cribado progresivo; las medianas son descriptivas y no establecen ventajas generales.
- El indicador de crecimiento sostenido de la matriz integrada parte de un tick 0 sin enlaces y por eso se cumple trivialmente; debe interpretarse como formación de enlaces, no como crecimiento sostenido ni mantenimiento. No hubo crecimiento transitorio en 0/220 corridas.
- La captura indirecta de energía da resultados negativos o mixtos: no hay ventaja consistente de la carga mediada por materia libre ni de la carga en grupos enlazados frente a agrupamientos aleatorios equivalentes; la energía útil no se crea y no hay ruta calor→carga.
- El prototipo probabilístico conserva actividad basal y contabilidad exacta, pero no mejora la diversidad estructural observada (un único grupo/firma) y no se incorporó al motor; las reglas de la fase 15 siguen siendo la referencia.
- El seguimiento observacional usa emparejamiento por solapamiento de sitios y una marca de línea sembrada por semilla; la familia del tracker y los grupos de la línea pueden fragmentarse, y ninguno de los dos se interpreta como organismo ni como replicación. Los compartimentos no mostraron regiones interiores en la mediana de 96×96 en la matriz integrada.
- No se añadieron fases ni se modificó el formato de guardado; los 9 hashes de referencia deben permanecer idénticos.

## Fase 17: correcciones de fase 16 y prototipo C A–D (energía de enlace, afinidades direccionales, reservorio lento)

Esta fase primero corrige las limitaciones experimentales de la fase 16 y después compara en C headless las arquitecturas A (referencia tipo motor), B (energía de enlace como potencial con barrera de activación separada), C (afinidades direccionales con orientaciones discretas) y D (combinación de B y C). No se sustituyó el motor ni se añadió una fase nueva salvo el control opcional `LIFE_SUPPLY_FREE_ONLY = 65536` (`--supply-free-only`), que viaja en `phases` sin cambiar los formatos de guardado v1–v5 ni los 9 hashes de referencia.

### Correcciones de la fase 16

- **Suministro exclusivo a materia libre:** `LIFE_SUPPLY_FREE_ONLY` rechaza cualquier intento de entrega sobre un sitio con enlaces y lo cuenta en `supply_rejected_bonded` (nueva columna CSV al final; la identidad `supply_attempts = external_supply_units + supply_rejected_zone + supply_rejected_full + supply_rejected_ineligible + supply_rejected_bonded` se verifica en CLI y pruebas). `indirect_energy.py` añade `free_only_all` y `free_only_left` (7 condiciones × 5 semillas × 3 tamaños = 105 corridas) y mide por instantánea cuántos grupos enlazados contienen carga y el máximo/medio capturado, además de exigir que las condiciones free-only hayan rechazado al menos un sitio enlazado. La carga entregada solo a materia libre puede acabar dentro de estructuras únicamente si esa materia se enlaza después; la transferencia directa a estructuras queda como control separado. Resultados regenerados (105 corridas, `experiments/results/indirect_energy*.csv`; conservación, identidad de carga y energía útil no creciente 105/105, presupuesto 200 agotado 105/105): a 48×48 las condiciones free-only rechazan en mediana 92 (`free_only_all`) y 71 (`free_only_left`) intentos sobre sitios ya enlazados, y la carga en grupos enlazados tiene mediana final 2 y máximo medio por instantánea 10/15 (frente a 1 y 24 en `direct_all`, que sí puede suministrar a estructuras); la carga media en grupos a lo largo de las instantáneas es 4,29/5,14 en free-only frente a 7,00–9,57 en los controles directos, y el exceso frente al agrupamiento aleatorio equivalente sigue siendo negativo (−6,21 y −5,86), de modo que la captura posterior mediada por materia libre tampoco muestra ventaja robusta.
- **Crecimiento tras formación:** `integrated_matrix.py` y `observational_followup.py` calculan `sustained_bonded_growth`/`transient_bonded_growth` tomando como línea base el máximo hasta el tick `steps // 4` (tick 30 en la matriz de 120 pasos y tick 60 en el seguimiento de 240; se guardan `growth_warmup_tick`, `growth_baseline_bonded` y `growth_baseline_largest`) y exigiendo superación sostenida y final por encima de esa base; `sustained_bonded_growth_from_initial` se conserva solo como referencia histórica. Resultado regenerado: sigue marcando sostenido en 220/220 (matriz) y 30/30 (seguimiento) con transitorio 0, porque los sitios enlazados se acumulan monotónicamente tras la ventana y nunca vuelven a la línea base; el indicador ya no parte de tick 0 con 0 enlaces, pero debe leerse como acumulación de enlaces, no como crecimiento sostenido funcional ni mantenimiento.
- **Prototipo probabilístico con formación dinámica:** `prototype_probabilistic_kinetics.py` añade formación de enlaces entre partículas libres (tabla compacta de probabilidad por peso y peor clase de coordinación; paga el peso con calor o, si no basta, con carga) y ruptura de enlaces existentes (devuelve el peso al calor), además de las operaciones ya existentes. La auditoría por paso sigue comprobando energía total, valencia, compatibilidad y simetría; ahora aparecen múltiples grupos, firmas diversas, ciclos/puentes y recambio de enlaces. Resultados regenerados en `experiments/results/prototype_probabilistic_kinetics*.csv` (6 variantes × 10 semillas, 600 pasos): sin violaciones en 60/60 corridas; la variante `prob_context_accounted` deja de tener 1 grupo/1 firma y pasa a mediana de 16 grupos, 6 firmas, 87 formaciones y 76,5 rupturas de enlace, 167,5 aceptaciones no-reparto y actividad basal conservada, con 377 rechazos contextuales (suma). Las otras cinco variantes conservan la cadena única sembrada porque no incluyen formación de enlaces y mantienen 1 grupo/1 firma, por lo que la diversidad solo es comparable dentro de la variante nueva. La comparación sigue siendo de un prototipo abstracto y no justifica añadir una fase probabilística al motor.

### Prototipo C headless comparativo (`experiments/proto17/proto17.c`, `experiments/proto17_suite.py`)

Objetivo CMake `prototype17`, prueba `prototype17-check` y suite Python que ejecuta el binario real y añade el motor `life-sim` como referencia externa (densidad 450, calor 8, mutación 25; sus contadores no son idénticos a los del prototipo y no se mezclan en las medianas del prototipo). Todos los mundos del prototipo son cerrados, con reglas locales de coste acotado: un intento de formación/ruptura/rotación por sitio visitado en orden aleatorio, sin recorridos globales ni copia de plantillas. Los fixtures `ring`, `chain` y `branch` son controles positivos diseñados de la maquinaria de medición (se colocan como condición inicial con `--form 0 --break 0`) y se mantienen separados de las corridas espontáneas.

Contabilidad entera exacta: en A/C `total = internal + heat + charge + bond_energy + reservoir + sink_out`; en B/D `total = internal + heat + charge - bond_energy + reservoir + sink_out`. En B/D la formación baja el potencial y **libera** el peso del enlace como calor, mientras la ruptura exige ese mismo calor más el umbral de activación declarado aparte (`--barrier-form`, `--barrier-break`; el umbral es una condición local de disponibilidad, no una energía consumida). En A/C la formación paga el peso con calor (o carga) y la ruptura lo devuelve. El suministro es la única fuente externa y siempre resta del reservorio; el sumidero solo retira calor a una salida contabilizada; ninguna regla convierte calor disperso en carga útil. Cada corrida verifica balance exacto e identidad de carga (carga en sitios + carga gastada en enlaces = suministrado) en cada paso.

Escenarios y semillas (tamaños 24 y 48, densidad 300, calor inicial 4):

| Escenario | Pasos | Reservorio | Suministro | Sumidero |
|---|---:|---:|---|---|
| `reference` | 300 | 0 | — | — |
| `finite_slow` | 600 | 200 | 1 cada 4 ticks | 1 cada 8 ticks (zona derecha) |
| `no_sink` | 600 | 200 | 1 cada 4 ticks | 0 |
| `bonded_supply` | 600 | 200 | 1 cada 4 ticks, permite sitios enlazados | 1 cada 8 ticks |
| `equal_budget_fast` | 240 | 120 | 4 cada tick | 1 cada 4 ticks (cuota 60) |
| `equal_budget_slow` | 960 | 120 | 1 cada tick | 1 cada 16 ticks (cuota 60) |
| `long_reservoir` | 1200 | 400 | 1 cada 2 ticks | 1 cada 10 ticks |

```sh
python3 experiments/proto17_suite.py --prototype build-linux/prototype17 \
  --engine build-linux/life-sim --output experiments/results/proto17.csv \
  --summary experiments/results/proto17_summary.csv --seeds 1 2 3 4 5 \
  --sizes 24 48 --scenarios reference finite_slow equal_budget_fast \
  equal_budget_slow long_reservoir bonded_supply no_sink
python3 experiments/proto17_suite.py --prototype build-linux/prototype17 \
  --output experiments/results/proto17_confirm.csv \
  --summary experiments/results/proto17_confirm_summary.csv \
  --seeds 11 12 13 14 15 --sizes 24 48 --scenarios reference finite_slow \
  equal_budget_fast equal_budget_slow
python3 experiments/proto17_suite.py --prototype build-linux/prototype17 \
  --output experiments/results/proto17_fixtures.csv \
  --summary experiments/results/proto17_fixtures_summary.csv --seeds 1 \
  --sizes 24 --scenarios fixture_ring fixture_chain fixture_branch
```

Medianas de 5 semillas (semillas 1–5; confirmación independiente 11–15 en `proto17_confirm*.csv` con 160 corridas y 0 violaciones). 470 filas en `proto17.csv` (400 del prototipo + 70 del motor), 160 de confirmación y 12 de fixtures; **0 violaciones de energía y carga** en todas las corridas del prototipo y `--check` correcto en las del motor.

| Escenario | Tamaño | Modo | Grupos | Sitios enlaz. | Firmas | Ramif. | Carga en grupos | Suministrado | Sumidero |
|---|---:|---|---:|---:|---:|---:|---:|---:|---:|
| `reference` | 24 | A | 10 | 21 | 6 | 0 | 0 | 0 | 0 |
| `reference` | 24 | B | 38 | 88 | 20 | 0 | 0 | 0 | 0 |
| `reference` | 24 | C | 8 | 17 | 8 | 0 | 0 | 0 | 0 |
| `reference` | 24 | D | 32 | 70 | 29 | 0 | 0 | 0 | 0 |
| `reference` | 24 | motor | 92 | 197 | 11 | 0 | N/A | 0 | 0 |
| `reference` | 48 | A | 42 | 86 | 15 | 0 | 0 | 0 | 0 |
| `reference` | 48 | B | 140 | 320 | 36 | 1 | 0 | 0 | 0 |
| `reference` | 48 | C | 25 | 54 | 24 | 0 | 0 | 0 | 0 |
| `reference` | 48 | D | 106 | 242 | 84 | 1 | 0 | 0 | 0 |
| `reference` | 48 | motor | 356 | 783 | 18 | 0 | N/A | 0 | 0 |
| `finite_slow` | 48 | A | 38 | 77 | 14 | 0 | 0 | 41 | 9 |
| `finite_slow` | 48 | B | 143 | 334 | 40 | 0 | 3 | 26 | 8 |
| `finite_slow` | 48 | C | 26 | 54 | 25 | 0 | 0 | 34 | 9 |
| `finite_slow` | 48 | D | 136 | 319 | 102 | 4 | 7 | 27 | 9 |
| `long_reservoir` | 48 | A | 36 | 72 | 13 | 0 | 2 | 161 | 7 |
| `long_reservoir` | 48 | B | 144 | 333 | 39 | 1 | 10 | 94 | 13 |
| `long_reservoir` | 48 | C | 19 | 38 | 19 | 0 | 0 | 162 | 9 |
| `long_reservoir` | 48 | D | 152 | 361 | 112 | 4 | 21 | 99 | 14 |

Presupuestos iguales (techo de 120 unidades y cuota de sumidero 60) a 48×48: `equal_budget_fast` (240 ticks, 4/tick) y `equal_budget_slow` (960 ticks, 1/tick) agotan las 120 unidades en las 5 semillas en ambos modos y escenarios; el sumidero solo retira 4–7 unidades porque el calor disponible en la zona derecha es limitado. La entrega igual no produce más enlaces en el horizonte lento: D pasa de 226 a 341 sitios enlazados y 78 → 111 firmas, mientras B se mantiene ~308–333 y A cae de 94 a 57 (los enlaces se reciclan), y C ~59 → 40. La captura de carga en grupos es mayor en D (32 → 33) y B (28 → 18) que en A/C (1–2 / 0–2), coherente con que A/C gastan carga al formar enlaces y B/D la conservan; no se interpreta como captura eficiente ni metabolismo.

Persistencia, recambio y diversidad (mediana, `reference`/`long_reservoir` a 48×48): D tiene 84/112 firmas distintas frente a A 15/13, B 36/39 y C 24/19; el recambio de estado enlazado entre muestras es menor en B/D (785/349 y 756/484 cambios de sitio) que en A (1525/1251) y C (1134/910), y la fracción de sitios enlazados en la primera muestra que siguen enlazados al final (`persistence_x1000`) es 756–952‰ en B/D frente a 146–272‰ en A y 96–186‰ en C. En `bonded_supply` la carga en grupos sube a 21–26 en B/D y a 0–1 en A/C: permitir el suministro directo a estructuras aumenta la carga retenida dentro de ellas, por lo que ese control no debe confundirse con captura posterior mediada por materia libre. Los ciclos/bucles son raros (mediana 0; solo aparecen ramificaciones en B/D), y la mediana de `active_frames` es 12/12 en todos los modos: hay actividad continua de enlaces, no estabilidad pasiva. El crecimiento sostenido según la ventana post-formación se marca en 123/400 corridas del prototipo y el transitorio en 27/400, concentrado en B/D por acumulación progresiva de enlaces; no demuestra mantenimiento autónomo, crecimiento funcional ni replicación. Tiempo: el prototipo C ejecuta cientos de corridas en ~12 s en total; memoria estimada por corrida 24×24 ≈ 8 KiB y 48×48 ≈ 30 KiB (`memory_bytes` en el CSV).

Fixtures diseñados (`proto17_fixtures.csv`, 12 corridas, A–D, tamaño 24, semilla 1): anillo → 1 grupo/8 sitios/8 aristas/1 ciclo; cadena → 1/5/4/0; rama → 1/4/3/1 ramificado; todos con 0 violaciones y sin formación/ruptura durante la corrida. Confirman que la medición distingue cierres, cadenas y ramificaciones; no son evidencia de ensamblaje espontáneo.

Lectura honesta: B logra más sitios enlazados y persistencia porque la formación libera calor (un resultado mecánico trivial del potencial, no una capacidad funcional); C restringe los enlaces a afinidades compatibles por orientación, reduce agrupaciones y mantiene selectividad direccional; D combina la diversidad de configuraciones de C con la retención de carga de B, con menos enlaces que B pero más firmas que A/B/C y más carga dentro de grupos en horizontes largos y con suministro libre. Ninguna arquitectura muestra replicación, metabolismo autónomo, mantenimiento durante recambio, compartimentación ni ventaja adaptativa; **no se sustituye el motor** y las reglas B–D quedan como módulo experimental comparativo (`prototype17`) reutilizable para más horizontes y tamaños. Las 123 marcas de crecimiento sostenido deben leerse como acumulación local de enlaces en horizontes largos, no como crecimiento sostenido funcional.

### Límites de la fase 17

- El prototipo C es un modelo de rejilla cerrada con partículas inmóviles (las libres solo rotan su orientación), no el motor completo: no incluye transporte, difusión, reacciones libres, química D/carga interna, compartimentos ni copia estructural. La comparación con `life-sim` es externa y de contexto; sus tipos, densidades y contadores no son equivalentes.
- Las partículas direccionales tienen 4 orientaciones y 4 brazos con valores 0/1/2; la afinidad es `min(a,b)` si ambos brazos existen y la diferencia es ≤1, y el estado direccional solo lo usan C/D. No hay átomos reales, instrucciones celulares ni genética.
- El umbral de activación en B/D es una condición de disponibilidad de calor local, no una energía consumida; la energía de enlace se almacena como potencial negativo. La comparación de A (coste térmico del enlace) frente a B (liberación de calor) explica buena parte de la diferencia de número de enlaces y no debe leerse como superioridad funcional.
- Los escenarios de presupuesto igual usan techo de 120 unidades; en el mundo lento las 120 unidades se agotan porque hay intentos suficientes, pero el momento de entrega y la ocupación de sitios libres difieren; los sumideros solo retiran 4–7 unidades por disponibilidad local de calor. Los resultados son descriptivos con 5 semillas y confirmación independiente de 5 semillas en 24/48; faltan tamaños mayores, horizontes más largos y condiciones de borde.
- El indicador post-formación depende de la ventana (`steps // 4`); se publica junto a la línea base y no sustituye un criterio funcional de mantenimiento. Los fixtures son controles de medición, no experimentos de autoensamblaje.

## Fase 18: segundo motor dinámico y comparación funcional

### Auditoría del prototipo y correcciones incorporadas

- **Propiedades separadas:** el segundo motor expone banderas independientes `arms`, `affinity`, `arm_valence` y `potential`; los modos A–D son combinaciones nominales. El CLI permite aislar cada propiedad (`--no-arms`, `--no-affinity`, `--legacy-valence`, `--potential/--no-potential`). Resultado: en 36×36 y 5 semillas, `closed_D_no_arms` reproduce `closed_B` (83 grupos, 182 sitios enlazados, 16 firmas), de modo que los brazos direccionales explican la mayor diferencia. Quitar afinidad reduce los sitios enlazados de D (109→85 en cerrado; 107→95 con flujo) y las firmas (35→31; 36→34); usar valencia heredada cambia poco (109→114; 107→119). C sin afinidad pasa de 83→87 enlazados en cerrado y 74→83 con flujo. En estos horizontes la afinidad y la valencia tienen efectos modestos; el potencial y los brazos dominan.
- **Retención frente a utilización:** con flujo (36×36, 900 pasos, reservorio 240), A gasta 65 unidades de carga en enlaces y C 66 (de ~75–87 suministradas), mientras B gasta 0 en enlaces (2 en química, 16 en movimiento) y D 0 en enlaces (0 en química, 12 en movimiento). La carga en grupos es 21 (B) y 16 (D) frente a 1 (A) y 0 (C); la retención por unidad suministrada es 0,208 para D (y 0,208 gastada), frente a 0,859 gastada en C. Es decir, B/D retienen más energía en grupos porque no la gastan al formar enlaces: **retención pasiva no equivale a captación/uso**. La suma de carga retenida en grupos y gastada es menor en D que en C, y no se observa utilización funcional de esa carga más allá de movimiento de grupos y química.
- **Firmas comparables:** `alt_canonical_sig` normaliza traslación y las 4 rotaciones discretas (coordenadas, bits de enlace y orientación relativa), ordena las celdas y toma el hash mínimo. Las pruebas unitarias verifican que cadenas traducidas y rotadas comparten firma y que cambiar la composición la cambia. Esto sustituye a las firmas dependientes del recorrido del prototipo.
- **Ruptura inequívoca:** en B/D el receptor canónico necesita `peso + barrera` de calor a la vez y consume exactamente `peso`; la barrera es disponibilidad. En A/C se exige la barrera y se devuelve `peso`. `tests/test_alt.c` cubre ambos casos, el rechazo por barrera insuficiente y la conservación.
- **Auditoría estructural:** cada paso comprueba energía exacta, identidad de carga (incluida la carga gastada y la retirada por perturbación), estados vacíos limpios, orientación 0–3, carga ≤15, grados ≤ valencia, simetría de enlaces y compatibilidad de cada enlace. `alt_audit` se ejecuta en todas las corridas de los experimentos (`audit_ok=1` en 185/185 corridas del segundo motor).
- **Memoria:** `AltSite` son 8 bytes; para 64×64 el estado es ≈33 KiB y el espacio de trabajo ≈152 KiB (vistos, cola, ids, dos bitmaps de persistencia, buffer canónico de 5·n enteros y 4096 hashes), medido con `alt_memory_bytes`/`workspace_bytes` en el CSV. En la matriz funcional de 36×36 la memoria total medida es ~60 KiB. El buffer de grupo y el resto de espacios se preasignan y reutilizan.

### Arquitectura y mecanismos

El segundo motor vive en `include/alt.h` y `src/alt/`: `alt_energy.c` (tablas, potencial, valencias, brazos, auditoría), `alt.c` (estado, ciclo, RNG, perturbación, hash), `alt_rules.c` (enlaces, rotación, química local con reversión exacta), `alt_transport.c` (movimiento libre, traslación de grupos pagada, difusión térmica, compartición de carga, suministro/sumidero), `alt_metrics.c` (medición, firmas canónicas, muestreo, persistencia, memoria), `alt_save.c` (formato `ALT18`). `alt-sim` es la CLI headless y `alt-ui` la vista SDL3. El motor original no cambia.

Movimiento: partículas libres a huecos conservando tipo/orientación/carga/calor; rotación discreta de libres; traslación rígida de grupos enlazados con coste de 1 carga por sitio convertido en calor y rechazo completo ante colisión o falta de carga. Térmica: difusión local entre vecinos ocupados y compartición de 1 unidad de carga por enlace hacia el extremo con menos carga. Química: incorporación (A/B enlazado + libre complementario → C enlazado), liberación (C enlazado + hueco → A enlazado + B libre) e isomerización (C↔D con vecino libre C); cada transformación conserva masa/composición abstracta (`atom_a`, `atom_b`), respeta valencia/simetría/compatibilidad y contabiliza exactamente la diferencia de interna, enlace y carga (revierte si falta energía). Suministro solo a materia libre por defecto y sumidero contable.

### Diseño experimental

`experiments/alt_universe.py` ejecuta `alt-sim` y `life-sim`:

- **Aislamiento** (`isolate`): C/D con y sin afinidad, con y sin valencia de brazos, D sin brazos, sin química o sin transporte, en cerrado y con flujo.
- **Estabilidad pasiva** (`closed_*`, 500 pasos, sin reservorio ni sumidero): permite crecimiento pasivo de enlaces, química y movimiento, pero sin flujo externo.
- **Flujo** (`flow_*`, 900 pasos, reservorio 240, suministro 1/3 ticks, sumidero 1/6 ticks): captación, retención, gasto y transferencia; incluye `--allow-bonded-supply` como control (permite suministrar a sitios enlazados), y variantes sin movimiento de grupo, sin química, sin térmica o sin transporte.
- **Recuperación** (`flow_D_disturb`): perturbación en tick 450 que retira 80 intentos de materia (5–6 sitios efectivos), rompe enlaces simétricamente y contabiliza energía y carga retiradas; se compara el estado inmediatamente posterior con el final (ratio de sitios enlazados).
- **Configuración equivalente con y sin flujo:** `closed_long_D` (900 pasos, sin flujo) frente a `flow_D_equiv` (900 pasos, con flujo).
- **Motor original:** `orig_closed_legacy`, `orig_closed_bondprops` y `orig_open_bond_accounting` (36×36, presupuesto/contabilidad comparables) como referencia externa; sus contadores no son idénticos a los del segundo motor y no se mezclan en sus medianas.

### Resultados (semillas 1–5; 150 corridas principales, 30 grupos; confirmación independiente 21–25, 35 corridas)

Auditoría exacta `audit_ok=1` en las 185 corridas del segundo motor (150 principales: 135 alt + 15 original; 35 de confirmación, todas alt). Mediana de 5 semillas, 36×36, densidad 350:

| Condición | Grupos | Enlaz. | Firmas | Carga | Carga en grupos | Sumin. | Gasto enlaces/quím./mov. | Movim. libre | Grupos mov. | Química I/R/X |
|---|---:|---:|---:|---:|---:|---:|---|---:|---:|---|
| `closed_A` | 60 | 134 | 17 | 0 | 0 | 0 | 0/0/0 | 15691 | 0 | 208/259/80 |
| `closed_B` | 83 | 182 | 16 | 0 | 0 | 0 | 0/0/0 | 13801 | 0 | 297/332/58 |
| `closed_C` | 36 | 83 | 30 | 0 | 0 | 0 | 0/0/0 | 17668 | 0 | 96/108/70 |
| `closed_D` | 47 | 109 | 35 | 0 | 0 | 0 | 0/0/0 | 16904 | 0 | 151/168/100 |
| `closed_D_no_arms` | 83 | 182 | 16 | 0 | 0 | 0 | 0/0/0 | 13801 | 0 | 297/332/58 |
| `closed_D_no_affinity` | 38 | 85 | 31 | 0 | 0 | 0 | 0/0/0 | 17630 | 0 | 105/120/101 |
| `closed_D_legacy_valence` | 52 | 114 | 32 | 0 | 0 | 0 | 0/0/0 | 16839 | 0 | 131/153/93 |
| `closed_D_no_chem` | 41 | 96 | 34 | 0 | 0 | 0 | 0/0/0 | 17262 | 0 | 0/0/0 |
| `closed_D_no_transport` | 51 | 120 | 36 | 0 | 0 | 0 | 0/0/0 | 0 | 0 | 159/161/79 |
| `flow_A` | 62 | 141 | 16 | 8 | 1 | 75 | 65/1/0 | 28426 | 0 | 396/451/103 |
| `flow_B` | 103 | 225 | 18 | 48 | 21 | 68 | 0/2/16 | 24323 | 8 | 603/633/89 |
| `flow_C` | 33 | 74 | 27 | 11 | 0 | 85 | 66/0/0 | 32052 | 0 | 160/196/128 |
| `flow_D` | 51 | 107 | 36 | 69 | 16 | 83 | 0/0/12 | 30052 | 6 | 266/283/166 |
| `flow_D_allow_bonded` | 49 | 119 | 35 | 83 | 19 | 112 | 0/0/24 | 30038 | 12 | 273/295/188 |
| `flow_D_no_affinity` | 42 | 95 | 34 | 70 | 12 | 84 | 0/0/14 | 31160 | 7 | 215/232/160 |
| `flow_D_no_chem` | 50 | 116 | 37 | 71 | 14 | 83 | 0/0/12 | 29933 | 6 | 0/0/0 |
| `flow_D_no_group_move` | 53 | 123 | 35 | 85 | 23 | 85 | 0/0/0 | 30145 | 0 | 276/318/172 |
| `flow_D_no_transport` | 49 | 110 | 32 | 78 | 19 | 79 | 0/0/0 | 0 | 0 | 292/311/152 |
| `flow_D_no_thermal` | 103 | 318 | 74 | 41 | 23 | 45 | 0/1/6 | 18491 | 3 | 313/311/158 |
| `flow_D_disturb` | 41 | 92 | 31 | 63 | 16 | 86 | 0/0/19 | 30072 | 9 | 264/279/178 |
| `orig_closed_legacy` | 150 | 313 | 12 | 0 | 0 | 0 | — | — | — | — |
| `orig_open_bond_accounting` | 81 | 210 | 14 | 4 | 0 | 100 | — | — | — | — |

Hallazgos descriptivos:

- **Aislamiento:** D sin brazos es idéntico a B en cerrado; la afinidad y la valencia modulan poco en estos horizontes. Los ciclos son raros (mediana 0; aparecen en `flow_D_no_thermal` con mediana 2 y en `orig_open_bond_accounting` con 1), las ramificaciones son escasas.
- **Firmas:** D produce más firmas canónicas que A/B/C (35 en cerrado, 36 con flujo, 74 sin térmica; A 17/16, B 16/18, C 30/27). Es diversidad de configuraciones de composición/geometría, no complejidad funcional.
- **Retención≠utilización:** B y D retienen carga (48/69; 21/16 en grupos) porque no la gastan al enlazar, pero el gasto medido es bajo (2–16 en B, 12 en D) frente a A/C (65–66 en enlaces). Con `--allow-bonded-supply`, D sube la carga en grupos a 19 y el suministro a 112: el control confirma que parte de la retención depende de entregar carga a estructuras ya formadas.
- **Transporte:** los grupos se trasladan poco (0–12 eventos) porque cada miembro necesita carga y los destinos deben estar libres; las partículas libres realizan ~30k movimientos con flujo. Sin transporte no se pierden enlaces (110 vs 107), pero se elimina el movimiento y la captación asociada al traslado; la carga en grupos sube ligeramente (19 vs 16). No hay evidencia de que el movimiento aumente por sí solo la captación funcional en estos horizontes.
- **Térmica:** sin difusión térmica ni compartición, los enlaces se acumulan mucho más (318 enlazados, 103 grupos, 74 firmas, 2 ciclos) y baja el suministro efectivo (45 vs 83): la térmica y la compresión local de enlaces cambian radicalmente la estructura.
- **Química:** con flujo D realiza 266 incorporaciones, 283 liberaciones y 166 isomerizaciones; sin química conserva estructura similar (116 enlazados, 37 firmas) y no gasta carga en ella. La química no produce automáticamente propiedades nuevas; cambia composición y consume/devuelve energía de forma exacta.
- **Recuperación:** la perturbación retira 5–6 sitios y rompe enlaces; el cociente mediano `bonded_final / bonded_inmediato` es 1,00 (confirmación 1,03), es decir, se vuelve al nivel previo de enlaces en 450 pasos. No se observa crecimiento por encima de la línea previa ni memoria de la forma perdida.
- **Configuración equivalente con y sin flujo:** con flujo hay más carga (69), más suministro (83) y más química/isomerización (266/283/166 vs 151/168/100), pero menos sitios enlazados que en cerrado a 500 pasos (107 vs 109) y similar a 900 pasos en cerrado (`closed_long_D`: 114 enlazados, 50 grupos, 32 firmas, 270/296/172 operaciones). El flujo añade carga y actividad química, no un crecimiento sostenido demostrable.
- **Comparación con el motor original:** en 36×36 el motor original (legacy) forma más enlaces (313) con 150 grupos; con contabilidad de enlace y suministro libre forma 210 enlaces y 81 grupos. El segundo motor forma menos enlaces en D (107–114) pero mantiene movimiento libre, química, isomerización, firmas canónicas, potencial exacto y movimiento de grupos pagado; sus contadores no son directamente equiparables.
- **Confirmación independiente (semillas 21–25):** `closed_D` 49 grupos/121 enlazados/34 firmas; `flow_C` 33/74/26, carga en grupos 1, gasto/suministrado 0,859; `flow_D` 57/128/38, carga en grupos 20, gasto 0,208 y retención en grupos 0,208; `flow_D_no_affinity` 38/91/32; `flow_D_no_chem` 51/129/41; `flow_D_no_transport` 50/117/35; `flow_D_disturb` ratio 1,033. Cualitativamente consistente con las semillas principales.
- **Rendimiento (64×64, 500 pasos, D con presupuesto 240):** auditoría por paso completa 0,147 s (295 µs/paso), sin auditoría por paso 0,116 s (231 µs/paso), sin muestreo 0,144 s, sin auditoría ni muestreo 0,113 s; referencia headless del motor original 0,119 s (238 µs/paso). Memoria: 189 184 bytes totales, de los cuales 155 712 son espacio de trabajo. La auditoría por paso cuesta ~20–27% en este caso; el muestreo periódico cada 25 pasos es pequeño. Las cifras son de una máquina y un caso, no un benchmark exhaustivo.

### Límites de la fase 18

- El segundo motor es una rejilla cerrada de partículas con 4 orientaciones discretas y brazos 0/1/2; sin átomos reales, células, genes ni instrucciones de organismos.
- El movimiento de grupos es rígido y conserva los enlaces; no hay difusión de partículas enlazadas ni rotación de grupos. Las colisiones rechazan el movimiento completo.
- La química se limita a tres transformaciones locales (incorporación, liberación, isomerización); no modela reacciones libres generales ni formación de nuevas configuraciones dirigidas.
- La barrera de activación es una condición de disponibilidad de calor, no una energía consumida; el potencial se representa como energía negativa de enlace. El modo no-potencial devuelve el peso al romper, lo que explica buena parte de las diferencias de enlaces con A/C.
- Los resultados usan 36×36, 500–900 pasos y 5 semillas (+5 de confirmación). La diversidad de firmas, la recuperación y la retención no demuestran metabolismo autónomo, compartimentación, replicación, evolución ni ventaja adaptativa. El flujo añade actividad, no crecimiento sostenido comprobado.
- Las pruebas gráficas se ejecutan en Xvfb con `SDL_VIDEODRIVER=x11` y `WAYLAND_DISPLAY` eliminado; la primera versión de la prueba no forzaba el backend y SDL3 abrió una ventana Wayland en el escritorio del usuario. El fallo está corregido en `tests/test_alt_ui.sh` y documentado; no se abrieron más ventanas fuera del aislamiento.

## Fase 19: auditoría, energía química, captación A/B/C y dinámica de estructuras

`experiments/alt_phase19.py` ejecuta `alt-sim` con auditoría por paso (`--check`) y resume medianas de 5 semillas; todos los CSV están en `experiments/results/alt_phase19_*.csv`. Las pruebas controladas usan el escenario 5 (`captura controlada`, 20×20, 160 pasos, presupuesto 120) y las dispersas usan mundos D 36×36, 600 pasos, densidad 350, presupuesto 240.

### Captación controlada y dispersa (medianas de 5 semillas; `audit_ok=1` en 30/30)

| Condición | Ocup. | Grupos | Enlaz. | Activos | E. quím. | Carga | Carga en grupos | Reservorio final | Suministrado | Excitaciones | E. excitación | Carga desde quím. | Carga a quím. | Relax | Transf. | Rechazo enlaz. |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Controlado A (carga directa, incluye enlazados) | 41 | 4 | 9 | 4 | 11 | 82 | 18 | 0 | 120 | 0 | 0 | 19 | 57 | 15 | 3 | 0 |
| Controlado B (carga solo a libres) | 40 | 4 | 8 | 5 | 12 | 81 | 17 | 7 | 113 | 0 | 0 | 13 | 46 | 11 | 2 | 36 |
| Controlado C (excitación externa) | 42 | 4 | 8 | 3 | 7 | 40 | 9 | 0 | 0 | 51 | 120 | 55 | 16 | 38 | 16 | 17 |
| Disperso A | 396 | 46 | 106 | 0 | 0 | 53 | 15 | 178 | 62 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| Disperso B | 386 | 42 | 101 | 0 | 0 | 43 | 13 | 188 | 52 | 0 | 0 | 0 | 0 | 0 | 0 | 11 |
| Disperso C | 390 | 46 | 118 | 4 | 11 | 44 | 9 | 116 | 0 | 48 | 124 | 45 | 0 | 32 | 16 | 13 |

Hallazgos: en el escenario controlado C no hay carga directa (`suministrado=0`), el reservorio se gasta en excitar 51 partículas (120 unidades de energía) y se rechazan 17 intentos sobre enlazados y 20 sobre activos y el estado activo se aprovecha después en 38 relajaciones y 16 transferencias, produciendo 55 unidades de carga desde química; B rechaza 36 intentos sobre sitios enlazados y A no rechaza ninguno, como corresponde a cada modo. En mundos dispersos el efecto de C es pequeño (4 sitios activos, 11 de energía química) y consume el reservorio más rápido (116 restantes frente a 178–188); no hay ventaja de captación ni metabolismo. La excitación externa gasta `excitation_energy` (unidades) y `excitation_supplied` cuenta eventos aceptados; el exceso sobre la energía almacenada se disipa como calor y nunca se registra como carga.

### Escenarios e historial (medianas de 5 semillas; `audit_ok=1` en todas)

- Escenarios 0–5 a 400 pasos: 0 `disperso` (631 ocupados, 154 enlazados, actividad de reorientación/pivot), 1 `energia quimica` (5 activos, E. quím. 14, 62 excitaciones, 76 carga desde química, 67 relax, 6 transferencias), 2 `renovacion` (29 ocupados, 8 carga, 36 reorientaciones, 11 pivots), 3 `flujo disperso` (717 ocupados, 176 enlazados, 189 carga, 213 suministrados, 572 reorientaciones), 4 `recuperacion` (16 ocupados, 2 enlazados, 4 carga) y 5 `captura controlada` (37 ocupados, 2 grupos, 21 carga, 24 suministrados). Todos con `audit_ok=1` y rechazos contabilizados.
- Historial en escenarios 2 y 4 con horizontes 0/100/200/300/400 y perturbación en tick 150 (30 intentos): la ocupación y los enlaces se renuevan con el suministro; la perturbación retira 1 sitio efectivo y una energía neta de 15 en escenario 2; tras ella los enlaces vuelven al nivel previo (4→6→5/4 en escenario 2, 2 en escenario 4) sin superar la línea base ni mostrar memoria de forma. La auditoría es correcta en las 100 corridas del bloque de historial.
- `disturbance_out` usa signo (`int64_t`): positivo si exporta energía y negativo si importa trabajo; el balance de átomos A/B retirados se comprueba en la auditoría y en las pruebas unitarias.

### Perfil fase 19 (64×64, 350 ‰, 500 pasos, 2 repeticiones; `experiments/results/alt_phase19_profile.csv`)

| Caso | µs/paso | Memoria total | Workspace | `audit_ok` |
|---|---:|---:|---:|---:|
| `full_audit` | 650.9 | 189 344 | 155 712 | 1 |
| `no_step_audit` | 430.5 | 189 344 | 155 712 | 1 |
| `no_chem` | 423.6 | 189 344 | 155 712 | 1 |
| `no_struct` | 478.9 | 189 344 | 155 712 | 1 |
| `no_thermal` | 301.2 | 189 344 | 155 712 | 1 |
| `no_transport` | 292.4 | 189 344 | 155 712 | 1 |
| `minimal` | 144.3 | 189 344 | 155 712 | 1 |

El perfil se generó tras sustituir el balance global de la química por balances locales (`settle_energy`/`rest_contrib`), que redujeron la química de ~625 a ~52 µs/fase en la medición anterior. Las cifras varían con la carga de la máquina y no son un benchmark exhaustivo.

### Límites de la fase 19

- Demostración controlada ≠ emergencia: en mundos dispersos la captación C apenas produce estado activo y química; los resultados son exploratorios con 5 semillas y horizontes de 160–600 pasos.
- El estado químico elevado, la catálisis abstracta, la reorientación/pivot y la transferencia parcial son abstracciones locales; no modelan células, ADN, membranas, metabolismo ni supervivencia.
- El perfil y los experimentos se ejecutaron en una máquina y un caso; los contadores de química y excitación son instrumentación de tiempo de ejecución (no entran en el guardado salvo en hash de runtime según diseño).
- La lectura de guardados ALT18 v1 se limita a la fase 18 y exige tamaños exactos; los guardados v2 actuales no son leídos por versiones antiguas.

## Fase 20: captación equivalente A/B/C, controles de mecanismo y universos dispersos

`experiments/alt_phase20.py` ejecuta 90 corridas de `alt-sim` (5 semillas por condición) con `--check --observe`; resultados en `experiments/results/alt_phase20_{capture,controls,dispersed}.csv` y sus `*_summary.csv`. Todas las corridas tienen `audit_ok=1`.

### Captación A/B/C con energía efectivamente equivalente

Presupuestos iniciales iguales (120 controlado, 240 disperso) y techo igual de energía externa efectivamente entregada (`--supply-limit` 120/240) con `--active-cost 3` para que cada excitación cueste exactamente 3 y el límite se alcance sin exceso. `external_equals_requested=1` y `reservorio_initial - reservorio_final == supplied + excitation_energy` en 30/30 corridas.

| Condición (mediana 5 semillas) | E. externa | Carga | Calor | Potencial | Carga en grupo | Quím. generada | Carga a grupos | Carga usada | Sumidero | Relax | Transf. | Form./Rotura enlaces |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Controlado A (carga directa, incluye enlazados) | 120 | 54 | 474 | 6 | 94 | 33 | 94 | 88 | 0 | 25 | 9 | 180/189 |
| Controlado B (carga solo a libres) | 120 | 54 | 469 | 2 | 67 | 32 | 67 | 89 | 0 | 28 | 5 | 168/178 |
| Controlado C (excitación externa) | 120 | 34 | 493 | 5 | 39 | 43 | 39 | 9 | 0 | 35 | 9 | 179/192 |
| Disperso A | 240 | 97 | 1057 | 72 | 398 | 2 | 398 | 143 | 24 | 2 | 1 | 4468/4409 |
| Disperso B | 240 | 107 | 1066 | 78 | 424 | 2 | 424 | 134 | 23 | 1 | 0 | 4416/4351 |
| Disperso C | 240 | 58 | 1094 | 65 | 186 | 80 | 186 | 22 | 24 | 52 | 28 | 4468/4412 |

Lectura: con energía externa idéntica, A/B/C difieren en cómo la almacenan y transforman, no en la cantidad captada. En el fixture controlado los enlaces se forman y rompen masivamente (~170–190 eventos) y la relajación química ocurre en los tres modos: no se puede atribuir toda la actividad química o estructural a la captación. C convierte más energía a través de química (relajación/transferencia/carga generada 43 frente a 33/32) pero termina con menos carga almacenada (34 frente a 54/54) y similar potencial; en disperso C también produce más química (52 relax, 28 transferencias, 80 carga generada) a costa de menor carga almacenada (58 frente a 97/107), con los mismos grupos (44/42/44) y sin ventaja de captación. La carga usada se separa de la transferida y de la generada; el sumidero contabiliza la disipación térmica externa.

### Controles de mecanismo 6–12 (diseñados; no aparición espontánea)

| Escenario | Qué controla | Ocup. | Grupos | Mayor | Enlaz. | Observador (inicial→final; nuevas; fragmentos/modificadas/originales; recambio) |
|---|---|---:|---:|---:|---:|---|
| 6 demo ensamblaje | cadena sembrada + pares mal orientados | 11 | 1 | 6 | 6 | 1→1; nuevas 0; 0/1/0; recambio 0 |
| 7 sin semilla | mismo entorno sin enlace inicial | 11 | 1 | 6 | 6 | 0→1; nuevas 1 independiente; 0/0/0 |
| 8 geometría alterna | misma composición, dos dímeros | 12 | 2 | 2 | 4 | 2→2; nuevas 0; 1 fragmento/0/1 original |
| 9 sin afinidad | solo geometría de brazos (3↔3 acepta) | 12 | 2 | 6 | 8 | 1→2; nuevas 1 independiente; 0/1/0 |
| 10 sin flujo | sin suministro ni sumidero | 11 | 1 | 6 | 6 | 1→1; nuevas 0; 0/1/0 |
| 11 sin catálisis | catálisis desactivada | 11 | 1 | 6 | 6 | 1→1; nuevas 0; 0/1/0 |
| 12 formación independiente | materia A/B dispersa sin semilla | 628 | 169 | 4 | 360 | 0→169; nuevas 169 independientes; 0/0/0 |

Los controles 6 y 7 convergen a la misma configuración local porque el fixture está diseñado para permitirlo; esto muestra que las reglas locales de enlace pueden ensamblar desde cero en ese entorno acotado, no que aparezca orden en un universo abierto. El escenario 8 conserva la geometría alternativa y el 9 muestra que desactivar afinidad permite enlaces que la selectividad química rechaza. El 12 forma agregados pequeños (mayor tamaño 4) sin semilla: `obs_new_related=0`, todos independientes y sin fragmentos porque no hay estructura inicial de comparación.

### Universos inicialmente dispersos (sin semilla ni copia estructural programada)

36×36, 900 pasos, densidad 350, presupuesto/límite 240, 5 semillas; no existe en el motor ninguna operación de copia global ni replicación programada. El observador mide equivalencia traslación/rotación, similitud parcial, composición, relación con estructuras iniciales, fragmentos y recambio.

| Condición | E. externa | Ocup. | Grupos | Mayor | Enlaz. | Carga | Sumidero | Relax | Transf. | Carga quím. | Nuevas / indep. / rel. | Recambio |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|---:|
| Disperso fase 20 (selectiva+alineación+catálisis) | 240 | 423 | 48 | 3 | 99 | 168 | 22 | 10 | 1 | 12 | 48 / 48 / 0 | 222 |
| Base sin selectividad | 240 | 387 | 42 | 7 | 99 | 107 | 23 | 1 | 0 | 2 | 42 / 42 / 0 | 317 |
| Sin afinidad | 240 | 405 | 13 | 2 | 28 | 150 | 28 | 3 | 0 | 3 | 13 / 13 / 0 | 155 |
| Sin catálisis | 240 | 414 | 54 | 3 | 114 | 159 | 26 | 10 | 0 | 10 | 54 / 54 / 0 | 214 |
| Sin flujo energético | 0 | 426 | 59 | 3 | 122 | 0 | 0 | 0 | 0 | 0 | 59 / 59 / 0 | 238 |

Resultado negativo/débil: en estos horizontes y tamaños los mecanismos de fase 20 no aumentan de forma marcada el tamaño de los grupos ni producen estructuras relacionadas con una configuración previa (`obs_new_related=0` en todas las condiciones; sin estructura inicial el observador clasifica los agregados como independientes, no como descendencia). La selectividad reduce el número de enlaces frente a la base y la falta de afinidad los reduce aún más; sin flujo sigue habiendo formación/ruptura local de enlaces pequeños, pero sin carga ni química activa. El recambio alto refleja componentes que se deshacen y reforman con la misma firma en celdas distintas, no herencia ni mantenimiento. La similitud parcial máxima de 100 corresponde a pares de componentes pequeñas equivalentes dentro de la misma instantánea, no a copias de una plantilla. No se declara replicación, herencia, evolución, metabolismo ni vida.

### Límites de la fase 20

- Los escenarios 6–12 son fixtures locales con transporte desactivado; sirven para aislar reglas, no para extrapolar emergencia en universos abiertos.
- El observador tiene coste cuadrático en el número de componentes y similitud parcial acotada a componentes de hasta 48 sitios (para mayores usa una cota de composición ×0,25); las comparaciones de similitud parcial se limitan a composiciones con similitud ≥0,8.
- La captación equivalente usa un coste uniforme de excitación de 3 (`--active-cost 3`); otras políticas de coste pueden cambiar el reparto entre química y calor aunque la energía externa total sea la misma.
- Los resultados usan 5 semillas, 36×36/24×24 y horizontes de 400–900 pasos; la ausencia de estructuras relacionadas o de ventaja es un resultado para este régimen y no una prueba general.
- `ALT18` v3 solo es legible por esta versión; la lectura de v1/v2 se prueba con fixtures exactos y extensiones de fase 20 inertes.


## Fase 21: química ramificada, seguimiento temporal y evaluación arquitectónica

`experiments/alt_phase21.py` ejecuta el bloque de experimentos de fase 21 con `--check`; los resultados están en `experiments/results/alt_phase21_{graphs,chemistry,dynamic*,functional*,observer}.csv`. Todas las corridas tienen `audit_ok=1`.

### Posibilidades por grafo y conjunto químico

Enumeración exhaustiva de grafos simples etiquetados conexos de 2–5 vértices (`alt_phase21_graphs.csv`):

| Valencia máxima | n=4 conexos | n=4 ramificados (grado ≥3) | n=5 conexos | n=5 ramificados |
|---|---:|---:|---:|---:|
| 2 (selectiva fase 20) | 38 | 0 | 728 | 0 |
| 4 (ramificada fase 21) | 38 | 23 | 728 | 632 |

Con valencia 2 solo existen caminos y ciclos (n=5: 60 caminos etiquetados con 4 aristas y 12 ciclos de 5 vértices). Con la tabla ramificada aparecen árboles y ciclos con grado 3 y 4; n=5 tiene 60 grafos de 4 aristas con grado 3, 5 con grado 4 y hasta 1 grafo completo de grado 4. La tabla química (`alt_phase21_chemistry.csv`) tiene A={N,E,S:1} valencia 3, B={N,E:3,S:2} valencia 3, C={N:1,E:3} valencia 2 y D={N:1,E:3,S:2,W:2} valencia 4; las afinidades complementarias son `1↔3` (peso 3) y `2↔2` (peso 1). Esto muestra posibilidades topológicas y límites algebraicos, no comportamientos funcionales.

### Autoensamblaje dinámico (escenarios 13/14)

5 semillas, 24×24, 120 pasos; ambos usan la misma configuración ramificada con suministro/sumidero y la misma distribución de materia, salvo que 13 parte de una estrella D preformada y 14 sin enlaces iniciales. Medianas (`alt_phase21_dynamic_summary.csv`):

| Escenario | Grupos | Mayor | Enlazados | Aristas | Grado máx. | Ciclos | Creadas / terminadas / activas | Conservadas | Crecidas / perdidas | Fragmentadas / fusionadas | Rel. tardías / indep. | Procedencia heredada / nueva |
|---|---:|---:|---:|---:|---:|---:|---|---:|---|---|---|---|
| 13 estrella preformada | 8 | 9 | 28 | 21 | 4 | 1 | 9 / 0 / 8 | 670 | 10 / 2 | 0 / 0 | 3 / 5 | 2442 / 7 |
| 14 sin semilla | 8 | 8 | 28 | 21 | 3 | 1 | 10 / 2 / 8 | 630 | 10 / 2 | 0 / 1 | 5 / 6 | 2164 / 2 |

Ambos llegan a totales globales similares porque la materia libre circundante forma agregados comparables; la estrella preformada se conserva sin terminaciones en mediana y el caso sin semilla también ensambla ramificaciones de grado 3. El observador detecta relaciones entre estructuras aparecidas después del inicio (`track_new_related_later` 3 y 5) sin confundirlas con descendencia. Son controles de mecanismo diseñados, no origen espontáneo en universo abierto.

### Comparación funcional estrella vs cadena (escenarios 15/16)

5 semillas, 24×24, 120 pasos, con 120 sitios libres idénticos alrededor de la configuración central. Al inicio ambos tienen 125 ocupados, 5 enlazados, 4 aristas, energía total 900 (interna 350, calor 258, potencial 8) y la misma composición; la estrella tiene grado máximo 4 y la cadena 2. Medianas a 120 pasos (`alt_phase21_functional_summary.csv`):

| Configuración | Enlazados | Aristas | Grado máx. | Interna / calor / carga | Potencial | Excitación | Relax | Form. / rupt. | Incorp. / liber. / interc. / transf. | Conservadas | Terminadas | Vida máx. | Regiones encerradas |
|---|---:|---:|---:|---|---:|---:|---:|---|---|---:|---:|---:|---:|
| Estrella ramificada | 5 | 4 | 4 | 350 / 269 / 8 | 8 | 25 | 8 | 3 / 4 | 0 / 0 / 0 / 0 | 109 | 0 | 120 | 73 |
| Cadena lineal | 5 | 4 | 2 | 350 / 272 / 9 | 8 | 32 | 9 | 2 / 2 | 0 / 0 / 0 / 0 | 125 | 3 | 75 | 73 |

No aparecen captación, transferencia ni intercambio en ninguna de las dos configuraciones en este horizonte; ambas conservan 5 sitios enlazados, con diferencias pequeñas en excitación/carga/relajación y en la supervivencia de la identidad (la cadena muestra terminadas porque la conservación se mide por solapamiento, no por descendencia). Las regiones encerradas (73) provienen de la misma materia libre del anillo en ambos casos, no de compartimentación de la estrella. No se interpreta tamaño, grado ni diversidad como ventaja funcional.

### Observador: coste, memoria y no interferencia

40 pasos, semilla 9, densidad 350‰, modo D ramificado (`alt_phase21_observer.csv`):

| Tamaño | Física sola | Con observador | Con observador + IDs | Memoria observador | Actualizaciones | Comparaciones firma / geometría | Hash idéntico |
|---|---:|---:|---:|---:|---:|---|---|
| 64×64 | 0,019 s | 0,034 s | 0,039 s | 298 574 B | 41 | 191 293 / 28 477 | sí (3/3) |
| 128×128 | 0,068 s | 0,190 s | 0,202 s | 501 920 B | 41 | 2 483 608 / 361 958 | sí (3/3) |
| 256×256 | 0,339 s | 1,728 s | 1,762 s | 1 312 754 B | 41 | 41 491 987 / 5 802 167 | sí (3/3) |

Los hashes son idénticos con física sola, observador y observador con IDs en 9/9 corridas; la física sin observador no cambia. El coste del observador crece con el número de componentes (2082 grupos en 256×256) y sigue siendo mayor que la física, aunque los índices por firma y la poda geométrica reducen las comparaciones y evitan asignaciones por comparación.

### Límites de la fase 21

- La enumeración de grafos demuestra posibilidades con valencia máxima 2 vs 4, no que la química ramificada produzca ventaja funcional, replicación, metabolismo, compartimentación ni vida.
- Los escenarios 13–16 son fixtures diseñados con 5 semillas, 24×24 y 120 pasos; las diferencias observadas son exploratorias y la materia libre circundante domina parte de los agregados y de las regiones encerradas.
- El observador usa solapamiento de células e identidades observacionales: un desplazamiento sin solapamiento solo se reconoce con firma idéntica y transformación rígida; una configuración que se deshace y reforma en celdas distintas puede parecer conservada o nueva según el caso, y nunca se cuenta como descendencia. El historial está acotado a 2048 clases y la similitud parcial a componentes de ≤48 sitios.
- El seguimiento CLI actualiza en cada paso con `--observe`, por lo que el coste en 256×256 es ~5× la física sola; con observador desactivado no hay sobrecoste. `ALT18` v4 conserva v1/v2/v3; los guardados antiguos no llevan el flag ramificado y se cargan con `branched=false`.

## Fase 22: configuraciones realizables, trazabilidad exacta, buscador y decisión arquitectónica

`experiments/alt_phase22.py` ejecuta el bloque completo en ~15 s con presupuesto fijo y reproducible (`alt-sim` y `alt-search`); los resultados están en `experiments/results/alt_phase22_{graphs,census,evaluate,evaluate_summary,assemble,assemble_summary,observer,trace}.csv`. Todas las corridas tienen `audit_ok=1`. La evaluación se realiza solo desde el instrumento externo: el motor no contiene aptitud, recompensa ni leyes nuevas.

### Grafos abstractos vs configuraciones realizables

La enumeración exhaustiva de grafos simples etiquetados conexos (`alt_phase22_graphs.csv`) separa por primera vez el total conexo de los que satisfacen cada límite de valencia, corrigiendo la tabla de fase 21:

| n | Grafos etiquetados | Conexos totales | Conexos con valencia ≤2 | Conexos con valencia ≤3 | Conexos con valencia ≤4 | Conexos con grado ≥3 (sin límite 4) |
|---:|---:|---:|---:|---:|---:|---:|
| 2 | 2 | 1 | 1 | 1 | 1 | 0 |
| 3 | 8 | 4 | 4 | 4 | 4 | 0 |
| 4 | 64 | 38 | 15 | 38 | 38 | 23 |
| 5 | 1 024 | 728 | 72 | 472 | 728 | 656 |

Por tanto, con valencia máxima 2 se rechazan 23 de los 38 grafos conexos de 4 vértices y 656 de los 728 de 5 vértices; la fase 21 reportaba 38/728 como si fueran válidos bajo valencia 2. Con la tabla ramificada real (valencia máxima 4) todos los grafos abstractos de hasta 5 vértices son admisibles, pero no todos son realizables en la cuadrícula con orientaciones y afinidades concretas.

El censo realizable (`alt-search census`, `alt_phase22_census.csv`) enumera configuraciones conectadas sobre cuadrícula 2D (vecindad ortogonal, una partícula por celda, orientación discreta, subconjuntos de enlaces con peso no nulo y valencia real), reducidas por traslación y las 4 rotaciones (no por reflexión):

| n | Selectiva (fase 20) | Ramificada | Ramificada grado máx. 2 | Grado máx. 3 | Grado máx. 4 |
|---:|---:|---:|---:|---:|---:|
| 2 | 7 | 26 | 0 | 0 | 0 |
| 3 | 8 | 206 | 206 | 0 | 0 |
| 4 | 11 | 2 162 | 1 822 | 340 | 0 |
| 5 | 12 | 23 745 | 13 996 | 9 569 | 180 |

La tabla selectiva solo produce caminos y ciclos (12 configuraciones en 5 sitios, todas de grado 2); la ramificada multiplica el espacio realizable por ~2 000 en 5 sitios y hace posibles 9 569 configuraciones de grado 3 y 180 de grado 4. Esto mide expresividad estructural, no función.

### Evaluación funcional con controles equivalentes

`alt-search evaluate` fija 8 candidatos del censo ramificado por condición (estratificados por clase geometría: grado máximo, aristas y ciclos) en mundos 24×24 con la misma composición, tamaño, energía total por semilla y el mismo anillo de materia libre (`alt_phase22_evaluate_summary.csv`; 104 corridas, 120 pasos):

| Condición | Semillas | Candidatos | Presencia final del candidato | Ventaja de grado ≥3 frente a grado ≤2 (medianas de medianas) |
|---|---:|---:|---:|---|
| D, flujo+excitación, 500‰ | 3 | 8 | 0/24 corridas | Mayor 7,0 vs 6,0; enlazados 62 vs 54; carga en grupos 5 vs 4; incorporación 4 vs 4; relaciones tardías 18 vs 18 |
| D, flujo+excitación, 250‰ | 3 | 8 | 2/24 corridas | Mayor 5,0 vs 5,0; enlazados 20 vs 19; carga en grupos 2 vs 4; incorporación 1 vs 1; relaciones tardías 3 vs 6 |
| D, flujo+excitación, 500‰, perturbación (t=60, 3 sitios) | 3 | 8 | 1/24 corridas | Mayor 7,0 vs 6,0; enlazados 62 vs 52; carga en grupos 5 vs 4; incorporación 4 vs 4; relaciones tardías 18 vs 18 |
| D, sin flujo, 500‰ | 2 | 8 | 1/16 corridas | Mayor 6,5 vs 6,0; enlazados 47 vs 49,5; carga en grupos 0 vs 0; incorporación 4,5 vs 2,5; relaciones tardías 9,5 vs 16,5 |
| CDDDD, flujo+excitación, 500‰ | 2 | 8 | 3/16 corridas | Mayor 6,0 vs 6,5; enlazados 54 vs 51,5; carga en grupos 8 vs 8; incorporación 4,5 vs 3,0; liberación 9,5 vs 7,5; relaciones tardías 15,5 vs 16,0 |

No emerge un candidato con superioridad funcional sólida: las diferencias entre configuraciones ramificadas y cadenas son pequeñas, se solapan entre condiciones y no se reproducen de forma consistente; la presencia final del candidato exacto es aislada (7/104 corridas) y no se concentra en una geometría. La perturbación y la ausencia de flujo no revelan recuperación ni captación ventajosa atribuible a la geometría. En todas las condiciones la energía total final es idéntica entre candidatos para cada semilla y la auditoría es exacta.

### Autoensamblaje desde materia dispersa

`alt-search assemble` (24×24, 120 pasos; `alt_phase22_assemble_summary.csv`; todas `audit_ok=1`) compara materia mixta o A/B sin semilla, con una configuración D preformada como semilla local (con y sin enlaces previos) y a dos densidades:

| Condición | Semillas | Grupos | Mayor | Enlazados | Sitios ramificados | Presencia final del candidato | Estructuras observadas inicio → final | Relaciones tardías |
|---|---:|---:|---:|---:|---:|---:|---|---:|
| Mixta 350‰ sin semilla | 3 | 42 | 8 | 135 | 30 | 0/3 | 0 → 42 | 68 |
| Mixta 350‰ con semilla | 3 | 48 | 9 | 152 | 24 | 0/3 | 1 → 48 | 55 |
| Mixta 350‰ con semilla sin enlaces previos | 3 | 46 | 7 | 148 | 26 | 0/3 | 0 → 46 | 71 |
| A/B 350‰ sin semilla | 2 | 38,5 | 6,5 | 106 | 12 | 0/2 | 0 → 38,5 | 54 |
| Mixta 500‰ con semilla | 3 | 69 | 10 | 234 | 69 | 0/3 | 1 → 69 | 131 |

La semilla local aumenta ligeramente el tamaño máximo y los enlazados a 350‰, pero la materia circundante domina los agregados, el candidato objetivo no reaparece al final en ninguna corrida y no hay favorecimiento local de estructuras relacionadas que se distinga del ensamblaje espontáneo de agregados pequeños. Con reglas actuales no hay evidencia de autoensamblaje dirigido.

### Observador: segmentación temporal y coste

`alt_phase22_observer.csv` (40 pasos, semilla 9, densidad 350‰, modo D ramificado, `audit_ok=1`):

| Tamaño | Física sola | Observador cada paso | Observador cada 5 pasos | Memoria observador | Hash idéntico |
|---|---:|---:|---:|---:|---|
| 64×64 | 0,015 s | 0,028 s | 0,018 s | 298 612 B | sí (4/4) |
| 128×128 | 0,055 s | 0,158 s | 0,078 s | 502 606 B | sí (4/4) |
| 256×256 | 0,229 s | 1,395 s | 0,504 s | 1 312 732 B | sí (4/4) |

El observador cada paso cuesta ~6× la física sola en 256×256; muestrear cada 5 pasos lo reduce a ~2,2× con el mismo hash. En este mundo activo `obs_skipped_updates` es 0 porque la estructura cambia cada paso; la omisión por hash estructural (probada en `test_observer_change_skipping`) solo ahorra extracciones en mundos sin cambio. `--save`/`--load` permiten correr sin observador y analizar después la instantánea de forma reproducible; la traza y el observador no afectan al estado guardado.

### Trazabilidad exacta y no interferencia

`alt_phase22_trace.csv` compara cada caso con/sin `--trace`:

| Caso | Hash igual | Auditoría elemental | Eventos | Fusiones / fragmentaciones | Catálisis | Átomos A/B (vivos/totales) |
|---|---|---:|---:|---:|---:|---|
| Aleatorio ramificado 24×24 | sí | 1 | 3 286 | 4 / 43 | 0 | 160/160 |
| Preset recomendado | sí | 1 | 3 374 | 1 / 67 | 1 | 165/165 |
| Aleatorio selectivo | sí | 1 | 3 768 | 0 / 18 | 0 | 175/175 |
| Escenario 13 con perturbación | sí | 1 | 654 | 0 / 1 | 0 | 32/32 |
| Escenario 15 | sí | 1 | 14 | 0 / 5 | 0 | 95/95 |

La auditoría exacta verifica en cada corrida que cada átomo inicial está vivo en una única celda o fue eliminado por perturbación, que C/D contienen exactamente un A y un B y que los contadores de eventos coinciden con los del motor (`test_trace_provenance_exact`, `test_trace_noninterference_and_chemistry`). El hash idéntico confirma que la instrumentación no altera RNG, reglas ni trayectorias.

### Decisión arquitectónica (fase 22.7)

AltWorld tiene expresividad suficiente para estudiar **autoensamblaje local, química y contabilidad energética**, pero no para investigar organización funcional sostenida: (1) la afinidad local solo favorece enlaces entre brazos compatibles; no existe un mecanismo que reconozca o estabilice una configuración objetivo frente al recambio de materia; (2) no hay compartimentación selectiva ni acoplamiento entre una membrana y el metabolismo interno; (3) no existe variación heredable de la función catalítica (solo hay un marcador de control en el motor original, no en AltWorld); (4) el observador es de solo lectura y no puede realimentar las leyes, y añadir realimentación sería introducir una aptitud externa. Los resultados de esta fase confirman esos límites: el censo muestra un espacio realizable amplio, pero ni la evaluación con controles ni el ensamblaje encuentran ventaja o persistencia dirigida.

Alternativas pequeñas comparadas:

| Alternativa | Cambio | Ventaja | Coste/riesgo | Valoración |
|---|---|---|---|---|
| A. Mantener AltWorld intacto como referencia | Ninguno | Conserva hashes, guardados, reglas y reproducibilidad; el instrumento externo sigue disponible | No responde por sí solo a organización funcional | Recomendada como base permanente |
| B. Frontera semipermeable + marcador heredable de 2 bits en AltWorld | Regla local de permeabilidad en ciclos enlazados y catálisis dependiente de un marcador copiado en reacciones | Cambios locales y auditables dentro del modelo actual; permitiría compartimentos y herencia débil | Añade opciones al motor y riesgo de diseñar una aptitud implícita; más interruptores que mantener | Posponer; solo tras criterio preregistrado |
| C. Prototipo separado de protocélula mínima | Mundo pequeño con membrana enlazada, metabolismo energético contable y plantilla catalítica heredable con mutación | Separa membrana, metabolismo y herencia; comparable contra AltWorld sin tocar el original; acota el alcance | No reutiliza directamente el motor AltWorld ni su UI | Recomendada si se continúa la investigación funcional |

Dirección: no añadir más opciones a AltWorld; conservarlo como sustrato y referencia reproducible (A), y si se retoma la pregunta de organización funcional, construir un único prototipo acotado (C) con hipótesis y criterio de éxito fijados antes de ejecutar. No se sustituye el motor original ni se descartan sus capacidades.

### Límites de la fase 22

- El censo cubre hasta 5 sitios y no identifica reflexiones; las configuraciones realizables dependen de la tabla de brazos/afinidad y del subconjunto de enlaces, no de la dinámica.
- La evaluación usa 8 candidatos por condición, 2–3 semillas, 24×24 y 120 pasos; es exploratoria y no permite afirmar ausencia general de ventaja, solo ausencia de evidencia sólida en este régimen. El fixture con semilla en `assemble` solo cubre la configuración D de 5 sitios y un horizonte corto.
- La traza registra eventos reales, pero no guarda el historial de cada átomo entre eventos (solo mapas actuales e IDs en eventos); el registro de eventos es opcional y acotado. No se serializa en `ALT18`, por lo que tras `--load` una traza nueva empieza con los átomos presentes en la instantánea (no conoce la historia anterior).
- La omisión de actualizaciones del observador solo detecta cambios de ocupación/tipo/enlace/orientación; es correcta porque sus métricas no usan calor ni carga, pero no acelera mundos con estructura cambiante. El observador cada paso sigue costando ~6× la física en 256×256.
- **No se declara vida, replicación, herencia, metabolismo ni evolución**; los resultados negativos y la ausencia de candidato funcional sólido se registran como tales.

## Fase 23: tercer módulo experimental de protocélulas abstractas (`pc-sim`)

Se añadió un **tercer motor independiente** en C17 (`include/pc.h`, `src/pc/`, CLI
`src/cli/pc_main.c`) para investigar protocélulas como configuraciones de materia sin
agentes privilegiados. La especificación científica, los criterios operativos C1–C8 y el
presupuesto se fijaron **antes** de ejecutar en `docs/protocelulas.md`; LifeWorld (`life`)
y AltWorld (`alt`) no se modificaron (9/9 hashes de `benchmarks/results/reference.csv`
idénticos; guardados v1–v5 y ALT18 intactos).

- **Diseño:** estado compacto de 8 bytes/sitio (`heat`, `type`, `bonds`, `orient`,
  `charge`); componentes X/Y (membrana, brazos 1↔3 peso 3), Z/W (almacén disipativo sin
  brazos), P/Q (plantilla y complemento, 2↔2 peso 1) con orientaciones discretas. Libro
  entero exacto `interna + calor + carga - potencial + reservorio + flow_out == inicial`
  verificado por paso (`pc_audit`), con auditoría de enlaces, valencia, átomos y límites.
- **Mecanismos separables por banderas:** enlace/ruptura con potencial y barrera,
  selectividad de flujo en enlaces de membrana (`--no-flux`), ciclo local `Z+3 carga→W+1
  calor` y `W→Z+2 carga` (`--no-cycle`), copia local Q–Q junto a plantilla P emparejada que
  cuesta 2 de carga (`--no-copy`/`--no-template`), transporte libre, térmica, compartición
  de carga, suministro externo solo de carga y sumidero contabilizado.
- **Guardado y pruebas:** formato propio `PC23` con integridad y auditoría al cargar;
  `pc-tests` (conservación, afinidades, selectividad térmica, ciclo sin calor→carga, copia
  con coste y plantilla, determinismo, guardado) y `pc-cli` (CLI, controles, round-trip,
  conservación) integradas en CTest; CSV de 73 columnas.
- **Experimentos (`experiments/pc_phase23.py`, 140 filas, 140/140 `audit_ok=1`):**
  - Bloque A (fixtures diseñados ×5 semillas): la membrana atenúa calor local
    (`heat_blocked` 180 vs 0), el ciclo se enciende/apaga (4/5 vs 0), el anillo se rompe y
    reforma (cerrado en 4/5) y la copia Q–Q ocurre en 4/5 con plantilla y 0 sin ella.
  - Bloques B/C (40+35 corridas dispersas, 8 combinaciones y 7 condiciones): C2 (ciclo)
    cumple 5/5 con flujo y ciclo; **C1 (compartimentos cerrados espontáneos) 0/5 en todas
    las condiciones**; **C5 (copia/plantilla) 0/5** pese a `copy_attempts>0`; C3 tiene
    ventaja de flujo 1/5 (negativo/mixto) y la retirada de suministro conserva enlaces 5/5
    pero también sin flujo, por lo que no se atribuye a mantenimiento energético; C4
    (recambio) cumple en varias condiciones. C6–C8 no son evaluables y no se declaran.
  - Bloque E (benchmark): 32/64/128 → 6,2/19,8/78,3 ms por 100 pasos con auditoría,
    42/168/672 KiB, determinismo 3/3 y round-trip idéntico.
- **Decisión:** detener el prototipo acotado y conservarlo como referencia experimental
  sin UI SDL3 ni ampliación de reglas/horizontes; no se declara vida, herencia,
  reproducción diferencial ni evolución. Límites y lectura completa en
  `docs/protocelulas.md`.
