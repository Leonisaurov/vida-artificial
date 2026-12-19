# Universo fisicoquímico continuo (`cont-sim`, `cont-ui`)

Nuevo motor **separado** (fase 25). Los motores de fases 1–24
(`life-sim`, `alt-sim`, `pc-sim` y sus UIs) se conservan intactos como
referencia histórica; no se adaptan sus cuadrículas ni se mezclan estados.

## 1. Comparativa previa (decisión de diseño)

| Enfoque | Qué tomamos | Qué no tomamos / por qué |
|---|---|---|
| **Particle Lenia / turmite continuo** | Interacción por radio con funciones de crecimiento por especie; comportamientos colectivos emergentes sin autómata celular | Kernel funcional con parametrización infinita: difícil contabilidad energética exacta. Se conserva la idea de potencial por distancia por par de especies. |
| **JohnnyVon** | Partículas discretas con brazos direccionales, estados internos y autoensamblaje/copia local; prueba de que leyes locales simples bastan para replicación *diseñada* | Máquina de estados *ad hoc* orientada a copiar una plantilla dada. Aquí la copia, si aparece, debe ser consecuencia de afinidades+energía, no de un autómata de copia. |
| **Squirm3** | Partículas con orientación que se arrastran, fuerzas de alineación y cohesión; movimiento colectivo | Sin química ni contabilidad; por sí solo no ⇐ organización sostenida con balance. |
| **Dinámica molecular simplificada (MD)** | Integración velocity-Verlet/semiimplícita, potenciales por pares, colisiones elásticas, conservación de momento, termostato por reservorio contabilizado | Potencial único tipo Lennard-Jones no tiene valencia ni catálisis. Se combina con afinidades direccionales y estados internos. |
| **Partículas con afinidades direccionales** | Brazos/orientación (`theta`), compatibilidad angular, valencia máxima | No basta: sin energía interna reversible el autoensamblaje es decorativo. |
| **Química artificial** | Reacciones locales bimoleculares catalíticas contadas: `A+B(+cat)->C+D` con balance de energía interna | Ninguna función global reconoce organismos ni crea descendientes gratis; toda reacción conserva masa (suma de masas) y contabiliza `ΔE_int`. |

**Síntesis:** MD simplificada + afinidades direccionales + energía interna
por partícula + reacciones locales catalíticas, en espacio continuo 2D
periódico. Sin cuadrícula como sustrato físico: el hash espacial es solo un
índice de búsqueda de vecinos, reconstruible y sin semántica física.

## 2. Qué está incorporado explícitamente vs qué sería emergente

### Incorporado explícitamente (reglas, no emergencias)
- Partículas A/B/C/D con masa (1000/1500/1200/1300 milli-u), radio y carga fija por especie.
- Potencial de núcleo duro repulsivo, enlace armónico con pozo −2, coste de formación desde `e_int`.
- Tabla de afinidades direccionales (A–B, B–C, B–D enlazan; A–A/B–B no) y alineación por torque.
- Reacción local `A+B → C+D` solo entre enlazados, con activación desde `e_int` y calor exotérmico fijo.
- Browniano (reservorio externo contabilizado) y amortiguación viscosa → calor local.

### Emergente si se observa (no está programado)
- Autoensamblaje de grupos, persistencia/diversidad estructural, movimiento colectivo.
- Catálisis sostenida más allá del par enlazado, copia de estructuras, replicación con herencia.
- Selección entre variantes estructurales.

**Ninguno de estos fenómenos emergentes se declara demostrado.** No existe función que reconozca organismos ni genere descendientes; no hay copia ni mutación heredable implementadas en esta primera entrega. Fragmentación, crecimiento pasivo por enlaces y reacción química se distinguen de replicación.

## 3. Contabilidad (sin correcciones arbitrarias)
Masa total por especie se cuenta en enteros. Energía: cinética + potencial de enlaces + interna + térmica, con trabajo browniano restado explícitamente en el drift auditado. El drift **se reporta, no se corrige**. En `experiments/cont_phase25.py` (13 corridas) la masa se conserva 13/13 y la deriva por partícula con browniano por defecto (0.04) queda entre −0.002 y 0.40 según condición; sin enlaces es ≈0.01. En `dt` vs `dt/2` el comportamiento cualitativo es estable (misma conservación, deriva acotada). El control sin enlaces no forma estructura.

Hallazgo negativo honesto: el escenario sembrado (anillo diseñado) apenas enlaza (0–1 enlaces en 600 pasos) porque el anillo inicial está demasiado separado para la afinidad direccional; no se ha forzado el positivo ajustando el sembrado tras ver el resultado.

