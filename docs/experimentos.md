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
