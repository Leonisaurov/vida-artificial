# Vida artificial

[![CI](https://github.com/Leonisaurov/vida-artificial/actions/workflows/ci.yml/badge.svg)](https://github.com/Leonisaurov/vida-artificial/actions/workflows/ci.yml)

Laboratorio visual de materia y energía abstractas en una cuadrícula 2D. El motor determinista está escrito en C17 y la interfaz en SDL3 (Wayland/X11). Incluye ejecución sin ventana, guardados verificados, escenarios guiados reproducibles y herramientas de experimentación.

El modo disperso estudia organización local mediante enlaces. Los grupos enlazados observados **no son organismos vivos ni evidencia de replicación espontánea**. El replicante `R` y la copia con herencia y mutación solo existen en el control programado del escenario *Copia*. Las fases `--collective`, `--structural-copy`, `--extended` (química extendida), `--carried` (carga transportada), `--reorganize` (reorganización de enlaces), `--compartments` (paredes térmicas de grupos enlazados), `--open-energy` (reservorio externo de energía útil), `--spatial-energy` (suministro restringido a una zona y sumidero térmico contable), `--structural-chem` (química local en sitios enlazados), `--supply-targeted` (muestreo dirigido dentro de la zona de suministro), `--bond-props` (enlaces dependientes de los componentes, con compatibilidad, peso, estabilidad local e intercambio de carga sin pérdida) y `--bond-accounting` (contabilidad exacta de la energía de enlace incidente en la química estructural) son mecanismos experimentales opcionales, desactivados por defecto y diseñados para estudiar movimiento, copia de grupos, ramificación, organización espacial y sostenibilidad energética sin cambiar la trayectoria predeterminada.

La **química extendida** añade un isómero trivalente `D` (A + B junto a un enlace existente, sin liberar calor) y un depósito local de **carga útil** (0–15 por sitio) que financia enlaces, copia estructural, movimiento colectivo y la reacción inversa C → A + B (que en química extendida se paga con carga, no con calor). Tras la auditoría energética, cualquier aumento de energía interna en química extendida se paga con carga, de modo que la energía química útil (interna + carga) es no creciente y el calor disperso no puede convertirse en carga; la química base conserva las reglas de referencia. Con `--carried` la carga viaja con la materia y con `--reorganize` un enlace puede migrar localmente conservando número de enlaces y energía. La fase `--compartments` bloquea la difusión en las aristas sin enlace que tocan un sitio enlazado, de modo que los grupos enlazados actúan como paredes térmicas y `frontera` muestra retención completa de calor. La fase `--open-energy` añade un reservorio externo contable (finito, de flujo constante o variable) que solo transfiere carga útil a sitios no `R`, nunca calor; el balance global incluye el reservorio y el calor disperso no vuelve a convertirse en energía útil. Las tasas externas (`--supply-rate`, `--supply-xfer`, `--sink-rate`) y `--supply-period` se definen por unidad de tiempo virtual y se reparten entre subpasos con cociente y resto; con `--substeps 1` coinciden con la semántica anterior por tick. Con `--spatial-energy` el reservorio solo entrega carga dentro de `--supply-zone all|left|right|center|border` y `--sink-zone none|right|center|border` con `--sink-rate` retira calor contabilizado como salida (`energy_out`, evento `HEAT_SINK`), nunca como carga ni como entrada al reservorio. Con `--structural-chem` (implica química extendida) los sitios enlazados pueden incorporar materia libre complementaria (A/B → C con calor +1; con `--bond-accounting` el calor incluye la diferencia exacta de energía de enlace incidente), liberar materia desde C con carga hacia un hueco vecino y intercambiar tipo con un vecino libre si la valencia lo permite, conservando el grafo de enlaces, la masa y la energía. Con `--bond-props` (implica química extendida) los enlaces dependen de los tipos participantes: A-B y C-D son fuertes (peso y coste 2), A-A, B-B, D-D y cualquier par con `R` son incompatibles, el resto pesa 1; la energía de enlace se contabiliza con su peso, la estabilidad depende del grado preferido (A/B 1, C/D 2) con enlaces tensionados menos estables, y los sitios enlazados intercambian carga útil sin pérdida cuando un extremo tiene al menos 2 unidades más que el otro (evento `ENERGY_SHARE`). Con `--bond-accounting` (implica `--bond-props` y `--structural-chem`) la química estructural no rechaza un cambio de tipo solo porque cambie la energía de los enlaces incidentes: la diferencia exacta se contabiliza en el calor local y solo se rechaza si el calor resultante sería negativo o desbordaría; los enlaces existentes deben seguir siendo compatibles y dentro de la valencia. Sin ese bit se conserva el control duro de `--bond-props`. Con `--supply-targeted` (requiere entorno espacial) cada intento elige uniformemente un sitio dentro de la zona de suministro y la contabilidad distingue intentos aceptados/rechazados; el modo aleatorio heredado se conserva para comparar. Con `--compartments` las regiones del toro que cruzan la costura periódica se clasifican como periódicas y solo las encerradas por paredes son interiores. El selector separa **Aprendizaje guiado** (catorce escenarios pequeños con guía y vista previa real, incluidos `propiedades-enlace` y `seguimiento-fragmentos`) de **Universo experimental** (cuatro universos dispersos 64×64, incluidos los integrados, y un laboratorio con densidad, calor, semilla, química, reservorio, mecanismos activos y entorno espacial ajustables). La pestaña **Detalles** muestra el balance y los contadores científicos independientes del anillo visual, la pestaña **Serie** dibuja la evolución de poblaciones, organización y energía con escala normalizada o absoluta explícita, y la pestaña **Estructura** permite seguir una agrupación concreta (tecla `T`; seleccionar un sitio enlazado y pulsar `G`) con gráficas individuales de tamaño, composición y energía, historial observado de divisiones/fusiones/pérdidas, marcadores de división (rosa) y fusión (naranja) derivados de eventos reales del motor y distinción explícita entre identidad original, familia que continúa en un fragmento y extinción (con último estado activo). En la vista Estructuras los enlaces con `--bond-props` codifican peso y estabilidad por grosor y color. El panel **Estructura** separa la selección actual de la familia completa (sitios, enlaces, composición y energía con `interna + calor + carga + enlaces`), y muestra el reservorio cuando existe. El seguimiento es instrumentación observacional de solo lectura: no cambia reglas, RNG, hash ni guardado, y la liberación estructural usa una convención independiente de la orientación (sitio enlazado A, vecino libre B).

## Universo continuo (fase 25, motor nuevo y separado)

Además de las fases 1–24, ahora existe un **universo fisicoquímico continuo** independiente (`cont-sim`/`cont-ui`): partículas libres en espacio 2D continuo (sin cuadrícula), con movimiento, colisiones, rotación, enlaces reversibles por afinidades direccionales con **4 puertos de ocupación única**, potencial de par entre compatibles, energía interna/térmica y reacciones locales. El escenario sembrado es un **control diseñado de templado lateral** (monómeros junto a puertos libres; largest 27–30 a 3000 pasos), no replicación emergente. Los motores anteriores se conservan intactos. Detalle, distinción entre reglas explícitas y fenómenos emergentes (sin declarar vida ni replicación), experimentos y benchmarks reproducibles en [docs/universo-continuo.md](docs/universo-continuo.md).

```sh
./build-linux/cont-sim --particles 300 --steps 600 --seed 7 --check
./build-linux/cont-ui --particles 400 --seed 7
```

![Universo continuo: materia dispersa sin tablero](docs/capturas/13-cont-ui-disperso.png)
![Selector de escenarios](docs/capturas/01-selector-escenarios.png)

## Consolidación de laboratorio y fase 24 (`lab-ui`, `pc-ui` y auditoría de PCWorld)

El proyecto se consolida con **tres motores C17 independientes** (`LifeWorld`, `AltWorld` y `PCWorld`) sin añadir un cuarto motor ni alterar formatos o trayectorias previas. La fase 24 añade:

- **Lanzador gráfico unificado (`lab-ui`):** punto de entrada común para elegir universo y modo (`1. Aprendizaje guiado` frente a `2. Universo experimental`) mostrando física, fenómenos observables y límites antes de lanzar `life-sim`, `alt-ui` o `pc-ui`.
- **Interfaz SDL3 ligera para PCWorld (`pc-ui`):** glifos/colores/letras para X/Y/Z/W/P/Q, enlaces y afinidades bajo las letras, cinco vistas (`Materia`, `Calor`, `Carga`, `Energia`, `Regiones`), overlay de regiones en vivo, inspector de sitio, controles de simulación/cámara, guardado/carga `PC23` (`S`/`L`), detalles avanzados opcionales (`D`) y ayuda/leyenda (`H`/`F1`).
- **Auditoría científica de PCWorld (sin modificar sus reglas):** `experiments/pc_phase24_audit.py` → `experiments/results/pc_phase24_audit.csv` (45 corridas, 45/45 `audit_ok=1`) documenta tres correcciones honestas: la atenuación de `membrane_pair` era **tangencial** (`heat_blocked_along` 581 vs 0; `heat_blocked_across=0`), `pc_try_bond` forma enlaces **Q–Q ordinarios sin P** (`qq_bond_ordinary=48` sin P) y `closed_membranes` contaba **ciclos geométricos** que pueden no encerrar interior (`xy_high_density`: `cycle_membranes=1`, `enclosing_membranes=0`). El detalle completo está en [docs/protocelulas.md](docs/protocelulas.md) y en el informe consolidado [docs/informe-fase24.md](docs/informe-fase24.md).
- **Benchmarks comparables:** `benchmarks/lab_compare.py` → `benchmarks/results/lab_compare_phase24.csv` (en 128×128: física pura PCWorld 620,2 µs/paso, AltWorld 866,8 µs/paso, LifeWorld 981,8 µs/paso).
- **Validación:** CTest 18/18 (incluidas `pc-ui-x11`, `lab-ui-x11`, `alt-ui-x11`, `x11-ui` y `wayland-smoke` aislados) y compilación estricta `-Werror` + ASan/UBSan/LSan 11/11 sin advertencias ni fugas.

```sh
./build-linux/lab-ui
./build-linux/pc-ui --scenario puente-termico --view 4 --details
```

![Lanzador unificado del laboratorio](docs/capturas/11-lab-ui-selector.png)
![PCWorld en vista Regiones](docs/capturas/12-pc-ui-regiones.png)

## Segundo universo experimental (`alt-sim` / `alt-ui`) — fase 18

Además del motor original (que se conserva como referencia estable, con sus guardados v1–v5 y sus nueve hashes), el proyecto incluye un **segundo motor independiente** en C17 (`include/alt.h`, `src/alt/`) para estudiar un universo fisicoquímico direccional con energía de enlace como potencial. Tiene su propio estado, reglas, contabilidad, transporte, instrumentación, serialización y vista SDL3; no modifica ni sustituye las trayectorias del motor original.

- **Modos separables:** `A` tabla de compatibilidad tipo motor (enlace pagado con calor/carga), `B` potencial de enlace (formar libera calor; romper consume el peso equivalente), `C` afinidades direccionales con 4 orientaciones discretas y brazos 0/1/2 (coste tipo motor), `D` combinación de C y B. En CLI pueden aislarse propiedades con `--no-arms`, `--no-affinity`, `--legacy-valence`, `--potential`/`--no-potential`.
- **Partículas compactas:** `AltSite` ocupa 8 bytes (`heat`, `type`, `bonds`, `orient`, `charge`); los brazos se derivan de tipo+orientación. El análisis de grupos reutiliza espacios de trabajo preasignados y firmas canónicas invariantes bajo traslación y las 4 rotaciones discretas.
- **Movimiento local:** partículas libres se mueven a huecos conservando tipo, orientación, carga y calor; rotan si tienen brazos; los grupos enlazados solo se trasladan rígidamente si todos los destinos están libres y pagan 1 carga por sitio (que se convierte en calor contabilizado). No hay movimiento inteligente ni instrucciones de organismos.
- **Energía exacta:** `total = interna + calor + carga ± potencial_de_enlace + reservorio + salida_sumidero + salida_perturbación`. Formar en B/D libera el peso del enlace como calor; romper exige en el receptor `peso + barrera` disponibles a la vez y consume exactamente el peso. En A/C romper exige la barrera disponible y devuelve el peso. El suministro solo entrega carga a materia libre por defecto (`--allow-bonded-supply` como control); el sumidero solo retira calor contabilizado. El calor disperso nunca se convierte en carga útil.
- **Química local:** incorporación A/B enlazado + libre complementario → C; liberación C enlazado → A + B libre en hueco; isomerización C↔D entre sitio enlazado y vecino libre, conservando composición elemental y contabilizando el cambio exacto de energía (interna, enlace y carga).
- **Guardado propio:** formato `ALT18` separado de `world.life` (v1–v5), con verificación de integridad y auditoría al cargar.

```sh
# Ejecución headless con auditoría exacta y CSV
./build-linux/alt-sim --mode D --size 48 --steps 900 --seed 3 --budget 240 \
  --supply-rate 1 --supply-period 3 --sink-rate 1 --sink-period 6 --check --csv alt.csv
# Interfaz SDL3 experimental (en tu escritorio, igual que life-sim)
./build-linux/alt-ui --mode D --size 48 --seed 3
```

En `alt-ui`, haz clic en una partícula para ver su composición, orientación, brazos disponibles, enlaces, energía y qué interacción permite (y su consecuencia energética); `Espacio` pausa, `+`/`-` cambia velocidad, `V` cambia la vista (materia/carga/calor/energía), rueda hace zoom, arrastrar desplaza, `S`/`L` guarda/carga `alt-ui-save.alt` y `R` reinicia. El panel muestra la auditoría exacta y los contadores de movimiento, grupos y química. Las pruebas gráficas del segundo motor usan Xvfb aislado con `SDL_VIDEODRIVER=x11` y `WAYLAND_DISPLAY` eliminado. Los resultados funcionales comparativos están en `experiments/results/alt_universe*.csv` y no se interpretan como vida, metabolismo autónomo ni evolución.

## Fase 19: auditoría, energía química y dinámica de estructuras (`alt-sim` / `alt-ui`)

La fase 19 amplía el segundo motor sin tocar el original (se conservan v1–v5 y los 9 hashes). Sus cambios son:

- **Auditoría reforzada:** la perturbación registra energía neta con signo (`disturbance_out`, negativa si importa trabajo) y los átomos A/B retirados (`atom_a_disturbed`, `atom_b_disturbed`); el balance global comprueba átomos A/B, masa y elementos retirados. Se separan **ocupación espacial** (0/1) y **masa/composición** (A+B = C = D = 2). `alt_hash` cubre la configuración completa, contadores, estado activo y persistencia. `alt_try_exchange` está implementado (comparte 1 unidad de carga por enlace compatible). Las pruebas cubren estos invariantes y la sensibilidad del hash.
- **Energía química aprovechable:** un **estado químico elevado** (bit `0x80` en `bonds`) almacena energía `{0,2,2,3,3}` por tipo. Solo se crea desde **carga** (`--active-cost`, coste mínimo igual a la energía almacenada; el exceso se disipa como calor local) o desde el **suministro externo** en modo C; nunca desde calor ambiental. Al relajarse o transferirse a un vecino, parte de la energía pasa a **carga útil** y parte a calor (contabilizadas en `charge_from_chem`, `charge_to_chem`, `charge_to_heat`). La auditoría verifica el libro de carga y reservorio y las pruebas regresivas bloquean rutas calor→carga/estado activo. La excitación por carga y la transferencia parcial están disponibles como operaciones locales y en la química aceptada/rechazada (`chem_relax`, `chem_transfer`, `chem_rej_*`).
- **Captación A/B/C:** A entrega carga directa también a sitios enlazados (`--supply-mode charge --allow-bonded-supply`), B solo a materia libre actual (`--supply-mode charge`, comportamiento por defecto), C entrega energía externa como estado químico de partículas libres (`--supply-mode excite` / `--supply-excite`), aprovechable solo por interacciones posteriores y rechazando sitios enlazados o ya activos (`supply_rejected_bonded`, `supply_rejected_active`). El reservorio gastado en excitación se registra en `excitation_energy` (unidades de energía) y `excitation_supplied` (eventos aceptados); nunca se registra como carga directa.
- **Química local y estructuras:** además de la incorporación/liberación/isomerización, hay reacción libre con orientación, catálisis abstracta, reorganización conservativa y **dinámica de estructuras** (`structural_dynamics`, `--struct`/`--no-struct`): reorientación compatible con el grafo y afinidades y pivot de hoja, ambos atómicos (si no hay energía local suficiente se revierten y cuentan `chem_rej_energy`/`chem_rej_bonds`). No hay células, ADN ni decisiones inteligentes.
- **Guardado:** se mantiene la magia `ALT18` en versión 2; los guardados v1 de fase 18 se leen con estructuras v1 exactas y extensiones inertes (`structural_dynamics=false`, `supply_excite=false`, `active_cost=0`), reconstruyendo líneas base y persistencia.
- **Escenarios compartidos CLI/UI:** 0 `disperso`, 1 `energia quimica`, 2 `renovacion`, 3 `flujo disperso`, 4 `recuperacion`, 5 `captura controlada` (`--scenario N`, `--list-scenarios`). `alt-ui` muestra sitios activos y energía química, panel instrumental (transferencias, reacciones aceptadas/rechazadas, consumo, disipación), historial de estructura por selección (BFS, 8 entradas) y permite cambiar escenario (`1`–`6`), modo, química, estructura, excitación, suministro, perturbar, reiniciar y guardar/cargar; la instrumentación no altera la trayectoria.

```sh
./build-linux/alt-sim --scenario 1 --steps 300 --seed 3 --check
./build-linux/alt-sim --scenario 5 --supply-mode excite --steps 160 --seed 3 --budget 120 --check
./build-linux/alt-ui --scenario 5 --supply-mode excite --seed 3
```

Evidencia de fase 19 en `experiments/alt_phase19.py` → `experiments/results/alt_phase19_{capture,scenarios,history,profile}*.csv`. Todas las corridas tienen `audit_ok=1`. Resultados resumidos (medianas de 5 semillas): en captura controlada A/B/C, A entrega 120 de carga directa, B 113 (con rechazos a enlazados) y C excita 51 partículas con 120 de energía de reservorio sin carga directa; el estado activo se aprovecha en interacciones posteriores (relajación/transferencia). En mundos dispersos C produce más estado activo y química que A/B, pero el efecto es pequeño (4 sitios activos, energía química 11) y no cambia la conclusión de que no hay metabolismo autónomo. En los escenarios 0–5 y el historial (renovación y recuperación con y sin perturbación) la auditoría es correcta; la recuperación vuelve al nivel previo sin superarlo. Perfil (64×64, densidad 350, 500 pasos): 651 µs/paso con auditoría, 431 sin auditoría por paso, 424 sin química, 479 sin estructura, 301 sin térmica, 292 sin transporte, 144 mínimo; la optimización de balances locales redujo el coste de química de ~625 a ~52 µs/fase en la medición anterior. Validación final: CTest 13/13 (incluidas `alt-tests`, `alt-cli`, `alt-ui-x11` en Xvfb aislado), build `-Werror` sin avisos, sanitizadores 8/8 y 9/9 hashes de referencia.

## Fase 20: selectividad química, autoensamblaje local y observador (`alt-sim` / `alt-ui`)

La fase 20 amplía el segundo motor sin tocar el original (se conservan v1–v5, los 9 hashes y `AltSite` de 8 bytes). Las reglas de fases 18–19 siguen siendo la referencia por defecto.

- **Selectividad química real:** tabla compacta de brazos donante `1`, débil `2` y aceptor `3` (A={N:1}, B={N:3}, C={N:1,S:3}, D={N:1,E:2}) con pesos 3 (1↔3), 1 (2↔2) y 0 (incompatible), rechazos en `chem_rej_incompat` y valencia = número de brazos. `--no-affinity` deja solo la geometría de brazos enfrentados (peso 1). `--alignment` añade `alt_try_align`: giro local gratuito de una partícula libre hacia un brazo compatible (`chem_align`, sin RNG ni energía). `--no-catalysis` desactiva la catálisis (`catalysis`).
- **Transferencia y flujo:** `alt_try_transfer` selectivo exige compatibilidad local entre extremos y reparte la energía almacenada según el peso (peso 3 → toda carga; peso 1 → mitad carga/mitad calor), conservando la energía y contabilizando origen/destino enlazado y `charge_free_to_group`. `--supply-limit N` limita la energía externa efectivamente entregada (`supplied + excitation_energy`) y cuenta `supply_rejected_limit`.
- **Autoensamblaje local y controles:** escenarios 6–12 (`--scenario`, `--list-scenarios`): demo controlada de ensamblaje, sin semilla, geometría alterna, sin afinidad, sin flujo, sin catálisis y formación independiente de materia A/B. Son **controles de mecanismo diseñados**, no aparición espontánea. Todas las reglas son locales sobre partículas y vecindades acotadas; el motor no tiene copia estructural global ni replicación programada.
- **Observador de solo lectura (`--observe`):** `alt_observe.c` extrae componentes sin modificar mundo, RNG ni hash y mide equivalencia traslación/rotación, similitud parcial con patrón de enlaces, conservación de composición, estructuras nuevas relacionadas vs independientes, fragmentos vs componentes modificadas, supervivientes exactas y persistencia durante recambio. El CSV añade columnas `obs_*`, `selective`, `alignment`, `catalysis`, `supply_limit`.
- **Guardado:** `ALT18` versión 3; lee también v1 y v2 con extensiones de fase 20 inertes (`selective=false`, `alignment=false`, `catalysis=true`, `supply_limit=0`). `alt-ui` muestra afinidad/selectividad/alineación/catálisis, resumen del observador y distingue controles diseñados de universos dispersos.

```sh
./build-linux/alt-sim --scenario 6 --steps 400 --seed 3 --check --observe
./build-linux/alt-sim --scenario 12 --steps 400 --seed 3 --check --observe
./build-linux/alt-sim --mode D --size 36 --steps 900 --seed 3 --density 350 \
  --budget 240 --supply-limit 240 --selective --alignment --catalysis --check --observe
```

Evidencia de fase 20 en `experiments/alt_phase20.py` → `experiments/results/alt_phase20_{capture,controls,dispersed}*.csv` (90 corridas, 5 semillas, todas `audit_ok=1`). Captación A/B/C con presupuestos iguales y energía externa efectivamente equivalente (120 controlado, 240 disperso; 30/30 verificadas): A/B/C difieren en reparto (carga final 54/54/34 y calor 474/469/493 en controlado; 97/107/58 de carga en disperso) pero la relajación y los enlaces no se atribuyen solo a la captación. En los controles, 6 conserva/gira la cadena sembrada, 7 ensambla desde cero en el mismo fixture, 8 mantiene la geometría alterna, 9 sin afinidad acepta pares que la selectividad rechaza, 10/11 no cambian la estructura y 12 forma agregados A/B pequeños independientes. En universos dispersos los grupos siguen siendo pequeños (48 grupos, mayor 3 con las reglas nuevas; 42/13/54/59 en los controles) y `obs_new_related=0` en todas las condiciones: **no se declara replicación, herencia, evolución, metabolismo ni vida**; los resultados negativos y límites están en `docs/experimentos.md`.

## Fase 21: química ramificada, seguimiento temporal y evaluación arquitectónica (`alt-sim` / `alt-ui`)

Amplía el segundo motor manteniendo intactos `AltSite` (8 bytes), el motor original (v1–v5, 9 hashes) y el modelo selectivo de fase 20 como referencia reproducible por defecto.

- **Química ramificada compacta (`--branched`, `--recommended`):** nueva tabla `alt_branch_arms` con valencias 3/3/2/4 (A={N,E,S:1}, B={N,E:3,S:2}, C={N:1,E:3}, D={N:1,E:3,S:2,W:2}). Geometría de brazos, clase de afinidad (`1↔3` peso 3, `2↔2` peso 1) y peso energético siguen separados; con `--no-branched` se conserva exactamente la tabla selectiva anterior. El análisis de grafos (`experiments/alt_phase21_graphs.csv`) enumera todos los grafos conexos etiquetados de 2–5 vértices: con valencia máxima 2 (modelo selectivo) hay 0 grafos ramificados (solo caminos y ciclos); con valencia 4 (ramificada) hay 23 etiquetados de 4 vértices y 632 de 5 con grado ≥ 3, además de ciclos y árboles de grado 3–4.
- **Observador temporal (`--observe`, `--observe-ids`):** además de la comparación con la instantánea inicial, sigue identidades observacionales entre actualizaciones (sincronizadas cada paso en CLI): aparición/desaparición, conservación, desplazamiento y rotación rígidos, crecimiento/pérdida de células, fragmentación, fusión, recomposición, edad media/máxima, historial de clases de estructuras surgidas después del inicio (`track_new_related_later`) y regiones vacías encerradas. Los IDs de partícula opcionales son solo procedencia observacional: no se guardan en el mundo, no consumen RNG y no cambian el hash (9/9 corridas de rendimiento con hash idéntico con/sin observador/IDs). El observador indexa por (tamaño, firma) para equivalencias, recambio y desplazamientos, filtra por composición ≥0,8 antes de la geometría y compara en pila sin asignaciones por comparación.
- **Escenarios 13–16:** 13/14 son dinámicos ramificados con la misma materia (13 con estrella preformada, 14 sin enlaces iniciales; controles de mecanismo diseñados); 15/16 comparan una estrella ramificada frente a una cadena lineal con igual composición, tamaño, número/peso de enlaces, materia libre circundante idéntica y energía total (900). En 13/14 (5 semillas, 120 pasos, `audit_ok=1` en 10/10) la estrella preformada se conserva (0 terminadas en mediana) y sin semilla también se ensamblan agregados con grado máximo 3; son controles locales, no emergencia espontánea. En 15/16 ambos conservan 5 sitios enlazados y 0 captación/transferencia/intercambio en 120 pasos, con diferencias pequeñas y no ventajosas (excitación 25 vs 32, carga 8 vs 9, conservación 109 vs 125); no se interpreta tamaño ni diversidad como ventaja funcional.
- **Rendimiento y guardado:** en 256×256 (40 pasos, 350‰, ramificada) el observador cuesta ~1,73 s frente a ~0,34 s sin observador (~5×), con ~1,31 MB de memoria del observador (298 KB en 64×64, 502 KB en 128×128). `ALT18` sube a versión 4 y lee v1/v2/v3; los guardados v3 reconstruyen `branched=false` inerte. `alt-ui` muestra ramificación (hasta 4), seguimiento temporal y permite alternar con `T`.
- **Evidencia:** `experiments/alt_phase21.py` → `experiments/results/alt_phase21_{graphs,chemistry,dynamic*,functional*,observer}.csv`; CTest 13/13, `-Werror` sin avisos, sanitizadores 8/8 con `ASAN_OPTIONS=detect_leaks=1`, hashes 9/9. **No se declara vida, replicación, herencia ni evolución**; límites en `docs/experimentos.md`.

## Fase 22: espacio de configuraciones realizables, trazabilidad exacta y buscador externo (`alt-search`)

Cambia la metodología de búsqueda de organización funcional: primero se enumera qué configuraciones son físicamente realizables con las reglas reales (cuadrícula 2D, vecindad ortogonal, exclusión espacial, orientaciones discretas, valencia, afinidad y potencial), después se instrumenta el motor con procedencia elemental exacta y se busca con presupuesto explícito desde fuera del universo.

- **Censo realizable (`alt-search census`):** enumera configuraciones conectadas de 2–5 sitios con tipos, orientaciones y subconjuntos de enlaces compatibles, reducidas por traslación y rotación (no reflexión). Para 5 sitios hay 12 configuraciones realizables con la tabla selectiva frente a 23 745 con la ramificada (9 569 de grado máximo 3 y 180 de grado 4). La tabla de grafos abstractos se corrige: de los 38 grafos etiquetados conexos de 4 vértices, solo 15 satisfacen valencia máxima 2 y 38 máxima 3; de los 728 de 5, 72 satisfacen máxima 2, 472 máxima 3 y 728 máxima 4 (656 con grado ≥ 3).
- **Trazabilidad exacta (`--trace`, `--trace-log FILE`):** cada átomo A y B inicial recibe un identificador único; C y D llevan un A y un B. Las operaciones reales del motor (movimiento individual y de grupo, formación/ruptura de enlaces, unión/separación de componentes, incorporación, liberación, isomerización, reacción libre, catálisis, pivote, reorientación, relajación, transferencia, excitación, alineación y eliminación por perturbación) mueven o transforman esos IDs y emiten eventos. La traza vive fuera de `AltWorld`: no se guarda, no entra en el hash, no consume RNG y no altera trayectorias (hash idéntico con/sin traza en 5/5 casos de control y en 2/2 pruebas CLI; auditoría elemental exacta `live + removed = total` y suma de contadores igual a los del motor en las pruebas unitarias). El CSV añade columnas `trace_*` y `obs_skipped_updates`.
- **Buscador y evaluación externos (`alt-search evaluate|assemble`):** instrumento headless con presupuesto acotado (candidatos, pasos, semillas y densidad explícitos) que fija candidatos del censo en mundos iguales con idéntica composición, tamaño, energía total y anillo de materia libre, y mide captación, reparto de carga, incorporación/renovación, persistencia y recuperación con controles con/sin flujo, densidad, perturbación y semillas independientes. La evaluación vive solo en el instrumento: no hay aptitud, recompensa ni leyes nuevas en el universo. `assemble` prueba materia dispersa con y sin semilla local (con y sin enlaces previos). Resultados acotados (`experiments/alt_phase22.py`, ~15 s): ningún candidato muestra ventaja funcional robusta ni ensamblaje dirigido del objetivo (0/14 corridas con presencia final del candidato en `assemble`; 7/104 corridas en `evaluate`, todas aisladas); las diferencias entre ramificados y cadenas se solapan y no son concluyentes.
- **Observador:** detección de cambios estructurales para omitir extracciones repetidas y muestreo configurable (`--observe-every N`); en 256×256/40 pasos el observador cada 5 pasos cuesta ~0,50 s frente a ~1,40 s cada paso y ~0,23 s sin observador, con el mismo hash y ~1,31 MB de memoria. Las simulaciones largas pueden correr sin observador y analizarse después con `--save`/`--load` (más `--observe` o `--trace`) de forma reproducible.
- **Decisión arquitectónica:** AltWorld sigue siendo un sustrato expresivo para autoensamblaje local, química y contabilidad energética, pero no para organización funcional sostenida: sus reglas no conservan una configuración objetivo durante el recambio ni transmiten una plantilla heredable, y el observador no puede realimentar las leyes. No se añaden más opciones a AltWorld; las alternativas pequeñas comparadas y la dirección recomendada (prototipo separado de protocélula mínima con membrana y catálisis heredable, manteniendo AltWorld intacto como referencia) están en `docs/decisiones.md` y `docs/experimentos.md`.
- **Evidencia:** `experiments/alt_phase22.py` → `experiments/results/alt_phase22_{graphs,census,evaluate,evaluate_summary,assemble,assemble_summary,observer,trace}.csv`; CTest 14/14 (incluye `alt-search`), compilación estricta `-Werror` sin avisos, sanitizadores `LIFE_GRAPHICS=OFF` 9/9 con `ASAN_OPTIONS=detect_leaks=1`, hashes originales 9/9. **No se declara vida, replicación, herencia, metabolismo ni evolución**.

```sh
./build-linux/alt-search census --max-n 5 --branched
./build-linux/alt-search evaluate --size 5 --composition D --budget 8 --steps 120 --seeds 3 --density 500 --out eval.csv
./build-linux/alt-search assemble --size 5 --composition D --steps 120 --seeds 3 --density 350 --seed --out asm.csv
./build-linux/alt-sim --mode D --size 24 --steps 60 --seed 4 --density 400 --heat 5 \\
  --budget 120 --branched --trace --observe --observe-every 5 --check
```

## Inicio rápido en Linux

Requisitos: compilador C17, CMake, Ninja (opcional), SDL3 3.2 o posterior (validado con 3.4.22) y, para tipografía escalable, SDL3_ttf (validado con 3.2.2; si no está, se usa el texto básico de SDL). En Arch Linux: `base-devel cmake ninja sdl3 sdl3-ttf`. En Debian/Ubuntu: `build-essential cmake ninja-build libsdl3-dev libsdl3-ttf-dev`.

```sh
./scripts/prepare-linux.sh
./build-linux/life-sim
```

Al abrirse sin argumentos aparece el **selector de escenarios**. También se puede abrir directamente el primer escenario:

```sh
./build-linux/life-sim --scenario primeros-pasos
./build-linux/life-sim --scenario reaccion --video-driver x11 --renderer software
```

Para forzar Wayland o X11, o elegir renderizador por software:

```sh
./build-linux/life-sim --video-driver wayland
./build-linux/life-sim --video-driver x11 --renderer software
./build-linux/life-sim --graphics-info
```

## Abrir el primer escenario y entenderlo

1. Abre `./build-linux/life-sim --scenario primeros-pasos` (o elige la tarjeta 1 en el selector). El escenario empieza **en pausa** y muestra una guía breve con su objetivo y su semilla fija.
2. Pulsa **Paso** (o `→`) una o dos veces. El estado cambia a *En pausa* y el tiempo simulado avanza. Cada componente libre que se movió deja una flecha breve y aparece en **Actividad** con su tiempo, posición y balance.
3. Haz **clic** sobre un sitio del mundo. El inspector lateral muestra su posición fija, tipo, masa, composición, calor, energía, enlaces y, si es `R`, su linaje. Al pasar el cursor aparece un resaltado y una etiqueta con coordenadas y descripción.
4. Arrastra con el ratón para desplazar la vista, usa la rueda para acercar centrado en el cursor y pulsa `F` para encuadrar. El zoom y el desplazamiento no modifican la simulación.
5. Prueba las vistas con las teclas `1`–`5` o los botones superiores: **Materia**, **Calor**, **Energía**, **Estructuras** y **Carga**. La leyenda inferior cambia con la vista seleccionada; en *Estructuras* cada grupo conectado recibe un color y se dibujan sus enlaces; *Carga* muestra el depósito local de energía aprovechable (0–15).
6. Haz clic en una fila de **Actividad** para pausar y fijar ese suceso en el mapa; un segundo clic lo desfija. El inspector de **Detalles** conserva los valores técnicos (tick exacto, subpasos, semilla, energía, hash) y la pestaña **Serie** dibuja poblaciones, organización y energía a lo largo del tiempo.
7. **Reiniciar** reconstruye exactamente el estado inicial del escenario con la misma semilla. **Guardar** (o `F5`) escribe `world.life` en el directorio actual.
8. **Ayuda** (`F1`) explica controles, lenguaje visual y límites del modelo en cualquier momento. Con `Tab` se recorre cada control con un foco visible y `Enter` o `Espacio` lo activa; `Esc` suelta el foco, cierra el diálogo o sale.
9. En **Escenarios** (`Escenarios` arriba) el selector abre en *Aprendizaje guiado*; `→` o un clic en la pestaña *Universo experimental* muestra los mundos dispersos y el laboratorio para crear uno nuevo. En la pestaña experimental, `Tab` recorre pestañas y controles, `Enter` activa el botón enfocado y **Crear universo** abre un mundo 64×64 en pausa. El laboratorio permite activar colectivo, reorganización, paredes, entorno espacial, reservorio y copia estructural; esta última permanece separada como mecanismo programado. En la vista **Estructuras** las regiones interiores delimitadas se tiñen y contornean en violeta y las periódicas se distinguen en Detalles; las zonas de suministro (amarillo) y de sumidero térmico (turquesa) se dibujan sobre el mapa y el inspector de cada sitio indica si es interior, pared, periódico o exterior. Al seleccionar un grupo, el inspector registra los eventos reales del motor que lo tocan (incorporación, liberación, transmutación, enlaces, movimiento, etc.) para explicar sus cambios. Con el grupo seleccionado pulsa `T` (o el botón de la pestaña **Estructura**) para ver su seguimiento individual, su historial y sus marcadores de división/fusión; el seguimiento continúa aunque cambie la composición, se desplace o pierda componentes, y avisa si la agrupación deja de estar activa.

### Qué representa cada elemento

| Elemento | Representación | Significado |
|---|---|---|
| Vacío | Fondo oscuro | Sitio sin componente; puede contener calor |
| A | Círculo azul + letra A | Componente libre, masa 1, composición A |
| B | Cuadrado ámbar + letra B | Componente libre, masa 1, composición B |
| C | Rombo verde + letra C | Producto de A + B, masa 2, composición A+B; valencia 2 |
| D | Triángulo violeta + letra D | Isómero trivalente de A + B (química extendida), masa 2, valencia 3; A + B lo forma junto a un enlace sin liberar calor |
| R | Anillo hexagonal magenta + letra R | Replicante del control programado; nunca aparece espontáneamente |
| Enlaces | Líneas entre centros de sitios | Unen componentes; consumen/devuelven 1 de calor al formarse/romperse (en extendida pueden pagarse con carga; con `--bond-props` el coste/energía es el peso 1 o 2 y el color/grosor indica peso y estabilidad) |
| Calor / Energía / Carga | Escala de color con leyenda numérica | Calor entero por sitio; Energía añade energía interna, enlace contado en su origen E/S y carga; Carga muestra el depósito local 0–15 |
| Grupos | Halos y enlaces del mismo color | Componentes conectados por enlaces (agrupaciones, no organismos) |
| Regiones | Tinte y contorno violeta en Estructuras | Zonas interiores encerradas por paredes enlazadas bajo `--compartments`; las que cruzan la costura periódica son periódicas, el resto es exterior y las paredes son los grupos enlazados |
| Entorno energético | Zona amarilla (suministro) y turquesa (sumidero) | Con `--spatial-energy`: la carga solo entra en la zona de suministro y el sumidero retira calor contado como salida |
| Sucesos | Flechas, anillos, etiquetas breves y filas de Actividad | Operaciones que el motor aceptó realmente en ese paso, incluidos suministro, entradas al reservorio, `HEAT_SINK`, incorporación, liberación y transmutación |

La **selección sigue una posición fija** del mundo, no una entidad móvil. Si el componente se desplaza, se transforma o desaparece, el inspector lo comunica en un aviso. En un sitio enlazado se puede seleccionar todo el grupo conectado y ver sus miembros resaltados.

### Controles y atajos

| Acción | Control visible | Atajo |
|---|---|---|
| Pausar / continuar | botón Pausar / Continuar | `Espacio` |
| Avanzar un paso | botón Paso | `→` (en pausa) |
| Reiniciar exactamente | botón Reiniciar | — |
| Cambiar velocidad | botones `−` / `+` y etiqueta Normal, Rápida… | `+` / `−` |
| Cambiar vista | botones Materia, Calor, Energía, Estructuras, Carga | `1`–`5` |
| Pestañas del panel | Actividad, Detalles, Serie, Estructura | clic; `T` abre Estructura |
| Escala de las gráficas | botón del panel Serie | `M` |
| Pestañas del selector | Aprendizaje guiado / Universo experimental | clic o `←` / `→` |
| Seleccionar sitio | clic izquierdo | — |
| Seleccionar grupo enlazado y seguirlo | botón del inspector | `G` |
| Mover la vista | arrastrar con cualquier botón (el izquierdo distingue clic de arrastre) | — |
| Zoom centrado en el cursor | rueda | — |
| Encuadrar | — | `F` |
| Guardar en `world.life` | botón Guardar | `F5` |
| Escenarios | botón Escenarios | — |
| Ayuda | botón Ayuda | `F1` o `H` |
| Plegar panel lateral | botón Inspector / Ocultar | — |
| Recorrer controles con foco visible | — | `Tab` / `Shift+Tab` |
| Activar el control enfocado | — | `Enter` o `Espacio` (con foco de teclado) |
| Cerrar diálogo, soltar foco o salir | botones Cerrar / Volver | `Esc` |

La escala tipográfica se adapta al tamaño de la ventana (mínimo de ventana 820×560). Los controles muestran indicaciones al pasar el cursor. Los iconos del mapa combinan color, forma y letra para no depender solo del color.

## Compilar y probar

Con CMake y Ninja:

```sh
cmake -S . -B build-linux -G Ninja -DCMAKE_BUILD_TYPE=Release -DLIFE_REQUIRE_SDL=ON
cmake --build build-linux
ctest --test-dir build-linux --output-on-failure
```

Con Make (detecta SDL3 y SDL3_ttf por `pkg-config`):

```sh
make BUILD=build-linux
make BUILD=build-linux test
python3 tests/test_cli.py build-linux/life-sim
```

Pruebas incluidas: motor, generador, conservación, guardados v1/v2/v3/v4/v5 compatibles (v4 solo para entorno espacial, v5 para propiedades de enlace), eventos, escenarios (incluidos los integrados y los escenarios 13–18), movimiento colectivo, copia estructural, química extendida (D, carga, trabajo y disipación), auditoría energética (ruta indirecta calor→carga bloqueada, energía química útil no creciente), contadores científicos independientes del anillo de 2048 eventos, carga transportada y reorganización de enlaces, reservorio externo (agotamiento, suministro constante y variable, conservación global y controles negativos), coherencia de flujos externos con `--substeps`, suministro y sumidero espaciales (separación carga/calor y ubicación de eventos), suministro dirigido con contabilidad de intentos, química estructural (incorporación, liberación, transmutación, valencia, simetría de liberación en rotaciones/reflexiones y guardado), contabilidad exacta de energía de enlace (`--bond-accounting`, conservación, compatibilidad, rechazo con calor negativo y guardado v5), seguimiento observacional de estructuras (identidad por solapamiento, división, fusión, movimiento rígido, pérdida, separación de identidad original/familia/fragmento/extinción, conservación de energía ponderada del tracker e igualdad de hash con/sin seguimiento), clasificación de regiones interiores/exteriores/periódicas/paredes en mundos cerrados y periódicos (incluidas bandas que cruzan el toro y anillos cerrados), compartimentos térmicos (retención completa y comparación sin fase), métricas de estructura, paleta de píxeles, geometría de cámara/selección, integración CLI, accesibilidad estática de contraste/foco y pruebas SDL de entrada, pausa de solo lectura, selector, foco de teclado, pestañas, seguimiento en la pestaña Estructura, columnas de familia del tracker y creación de universo experimental. Con CMake se añaden `x11-ui` (prueba real bajo Xvfb con clics, selector, pestaña experimental por teclado, redimensionado, guardado + hash y reinicio si `Xvfb` y `xdotool` están instalados), `wayland-smoke` (Weston headless aislado a escalas 1 y 2 si `weston` está instalado) y, para el segundo motor, `alt-tests`, `alt-cli`, `prototype17-check` y `alt-ui-x11` (Xvfb propio con X11 forzado y sin `WAYLAND_DISPLAY`). Para sanitizadores:

```sh
cmake -S . -B build-sanitize -G Ninja -DLIFE_GRAPHICS=OFF -DLIFE_SANITIZE=ON -DCMAKE_BUILD_TYPE=Debug
cmake --build build-sanitize
ASAN_OPTIONS=detect_leaks=1 ctest --test-dir build-sanitize --output-on-failure
```

LeakSanitizer funciona en las pruebas de motor, CLI, accesibilidad y SDL con driver dummy. En X11 real, `detect_leaks=1` señala una fuga externa de `libX11` (`_Xutf8TextListToTextProperty`, 2×51 bytes) ajena al proyecto; el repositorio incluye `tests/lsan.supp` para suprimirla:

```sh
ASAN_OPTIONS=detect_leaks=1 LSAN_OPTIONS=suppressions="$PWD/tests/lsan.supp" \
  xvfb-run -a ./build-san-sdl/life-sim --video-driver x11 --renderer software --ui-frames 3
```

### Wayland aislado en Arch Linux

Para ejecutar pruebas en un compositor Wayland aislado (sin tocar la sesión de escritorio) instala Weston:

```sh
sudo pacman -S --needed weston
```

Smoke test headless aislado (escalas 1 y 2; el mismo que ejecuta `ctest` y la CI):

```sh
bash tests/test_wayland.sh build-linux/life-sim
```

O manualmente:

```sh
export XDG_RUNTIME_DIR="$(mktemp -d)"; chmod 700 "$XDG_RUNTIME_DIR"
weston --backend=headless-backend.so --socket=wayland-life --idle-time=0 &
export WAYLAND_DISPLAY=wayland-life SDL_VIDEODRIVER=wayland
./build-linux/life-sim --video-driver wayland --ui-frames 3
```

Validado localmente con Weston 15.0.1 headless aislado a escalas 1 y 2 (`bash tests/test_wayland.sh build-linux/life-sim`: `SDL video: wayland`, `SDL renderer: opengl`). Las capturas, la interacción y las mediciones de interfaz se hicieron en Xvfb aislado, sin abrir ventanas en la sesión de escritorio. HiDPI multipantalla real queda pendiente de hardware con varios monitores.

Validación X11 aislada con Xvfb (no usa la sesión gráfica del usuario):

```sh
Xvfb :99 -screen 0 1440x900x24 -nolisten tcp -ac &
DISPLAY=:99 ./build-linux/life-sim --video-driver x11 --renderer software --scenario reaccion
DISPLAY=:99 import -window root captura.png
python3 tests/test_x11.py build-linux/life-sim assets/fonts
```

Para Wayland se usa `--video-driver wayland` en una sesión con compositor (por ejemplo Weston headless en CI, que usa SDL3 del sistema, construye SDL3_ttf y ejecuta el smoke test aislado). En este entorno se validó X11 bajo Xvfb, el escalado mínimo 820×560 y Wayland aislado con Weston headless a escalas 1 y 2; toda la validación Wayland local usa Weston aislado, sin abrir ventanas en la sesión de escritorio (ver [docs/estado.md](docs/estado.md)).

## Ejecutar sin ventana

```sh
./build-linux/life-sim --headless --width 256 --height 256 --seed 42 --steps 1000 --check
./build-linux/life-sim --headless --mode control --flux 16 --mutation 500 --steps 1000 --csv control.csv --every 50 --save world.life
./build-linux/life-sim --headless --load world.life --steps 500 --save continued.life
./build-linux/life-sim --headless --scenario reaccion --steps 5 --check
./build-linux/life-sim --headless --width 24 --height 24 --density 350 --collective --steps 40 --check
./build-linux/life-sim --headless --width 24 --height 24 --density 450 --structural-copy --steps 60 --check
./build-linux/life-sim --headless --width 48 --height 48 --density 450 --heat 12 --seed 7 --extended --steps 300 --check --csv extended.csv
./build-linux/life-sim --headless --width 24 --height 24 --density 450 --seed 3 --extended --compartments --steps 60 --check
./build-linux/life-sim --headless --width 24 --height 24 --density 450 --heat 6 --seed 3 --open-energy --reservoir 80 --supply-xfer 4 --steps 60 --check
./build-linux/life-sim --headless --width 16 --height 16 --density 350 --extended --supply-mode constant --reservoir 20 --supply-rate 2 --supply-xfer 4 --steps 100 --check
./build-linux/life-sim --headless --width 32 --height 32 --density 450 --spatial-energy --reservoir 200 --supply-xfer 4 --supply-zone left --sink-zone right --sink-rate 2 --steps 120 --check
./build-linux/life-sim --headless --scenario experimental-integrado --steps 120 --check
./build-linux/life-sim --headless --scenario quimica-estructural --steps 120 --check
./build-linux/life-sim --headless --scenario topologia-periodica --steps 20 --check
./build-linux/life-sim --headless --scenario experimental-integrado-estructural --steps 120 --check
./build-linux/life-sim --headless --width 24 --height 24 --density 24 --heat 12 --mutation 25 --spatial-energy --supply-targeted --reservoir 60 --supply-xfer 16 --supply-zone left --steps 120 --check
./build-linux/life-sim --headless --width 24 --height 24 --density 0 --heat 0 --mutation 0 --boundary periodic --structural-chem --seed-structure chain --structure-size 7 --supply-targeted --supply-mode finite --reservoir 60 --supply-xfer 16 --supply-zone center --steps 120 --check
./build-linux/life-sim --headless --width 24 --height 24 --density 0 --heat 0 --mutation 0 --boundary periodic --structural-chem --seed-structure chain --structure-size 7 --no-transport --no-diffusion --no-reactions --no-bonds --steps 60 --every 1 --csv /tmp/metrics.csv --track-csv /tmp/track.csv --check
./build-linux/life-sim --help
```

`--scenario ID` abre uno de los escenarios reproducibles (`primeros-pasos`, `reaccion`, `enlaces`, `difusion`, `copia`, `disperso`, `ramificacion`, `carga`, `experimental-base`, `experimental-extendido`, `frontera`, `reservorio`, `experimental-integrado`, `quimica-estructural`, `topologia-periodica`, `experimental-integrado-estructural`, `propiedades-enlace`, `seguimiento-fragmentos`). `--collective` activa la fase experimental de movimiento rígido de grupos enlazados, `--structural-copy` la copia estructural por plantilla con mutación por pérdida de enlace, `--extended` la química extendida con D trivalente y carga útil, `--carried` el transporte de carga, `--reorganize` la migración local de enlaces, `--compartments` las paredes térmicas de grupos enlazados, `--open-energy` el reservorio externo de energía útil (con `--supply-mode finite|constant|variable`, `--reservoir`, `--supply-rate`, `--supply-period`, `--supply-xfer`) y `--spatial-energy` el entorno espacial (`--supply-zone`, `--sink-zone`, `--sink-rate`), `--structural-chem` la química estructural, `--supply-targeted` el suministro dirigido dentro de la zona, `--bond-props` las propiedades de enlace dependientes de componentes y `--bond-accounting` la contabilidad exacta de la energía de enlace incidente en la química estructural; además `--seed-structure ring|chain --structure-size N` siembra una estructura inicial controlada en modo disperso para experimentos de mantenimiento, y `--track-csv FILE` (requiere `--headless`) con `--track-site X,Y` o una estructura sembrada exporta el seguimiento observacional individual (tick, track_id seleccionado, active, size, bonds, cycles, a/b/c/d, charge, heat, internal, energy, bond_energy, splits, merges, moves, family_active, primary_active, root_active, family_size, last_active_tick, agregados de familia `family_*` y desgloses explícitos de la raíz original `root_*` y de los descendientes activos `descendant_*`; la selección puede ser un descendiente cuando la raíz se pierde). Las tasas externas y `--supply-period` se miden por unidad de tiempo virtual y se reparten entre subpasos; ver [docs/modelo.md](docs/modelo.md). Ninguna se activa por defecto y no alteran la trayectoria ni los hashes de los mundos existentes. Las copias estructurales, la química extendida, los compartimentos y la energía externa son mecanismos diseñados, no evidencia de emergencia espontánea. El CSV de métricas (101 columnas; las existentes conservan su orden) incluye `d_sites`, `charge`, `cycles`, `branched`, `boundary_edges`, `reservoir`, `reservoir_initial`, `reservoir_inflow`, `reservoir_supplied`, `external_inflow_units`, `external_supply_units`, `supply_events`, `heat_max`, `diffusion_events`, `wall_blocked_edges`, `permeable_boundary_edges`, `interior_regions`, `exterior_regions`, `periodic_regions`, `interior_sites`, `exterior_sites`, `periodic_sites`, `interior_heat`, `exterior_heat`, `periodic_heat`, `largest_interior`, `heat_sink_events`, `heat_sink_units`, `supply_attempts`, `supply_rejected_zone`, `supply_rejected_full`, `supply_rejected_ineligible`, `struct_incorporations`, `struct_releases`, `struct_transmutes`, `struct_events` y los contadores de eventos por fase. Los mundos con reservorio externo usan guardado v3; los que activan entorno espacial usan v4 (solo añade las zonas y la tasa del sumidero); los de propiedades de enlace (incluida la contabilidad exacta) usan v5; v1–v4 se cargan sin cambios.

## Escenarios guiados y universo experimental

| # | Escenario | Qué observar |
|---|---|---|
| 1 | Primeros componentes y movimiento | Transporte de A, B y C libres; conservación de masa; flechas de desplazamiento |
| 2 | Reacción A + B → C con liberación de calor | Transformación aceptada, calor +1, reacción inversa posterior; energía total constante |
| 3 | Formación y ruptura de enlaces | Enlaces ya presentes y nuevos; vista Estructuras con grupos conectados |
| 4 | Difusión térmica | Bandas de calor que se suavizan con corrección entera; flechas de difusión y escala |
| 5 | Copia programada con herencia y mutación | Nacimientos de R, gen de dos bits, mutaciones y linaje; control diseñado, no emergencia |
| 6 | Mundo disperso para estudiar organización | Grupos enlazados sin R ni nacimientos; organización local que no demuestra replicación |
| 7 | Química extendida: ramificación con D trivalente | A + B junto a un enlace forma D sin liberar calor; D con tres enlaces ramifica la red; al perder enlaces se relaja a C y carga |
| 8 | Química extendida: carga útil y trabajo | El grupo gasta su carga al moverse (convertida en calor); D → C carga un sitio; un enlace puede pagarse con carga |
| 9 | Universo experimental · química base | Materia dispersa 64×64 sin estructuras diseñadas; exploración libre y comparación |
| 10 | Universo experimental · química extendida | La misma materia dispersa 64×64 con D, carga y trabajo; comparación con la base usando la misma semilla |
| 11 | Frontera térmica: compartimentos enlazados | Un anillo de C enlazados rodea un interior caliente; con `--compartments` la frontera bloquea la difusión y el calor interior permanece retenido; las paredes se dibujan en turquesa en Estructuras |
| 12 | Reservorio externo de energía útil | Universo abierto con 200 unidades de energía útil; el reservorio transfiere carga (nunca calor), se agota y el balance global con el reservorio se conserva; Detalles y Serie muestran el reservorio |
| 13 | Universo experimental · mecanismos integrados | Mundo cerrado 64×64 disperso con química extendida, carga transportada, colectivo, reorganización, compartimentos, reservorio constante y entorno espacial (suministro a la izquierda, sumidero contable a la derecha), sin copia estructural activa; regiones interiores y zonas energéticas visibles |
| 14 | Química estructural en sitios enlazados | Dímeros y estructuras controladas que incorporan materia libre, liberan A + B usando carga o intercambian tipo con un vecino libre conservando enlaces, masa y energía |
| 15 | Compartimentos: bandas periódicas y región delimitada | Mundo periódico con dos paredes que lo atraviesan (bandas periódicas) y un anillo cerrado que encierra un interior caliente; la vista Estructuras y Detalles distinguen ambos casos |
| 16 | Universo experimental · integrado con química estructural | Extiende el universo integrado con química estructural y suministro dirigido uniforme en la zona izquierda; contabiliza intentos, rechazos y eventos estructurales sin copia estructural |
| 17 | Enlaces dependientes de los componentes | Dímero A-B fuerte (peso 2), A-A incompatible, cadena C-D que intercambia carga y racimo con D de grado 3 con enlaces tensos frente a estables |
| 18 | Seguimiento: pérdida frente a fragmento | Anillo enlazado de C que puede romperse, dividirse y reformarse; `G` y la pestaña Estructura distinguen identidad original, familia/fragmento activo y extinción |

En el selector, los escenarios 1–8, 11, 12, 14, 15, 17 y 18 aparecen en **Aprendizaje guiado** (catorce tarjetas guiadas con semilla fija y guía) y los escenarios 9, 10, 13 y 16 son los universos experimentales. En la pestaña **Universo experimental** del selector también puedes ajustar densidad (200/450/700 por mil), calor inicial (0/12/40), semilla (`−`/`+`), química base o extendida, reservorio (ninguno/finito/constante/variable), mecanismos activos y entorno espacial, y pulsar **Crear universo** para generar un mundo 64×64 con esa configuración. Los escenarios no fabrican organismos ni replicación espontánea; la química extendida es un mecanismo diseñado y opcional.

## Experimentos

```sh
python3 experiments/run.py --binary build-linux/life-sim --output experiments/results/my-run --size 48 --steps 300 --every 30 --seeds 1 2 3 4 5
python3 experiments/summarize.py experiments/results/my-run
python3 experiments/emergence.py --binary build-linux/life-sim --output experiments/results/my-emergence --size 48 --steps 300 --every 30 --seeds 1 2 3 4 5
python3 experiments/collective_sensitivity.py --binary build-linux/life-sim --output experiments/results/collective_sensitivity.csv --duration 120 --seeds 1 2 3 4 5 6 7 8 9 10 --sizes 24 48 96 --substeps 1 2 4
python3 experiments/structural_copy.py --binary build-linux/life-sim --output experiments/results/structural_copy --seeds 1 2 3 4 5 6 7 8 9 10 --steps 300
python3 experiments/extended_chemistry.py --binary build-linux/life-sim --output experiments/results/extended_chemistry.csv --steps 300 --seeds 1 2 3 4 5 6 7 8 9 10 --sizes 48 96 --boundaries periodic closed
python3 experiments/prototype_compartments.py --output experiments/results/prototype_compartments.csv
python3 experiments/prototype_struct_chem.py --output experiments/results/prototype_struct_chem.csv --fixtures-output experiments/results/prototype_struct_chem_fixtures.csv --repeats 200
python3 experiments/reservoirs_and_boundaries.py --binary build-linux/life-sim --output experiments/results/reservoirs_and_boundaries.csv --summary experiments/results/reservoirs_and_boundaries_summary.csv --perf-output experiments/results/reservoirs_performance.csv
python3 experiments/spatial_regions.py --binary build-linux/life-sim --output experiments/results/spatial_regions.csv --summary experiments/results/spatial_regions_summary.csv --perf-output experiments/results/spatial_performance.csv
python3 experiments/maintenance.py --binary build-linux/life-sim --output experiments/results/maintenance.csv --summary experiments/results/maintenance_summary.csv
python3 experiments/structure_tracking.py --binary build-linux/life-sim --output experiments/results/structure_tracking.csv --summary experiments/results/structure_tracking_summary.csv --seeds 1 2 3 4 5
python3 experiments/prototype_struct_interactions.py --output experiments/results/prototype_struct_interactions.csv --fixtures-output experiments/results/prototype_struct_interactions_fixtures.csv --symmetry-output experiments/results/prototype_struct_interactions_symmetry.csv --repeats 100 --sweeps 3
python3 benchmarks/run.py --binary build-linux/life-sim --output benchmarks/results/my-machine.csv --steps 100 --repeats 3
python3 benchmarks/ui_frames.py --binary build-linux/life-sim --output experiments/results/ui_frames.csv --frames 300
```

`prototype_struct_chem.py` compara cuatro reglas locales de química estructural sobre cinco estructuras controladas antes de justificar `--structural-chem` (conservación exacta, valencia, grafo de enlaces y tiempo). `emergence.py` aplica criterios predefinidos de persistencia, mantenimiento, recambio de componentes, recuperación tras perturbación y replicación estructural independientes de la posición, separando el control programado de los mundos dispersos. `structural_copy.py` ejecuta los controles positivos y negativos de la fase experimental de copia estructural. `extended_chemistry.py` compara base, extendida, colectivo, carga transportada y reorganización con la misma configuración inicial y verifica el balance de carga, la restricción de energía química útil y las reglas de cada fase. `reservoirs_and_boundaries.py` compara universo cerrado, reservorio finito, suministro constante y variable (10 semillas) y compartimentos activados/desactivados (5 semillas), verifica conservación global incluyendo el reservorio y la energía útil ajustada, y perfila las fases nuevas. `spatial_regions.py` estudia regiones delimitadas frente a permeables, topología periódica (bandas que cruzan el toro frente a anillos cerrados), el entorno energético espacial con sumideros contables, controles de suministro aleatorio/dirigido con energía efectivamente equivalente (reservorio finito agotado) y combinaciones integradas con química estructural (140 corridas con 5 semillas), verificando en cada muestra conservación, identidad de carga, energía útil ajustada no creciente, contabilidad de intentos y partición de regiones. `maintenance.py` compara estabilidad pasiva, degradación, recuperación de enlaces, recambio de componentes y crecimiento en estructuras sembradas y mundos dispersos con distintos suministros y perturbaciones contabilizadas (45 corridas), sin atribuir mantenimiento autónomo ni replicación. `structure_tracking.py` revisa esos experimentos midiendo la agrupación inicial concreta (40 corridas, 8 condiciones × 5 semillas): incluye controles aislados de crecimiento (densidad 0), recuperación tras perturbación, recambio de composición, energía/carga del tracker y comparación con los totales globales; en el anillo con enlaces activos la estructura original cae de 24 a 2 sitios aunque el mundo conserve 19 sitios enlazados, y en el mundo disperso la cadena sembrada queda en 4 sitios mientras el total global crece a 130, por lo que el crecimiento global no se atribuye a la estructura inicial. `prototype_struct_interactions.py` compara químicas estructurales con formación de enlaces y reorganización sobre 8 fixtures (4 modos × 100 repeticiones) comprobando masa, composición, energía, carga, valencia, vacíos y simetría de enlaces, y audita la liberación en las cuatro direcciones; no sustituye a los mecanismos previos, que se conservan como referencias. Los resultados de referencia, incluidos los negativos, y su interpretación están en [docs/experimentos.md](docs/experimentos.md).

## Tipografía y licencia

La interfaz usa **Liberation Sans** (Regular y Bold), incluida en `assets/fonts/` bajo SIL Open Font License 1.1; el texto de la licencia está en `assets/fonts/LiberationSans-LICENSE.txt`. Procede de los paquetes `ttf-liberation` del sistema (según la licencia incluida: datos digitalizados con copyright de Google Corporation y Red Hat, Inc.). Se renderiza con SDL3_ttf cuando está disponible; si no se encuentra, el programa avisa y recurre al texto de depuración de SDL. Las rutas de búsqueda incluyen `LIFE_FONT_DIR`, `assets/fonts`, rutas relativas al ejecutable instalado (`../share/vida-artificial/fonts`) y directorios habituales de Liberation Sans. La caché de texturas de texto tiene un tamaño acotado de 1024 entradas y sustituye una entrada con un cursor circular cuando se llena, sin vaciar toda la caché.

## Documentación

- [Modelo, eventos y balances](docs/modelo.md)
- [Decisiones, arquitectura y límites](docs/decisiones.md)
- [Experimentos, criterios y resultados](docs/experimentos.md)
- [Estado, validación y pendientes](docs/estado.md)
- [Protocélulas abstractas: especificación, criterios y resultados (fase 23)](docs/protocelulas.md)

Capturas reales tomadas en X11 bajo Xvfb (ventana 1360×860 salvo la compacta) con el binario actual:

- [Selector · Aprendizaje guiado](docs/capturas/01-selector-escenarios.png) y [selector · Universo experimental](docs/capturas/02-selector-experimental.png)
- [Escenario de reacción](docs/capturas/03-reaccion-paso.png), [ramificación con D](docs/capturas/04-ramificacion.png) y [carga útil](docs/capturas/05-carga.png)
- [Difusión térmica](docs/capturas/06-difusion-calor.png) y [estructuras enlazadas](docs/capturas/07-estructuras-grupo.png)
- [Pestaña Serie en un universo extendido](docs/capturas/08-serie.png), [ayuda](docs/capturas/09-ayuda.png) y [ventana mínima 820×560](docs/capturas/10-compacto-820x560.png)

## Tercer módulo experimental (`pc-sim`) — fase 23

Además de LifeWorld y AltWorld (ambos conservados sin cambios), el repositorio incluye un
**tercer motor C17 independiente** para investigar protocélulas abstractas como
configuraciones de materia sin agentes privilegiados: `include/pc.h`, `src/pc/` y CLI
`pc-sim`. Tiene componentes de membrana X/Y, almacén químico Z/W, plantilla/complemento
P/Q, enlace/ruptura con potencial y barrera, atenuación local de flujo en enlaces de
membrana, ciclo local Z↔W sin ruta calor→carga, copia local Q–Q junto a plantilla con
coste de carga, suministro/sumidero contabilizados, auditoría exacta y guardado `PC23`.
La especificación, los criterios preinscritos y los resultados (incluidos los negativos)
están en [docs/protocelulas.md](docs/protocelulas.md). En resumen: los mecanismos
funcionan por separado en fixtures diseñados, pero en mundos dispersos no aparecen
compartimentos cerrados (0/5) ni copia con plantilla (0/5), el mantenimiento dependiente
de flujo no se demuestra y no se declara vida, herencia ni evolución; el prototipo se
detiene como referencia experimental separada, sin UI SDL3.