## 4. Uso
```sh
./build-linux/cont-sim --particles 300 --steps 600 --seed 7 --check
./build-linux/cont-sim --scenario seeded --steps 600 --seed 7 --check
./build-linux/cont-ui --particles 400 --seed 7
python3 experiments/cont_phase25.py
python3 benchmarks/cont_bench.py
```
Guardado `CT25` verificado por checksum de cabecera. `cont-ui`: espacio pausa, `.` paso, `+/−` velocidad, rueda zoom, arrastrar desplaza, clic inspecciona, `D` detalles opcionales, `H` ayuda, `S/L` guarda/carga, `R` reinicia.

## 5. Revisión de leyes (puertos direccionales, continua fase 25)

Diagnóstico previo: la afinidad axial exigía que el eje completo apuntara a la
pareja; ocupado un enlace, no quedaban huecos de templado y el sembrado
espaciado > `bond_range` no enlazaba. Revisión mínima justificada por ese
diagnóstico, sin nuevas especies ni copia programada:

- **4 puertos por partícula** (`CONT_PORTS`, cada 90° desde `theta`), con
  ocupación única por máscara `port_used`: un puerto solo puede tomar un
  enlace a la vez, pero los puertos laterales quedan libres en una cadena.
- **Potencial de par** entre compatibles no enlazados (`pair_depth`,
  `U=-W·s²`), incluido en fuerzas y en `cont_audit`; torque axial módulo π/2.
- **Bono cooperativo** (`coop_bonus`): formar junto a un enlace existente
  libera energía extra desde `e_int`, contabilizada como calor.
- Cierre exacto de formación/ruptura/reacción (incluido rescambio de momento
  `p=mv` al cambiar masa/especie e identidad A→C, B→D).

### Experimento de templado (diseñado, no emergente)

El sembrado coloca monómeros complementarios junto a los puertos laterales
libres de una cadena A–B a `bond_eq` con `theta=0`. Es un **control diseñado**:
los monómeros llegan colocados a mano. Si se acoplan, eso demuestra que las
leyes permiten crecimiento lateral sobre una plantilla, no autorreplicación.

Resultados medidos (semillas 1,2,3,7,42,99; 3000 pasos): `largest_cluster`
27–28 (30 sin reacciones), masa conservada en todas las corridas. Sin
reacciones el crecimiento es mayor (largest 30) porque la reacción rompe
enlaces A–B y consume la plantilla: las reacciones deben seguir separadas de
cualquier afirmación de crecimiento. En disperso (300 partículas) los
clusters crecen lentamente sin templado (largest 9 a 12000 pasos); no hay
copia, herencia ni mutación declaradas. La deriva energética por partícula
es ~0,03 en disperso 600 pasos y ~0,28 en sembrado templado; se reporta,
no se corrige, y es mayor donde hay más formación cooperativa (cautela
numérica documentada, no éxito oculto).

## 6. Prueba pre-registrada: reclutamiento sin precolocación (negativa)

**Pregunta:** ¿reclutan los puertos laterales monómeros complementarios desde
un fondo común, o el templado de la sección 5 solo funcionaba porque los
monómeros llegaban precolocados a mano?

**Criterio fijado antes del barrido** (registrado en
`experiments/cont_recruit.py`): reclutamiento genuino si
`recruit.largest ≥ recruit-ctrl.largest + 4` y `recruit.largest > 16` en ≥4/6
semillas, con masa conservada. Escenarios: `recruit` (cadena + piscina A/B
uniforme) frente a `recruit-ctrl` (misma cadena/semilla; piscina A/B/C/D
aleatoria). Pools 200/600, 3000/12000 pasos.

**Resultado: 0/6 en las tres condiciones** (`experiments/results/cont_recruit.csv`,
36 comparaciones). Detalle que importa para no engañarse:

- La cadena aislada tiene tamaño 16; en `recruit` el cluster mayor final es
  14–20 según semilla/pool, es decir, **la plantilla ni siquiera se mantiene
  íntegra** cuando compite con un fondo denso (fragmentación por reacciones y
  agitación). El control aleatorio alcanza clusters equivalentes (7–21).
- Sin reacciones, `recruit` tampoco supera al control (largest 9 vs 9 a
  3000 pasos, pool 200): no es solo la reacción rompiendo la plantilla.
- El templado posterior (`seeded`, largest 28–30) sigue siendo válido como
  **crecimiento diseñado sobre plantilla precolocada**, no como reclutamiento.

**Decisión:** no se añade ningún mecanismo nuevo tras este negativo. Añadir
más leyes sin cambiar la hipótesis repetiría el patrón ya documentado. La
siguiente hipótesis con sentido —si se retoma— es anterior al reclutamiento:
estabilidad de la plantilla (que la cadena persista 16/16 sin fondo) antes
que capacidad de recluta. **Sigue sin demostrarse autorreplicación con
variación heredable, selección ni evolución.**
