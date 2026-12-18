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

`metrics.csv` registra balances, grupos, descendencia, mutaciones, muertes, entradas y salidas. `exposure_g` cuenta visitas de progenitores con gen g y `offspring_g` cuenta sus descendientes. La tasa correspondiente se obtiene dividiendo descendencia por exposición cuando esta es positiva.

`tracking.csv` identifica grupos por enlaces. Entre muestras se compara el conjunto de pares sitio-tipo. Una coincidencia con Jaccard ≥ 0,5 puede conservar identidad mediante emparejamiento voraz uno a uno. Se registran candidatos a separación y fusión, edad máxima en muestras y similitud media de coincidencias. Los empates se resuelven de manera determinista.

La firma estructural resume cantidades de sitios por tipo y grado, además de enlaces por pareja de tipos. La fracción de parejas con firma idéntica mide similitud gruesa entre grupos. Dos topologías diferentes pueden compartir firma. El método de seguimiento espacial puede perder estructuras que se desplazan o cambian mucho entre muestras.

`summarize.py` produce rangos y medianas por condición, resultados por corrida, tasas por gen y series de grupos y enlaces para comparar la perturbación con la referencia. Los cambios tras una perturbación son observaciones exploratorias. El lote no establece por sí solo una recuperación funcional.

## Resultados de referencia

En el lote original de cinco semillas, el modo disperso terminó con 344 a 380 grupos enlazados. No hay mecanismo de copia de R en ese modo. La presencia de grupos no demuestra replicación espontánea.

El control con flujo 16 y mutación 500 por mil produjo entre 0 y 14 nacimientos y entre 0 y 5 mutaciones por corrida. Algunas poblaciones se extinguieron. El control con el mismo flujo y sin mutación produjo entre 0 y 37 nacimientos. Las diferencias entre estas pocas trayectorias no permiten concluir una ventaja adaptativa.

Se amplió el lote a diez semillas (`experiments/results/reference10`, 90 corridas con `--check`, todas balanceadas). En ese lote el control con flujo 16 y mutación 500 produjo entre 0 y 23 nacimientos (mediana 1, 24 mutaciones en total) y se extinguió en 8 de 10 corridas; el mismo control sin mutación produjo entre 0 y 42 nacimientos (mediana 14) y se extinguió en 3 de 10. Las tasas por gen progenitor siguen siendo muy dispersas (mediana 0,0105 para el gen 1 con mutación frente a 0,0098 sin mutación) y el tamaño de muestra sigue siendo pequeño: no se interpreta como ventaja adaptativa.

Los datos por semilla están en `experiments/results/reference` y `experiments/results/reference10`. Para repetir el lote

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
python3 experiments/collective_sensitivity.py --binary build-linux/life-sim --output experiments/results/collective_sensitivity.csv --duration 120 --seeds 1 2 3 4 5 6 7 8 9 10 --sizes 24 48 96 --substeps 1 2 4
```

Compara las reglas predeterminadas (`dispersed`) con `--collective` en la misma rejilla de 3 tamaños × 3 subpasos × 10 semillas = 180 corridas, todas con `--check` y balance correcto. Resultados en `experiments/results/collective_sensitivity.csv` y su resumen `collective_sensitivity_summary.csv`. En el tamaño 48, las medianas de grupos fueron 355,5 / 350,0 / 345,0 (dispersed) frente a 353,5 / 340,5 / 339,0 (collective) para 1, 2 y 4 subpasos; las medianas del desequilibrio de orientación fueron −0,0199 / −0,0256 / −0,0015 frente a −0,00004 / 0,0124 / 0,0075. Las diferencias son pequeñas y no sistemáticas en esta muestra; el movimiento colectivo no muestra un sesgo de orientación grande ni cambia la conservación. Sigue siendo una fase experimental: no se interpreta como selección adaptativa y conviene repetir con más semillas y condiciones de borde.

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

## Medición de la interfaz y regresión

Los benchmarks del motor con la configuración predeterminada se repitieron tras los cambios (`benchmarks/run.py`, 9 combinaciones, 100 pasos, 3 repeticiones): los 9 hashes coinciden exactamente con `benchmarks/results/reference.csv`. En una corrida local bajo X11/Xvfb con renderizador software, 300 fotogramas forzados de la interfaz sobre el escenario disperso (48×48) tardaron 8,93 s de pared y 14,23 s de CPU de usuario antes del cambio de caché (incluye el coste de `--ui-frames` forzando dibujo en pausa; no es una medida de GPU). Tras sustituir el vaciado completo de la caché de texto por un reemplazo circular de una entrada al llenarse, tres corridas con `benchmarks/ui_frames.py` dieron 6,65 s, 8,80 s y 6,68 s de pared (10,66 s, 13,81 s y 10,65 s de CPU); la varianza de la máquina compartida es alta, así que no se afirma una ganancia numérica concluyente. El resultado queda en `experiments/results/ui_frames.csv`:

```sh
python3 benchmarks/ui_frames.py --binary build-linux/life-sim --label after-eviction --output experiments/results/ui_frames.csv --frames 300
```

No se dispone de una sesión gráfica con GPU real y vsync en este entorno (solo Xvfb con renderizador software), por lo que la medición en GPU real sigue pendiente. La interfaz reutiliza textura, sprites y caché de texto, dibuja solo el rango visible y no asigna memoria por sitio; en pausa espera eventos y no actualiza la textura si no cambia el estado.
