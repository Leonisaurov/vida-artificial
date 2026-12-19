# Tercer módulo experimental: protocélulas abstractas (`pc-sim`, fase 23)

LifeWorld y AltWorld se conservan intactos como referencias estables (formatos,
hashes y trayectorias). Este documento fija la especificación científica, los
criterios operativos y el presupuesto **antes** de ejecutar los experimentos
de la fase 23.

## 1. Especificación científica

### Componentes (materia, no agentes)

Cada sitio de una cuadrícula 2D contiene como máximo un componente (8 bytes:
calor, tipo, enlaces, orientación, carga). Ningún tipo tiene comportamiento
global ni privilegiado: todos obedecen las mismas reglas locales.

| Tipo | Brazos (orientación 0, N/E/S/W) | Valencia | Energía interna | Masa | Composición |
|---|---|---|---:|---:|---|
| Vacío | — | 0 | 0 | 0 | — |
| X | N:1, S:3 | 2 | 2 | 1 | X |
| Y | N:1, E:3 | 2 | 2 | 1 | Y |
| Z | ninguno | 0 | 4 | 2 | Z |
| W | ninguno | 0 | 6 | 2 | Z (isómero de Z) |
| P | N:2, E:1, S:2 | 3 | 2 | 1 | P |
| Q | N:2, E:2, S:2, W:3 | 4 | 2 | 1 | Q |

Los brazos se rotan con `orient` (0..3). Clases de afinidad: `1↔3` forma enlace
fuerte de peso 3; `2↔2` forma enlace débil de peso 1; el resto no enlaza.
X/Y son unidades de membrana (X recta, Y esquina); P/Q son monómeros de
plantilla y complemento; Z/W son un par redox artificial (almacén químico) sin
brazos, incapaz de enlazarse.

### Leyes locales (programadas explícitamente)

1. **Enlace/ruptura** (`pc_try_bond`, `pc_try_break`): enlace posible si hay
   brazos enfrentados compatibles y valencia libre. Enlace de peso `w`:
   potencial `+w`, calor `+w` en el primer sitio (la formación baja el
   potencial y libera calor); umbral local `barrier_form` solo como
   disponibilidad. Ruptura: el receptor debe tener `w + barrier_break` de calor;
   se consumen `w` de calor y el potencial baja `w`.
2. **Transporte** (`pc_try_move`, `pc_try_rotate`): solo componentes libres (sin
   enlaces) se mueven a un sitio vacío (exclusión espacial) o rotan; calor y
   carga viajan con el componente.
3. **Difusión térmica y compartición de carga** (`pc_thermal_phase`,
   `pc_share_phase`): entre vecinos ocupados. Un enlace de membrana (ambos
   extremos X/Y) **atenúa localmente** el flujo: umbral mayor y fracción menor
   (calor: umbral 16, fracción 1/8 frente a 4 y 1/4; carga: umbral 6, fracción
   1/4 frente a 2 y 1/2). La selectividad depende del enlace local, no de que
   el motor reconozca una célula o región.
4. **Ciclo químico local** (`pc_try_cycle`): `Z + 3 carga → W + 1 calor`
   (interna 4→6, disipa 1); `W → Z + 2 carga` (interna 6→4, devuelve 2). Es un
   almacén disipativo: 3 unidades de carga útil producen 2 como máximo; no
   existe ruta calor→carga.
5. **Ensamble dirigido por plantilla** (`pc_try_copy`): un Q libre con carga
   ≥2 forma un enlace Q–Q (2↔2, peso 1) con un Q vecino ya unido fuertemente
   (1↔3) a una P. Cuesta 2 de carga que se convierten en calor, además del
   calor de formación del enlace. La plantilla solo orienta por afinidad local;
   no hay copia global de ninguna estructura.
6. **Suministro y sumidero contabilizados** (`pc_supply_sink_phase`): el
   reservorio externo entrega unidades de **carga útil** a sitios libres no-W
   (nunca calor); el sumidero retira calor de sitios ocupados y lo anota como
   `flow_out`. Límite opcional `supply_limit`.

### Cantidades conservadas

Libro exacto entero:

```
internal(type) + heat + charge - potential + reservoir + flow_out
  == E_inicial + R_inicial
```

`potential` es la suma de pesos de enlaces; `flow_in == supplied` informa de
la entrada externa. La auditoría por paso verifica además validez de tipos,
enlaces simétricos y compatibles, valencia, límites de calor/carga y sitios
vacíos sin energía. Los átomos X, Y, Z (Z y W comparten), P y Q se conservan
por tipo en todas las reglas.

### Qué está programado y qué se espera que emerja

Programado: las seis leyes locales y el libro contable. **No** existe tipo
`Cell`, ni función de alimentación, reproducción, mutación, aptitud, recompensa
o supervivencia; tampoco se reconoce ninguna región como protegida.

Se espera observar (no se asume): formación de cadenas y lazos de membrana,
atenuación local de flujo a través de ellos, transformaciones Z/W acopladas al
suministro, cadenas Q complementarias junto a plantillas P, y combinaciones
transitorias en mundos dispersos. La demostración controlada (fixtures
diseñados) separa mecanismos; la autoorganización se busca con materia
dispersa sin estructura inicial; la evolución exige herencia y reproducción
diferencial observables y no se afirmará sin ellas.

### Evidencia que distingue los niveles

- **Demostración controlada:** fixture diseñado (anillo, plantilla o ciclo) en
  el que una regla local produce el efecto esperado con contabilidad exacta y
  con el interruptor correspondiente apagado como control negativo.
- **Autoorganización:** aparición de la organización sin fixture desde materia
  dispersa, comparada contra las mismas semillas/composición/densidad con la
  regla apagada.
- **Evolución:** requiere linajes heredables, variación y reproducción
  diferencial medidos con observables de secuencia/linaje; no basta un
  agregado, un ciclo geométrico ni un fragmento.

## 2. Criterios operativos (fijados antes de ejecutar)

Se evalúan por corrida y se resumen por condición; "cumple" exige el umbral en
la mayoría de semillas (≥3/5 salvo indicación).

- **C1 Compartimentación:** `closed_membranes ≥ 1` (componente formada solo
  por X/Y con enlaces y al menos un ciclo) en la instantánea final, y al menos
  una ruptura/reformación de enlace de membrana (`membranes` presente con
  `bond_form > initial_edges` o `bond_break>0`) para hablar de dinámica. En
  mundos dispersos exige además `closed_membranes` inicial = 0.
- **C2 Captación y transformación energética:** `supplied > 0`, `cycle_zw > 0`
  y `cycle_wz > 0` en la misma corrida (o, para el fixture de ciclo, ambas
  conversiones), con `audit_ok=1` y sin que la carga total supere la entrada
  externa más la carga inicial.
- **C3 Mantenimiento dependiente de energía:** en comparación emparejada
  (misma semilla/composición/densidad) con flujo frente a sin flujo,
  `bonded_sites` final con flujo ≥ 1,5× el control sin flujo y ≥ 8; y en la
  prueba de retirada de suministro, tras 120 pasos con flujo y 120 sin él,
  `bonded_sites` final ≥ 50 % del valor intermedio y ≥ 6.
- **C4 Renovación material:** `bond_break > 0`, `moves > 0` y
  `(bond_form + bond_break) / (bonded_sites + 1) ≥ 1` con `bonded_sites > 0`.
- **C5 Formación de configuraciones relacionadas:** `copy_success ≥ 1` con
  `templates ≥ 1` y `closed_membranes ≥ 1` no exigidos simultáneamente; para
  "relacionadas" se exige `copy_success ≥ 2` y que exista al menos un
  componente de plantilla P/Q final (`templates ≥ 1`). Se distingue de un
  agregado cualquiera porque el enlace Q–Q solo puede formarse por la regla de
  copia junto a una plantilla emparejada.
- **C6 Herencia (estricta, no evaluable plenamente con este prototipo):**
  exige ≥2 generaciones de cadenas complementarias con la secuencia de
  orientaciones heredada y un observable de linaje. El prototipo solo aporta
  evidencia parcial (plantilla persistente + `copy_success`); **no se
  declarará herencia**.
- **C7 Variación (estricta):** exige ≥2 variantes de patrón de plantilla
  distinguibles dentro del mundo y análisis de su procedencia local. Solo se
  reporta `distinct_sigs` global y copias con orientación libre; **no se
  declarará variación heredable**.
- **C8 Reproducción diferencial (estricta):** exige linajes con herencia y
  variación y diferencias reproductivas medibles; **no evaluable** con estos
  observables, no se declara.

La aparición de agrupaciones, ciclos geométricos o fragmentos no se cuenta
como replicación ni como evolución.

## 3. Presupuesto computacional y conjunto finito de experimentos

Cota prevista: ≤ 180 corridas, mundos ≤ 32×32, ≤ 200 pasos por corrida,
tiempo total < 120 s en un hilo; sin ampliar horizontes ni reglas tras ver los
resultados.

- **Bloque A — validación de mecanismos por separado (fixtures diseñados):**
  12 condiciones × 5 semillas, 100–150 pasos, 16×16: anillo con flujo
  selectivo on/off, ciclo Z/W on/off, plantilla con copia on/off, sin
  plantilla y sin carga. 60 corridas.
- **Bloque B — combinaciones parciales y completa (materia dispersa):** 7
  condiciones (ninguna, solo frontera, solo ciclo, solo información, frontera
  + ciclo, frontera + información, ciclo + información, completa) × 5 semillas,
  24×24, densidad 250‰, composición XYZPQW, 160 pasos, presupuesto 80 con
  suministro 2/2 y sumidero 1/4. 40 corridas.
- **Bloque C — aparición espontánea sin fixture:** 6 condiciones (completa con
  flujo, completa sin flujo, sin membrana, sin ciclo, sin plantilla/copia,
  controles con densidad 150 y 400) × 5 semillas, 24×24, 200 pasos. 30
  corridas.
- **Bloque D — mantenimiento y retirada de flujo:** 5 semillas, 24×24, 120
  pasos con flujo + 120 sin flujo (guardado/carga). 10 corridas (2 fases).
- **Bloque E — rendimiento/determinismo:** 3 tamaños (32, 64, 128), 100 pasos,
  2 repeticiones, y round-trip de guardado. ≤ 10 corridas.

Total ≤ 150 corridas. Si un resultado es ambiguo se registra como tal; no se
modifican las reglas ni se prolongan experimentos para obtener positivos.

## 4. Resultados de la fase 23 (ejecutados una sola vez con el presupuesto anterior)

Salida reproducible: `python3 experiments/pc_phase23.py` (requiere `build-linux/pc-sim`).
CSV en `experiments/results/pc_phase23_{mechanisms,matrix,spontaneous,maintenance,benchmark,summary}.csv`.
Se obtuvieron 140 filas (A 50, B 40, C 35, D 10, E 5; el bloque E repite dos veces cada
tamaño y el round-trip tiene dos filas) y **140/140 con `audit_ok=1`**; 0 violaciones del
libro exacto. No se ampliaron semillas, pasos ni reglas tras ver los resultados.

### Bloque A — mecanismos por separado (fixtures diseñados, 5 semillas)

| Condición | Evidencia (mediana) | Lectura |
|---|---|---|
| `ring_flux_selective` vs `ring_no_flux` | `heat_blocked` 180 vs 0; `heat_diffused` 17 vs 18; `bonded_sites` 15/15 | La frontera de membrana atenúa el flujo térmico local (`heat_blocked > 0` en 5/5 semillas); no se observó `charge_blocked` en este horizonte (el gradiente de carga fue pequeño). |
| `ring_dynamic_break` | `closed_membranes=1` en 4/5, `bond_form` 20, `bond_break` 5 | Un anillo diseñado se rompe y reforma parcialmente manteniendo membrana cerrada en 4/5; es dinámica de la regla local, no mantenimiento autónomo. |
| `cycle_on` vs `cycle_off` | `cycle_zw` 4 vs 0, `cycle_wz` 5 vs 0 | El ciclo Z↔W se activa con el interruptor y se apaga en el control; el libro exacto se conserva (almacén disipativo, sin calor→carga). |
| `template_copy_on` | `copy_success` ≥1 en 4/5, mediana 1; `copy_attempts` 6, `copy_rej_template` 1 | La copia local Q–Q exige plantilla P-Q emparejada y gasta 2 de carga; en el fixture estático la copia ocurre en 4/5 (el límite de sitios/energía bloquea el resto). |
| `template_copy_off` y `template_off` | `copy_success=0`; `template_off` rechaza 76 intentos por falta de plantilla | Controles negativos correctos: sin regla o sin plantilla no hay copia. |
| `template_dispersed_no_charge` | `copy_success=0`, `copy_rej_template` 49 | Sin plantilla emparejada ni carga no aparece copia espontánea. |
| `cycle_dispersed_on` | `cycle_zw` 1, `cycle_wz` 1 (mediana), `cycle_zw>0` en 3/5 | En materia dispersa Z con suministro el ciclo ocurre con menor frecuencia; no forma compartimentos. |

La comprobación de conservación exacta incluye el libro global, la simetría y
compatibilidad de enlaces, la valencia, los átomos por tipo y los límites de calor/carga
(`pc_audit`). El guardado `PC23` conserva el estado y reproduce la misma trayectoria
(round-trip del bloque E: `deterministic=1`).

### Bloques B y C — combinaciones y mundos dispersos sin fixture (5 semillas)

| Bloque | Condición | C1 (cerrada) | C2 (energía) | C4 (renovación) | C5 (copia≥2 + plantilla) | `bonded_sites` | `closed_membranes` | `copy_success` |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| B | `none` | 0/5 | 0/5 | 0/5 | 0/5 | 0 | 0 | 0 |
| B | `boundary_only` | 0/5 | 0/5 | 2/5 | 0/5 | 10 | 0 | 0 |
| B | `cycle_only` | 0/5 | 5/5 | 0/5 | 0/5 | 0 | 0 | 0 |
| B | `info_only` | 0/5 | 0/5 | 4/5 | 0/5 | 13 | 0 | 0 |
| B | `boundary_cycle` | 0/5 | 5/5 | 3/5 | 0/5 | 8 | 0 | 0 |
| B | `boundary_info` | 0/5 | 0/5 | 4/5 | 0/5 | 32 | 0 | 0 |
| B | `cycle_info` | 0/5 | 5/5 | 4/5 | 0/5 | 18 | 0 | 0 |
| B | `full` | 0/5 | 5/5 | 4/5 | 0/5 | 35 | 0 | 0 |
| C | `full_flow` | 0/5 | 5/5 | 5/5 | 0/5 | 39 | 0 | 0 |
| C | `full_no_flow` | 0/5 | 0/5 | 5/5 | 0/5 | 30 | 0 | 0 |
| C | `no_membrane` | 0/5 | 5/5 | 5/5 | 0/5 | 17 | 0 | 0 |
| C | `no_cycle` | 0/5 | 0/5 | 3/5 | 0/5 | 36 | 0 | 0 |
| C | `no_template` | 0/5 | 5/5 | 5/5 | 0/5 | 10 | 0 | 0 |
| C | `density_150` | 0/5 | 5/5 | 3/5 | 0/5 | 13 | 0 | 0 |
| C | `density_400` | 0/5 | 5/5 | 5/5 | 0/5 | 67 | 0 | 0 |

- **C1 (compartimentación espontánea): no cumple en ningún mundo disperso** (0/5 en
  todas las condiciones; ni un solo `closed_membranes`). Los anillos solo aparecen en el
  fixture diseñado. La membrana no se cierra en estos horizontes.
- **C2 (captación/transformación): cumple 5/5 en las condiciones con ciclo y suministro**
  (`cycle_zw` y `cycle_wz` > 0), y 0/5 sin ciclo o sin flujo. Es un efecto directo del
  mecanismo local, no de organización.
- **C4 (renovación material): cumple en la mayoría de condiciones con enlaces** (enlaces
  se forman y rompen, hay movimiento), pero no implica mantenimiento de una configuración
  concreta.
- **C5 (configuraciones relacionadas por plantilla): no cumple 0/5** en ningún mundo
  disperso, con `copy_attempts>0` en 5/5 de las condiciones con `info`/`full` pero
  `copy_success=0`: no aparecen plantillas P-Q emparejadas estables que permitan copiar.
- **C3 (mantenimiento dependiente de energía):** la ventaja de flujo frente a no flujo solo
  se cumple en 1/5 semillas (no mayoría); la prueba de retirada de suministro pasa 5/5 en
  `bonded_sites` (mediana 30→39/48→53/etc. por semilla), pero los enlaces siguen creciendo
  sin flujo y el control `full_no_flow` conserva 30 enlazados; por tanto **no se interpreta
  como mantenimiento dependiente de energía**.
- **C6–C8 (herencia, variación heredable, reproducción diferencial): no evaluables con
  este prototipo y no se declaran.** Las copias locales Q–Q existen solo en fixtures
  estáticos (4/5) y no forman linajes ni secuencias heredadas en mundos dispersos.

### Bloque E — rendimiento y determinismo

`pc-sim` 100 pasos, densidad 250‰, composición XYZPQW, semilla 11, 2 repeticiones por
tamaño (auditoría por paso activa):
32×32 ≈ 6,2 ms (42 KiB); 64×64 ≈ 19,8 ms (168 KiB); 128×128 ≈ 78,3 ms (672 KiB).
Determinismo: hashes idénticos en las dos repeticiones (3/3 tamaños). Round-trip
`--save` → `--load` y reanudación: hash y trayectoria idénticos al cálculo directo.
Memoria total = estado (8 B/sitio) + workspace preasignado.

### Límites y lectura honesta

- 5 semillas por condición, 24×24 (16×16 en fixtures), 100–200 pasos; las medianas son
  descriptivas y no prueban ausencia general.
- Los fixtures demuestran que **cada mecanismo local funciona por separado** (atenuación
  térmica, ciclo Z/W contabilizado, copia local con coste y plantilla); no demuestran
  aparición espontánea.
- En mundos dispersos no aparecen compartimentos cerrados ni copias Q–Q; el flujo no
  mantiene preferentemente la organización; `heat_blocked` y los enlaces no se traducen
  en una célula.
- El motor no tiene tipo `Cell`, reconocimiento de regiones, aptitud, recompensa,
  mutación global, ADN ni bioquímica real. `charge_blocked` no llegó a activarse en las
  corridas ejecutadas; la atenuación de carga queda validada solo por prueba unitaria de
  umbral/función, no por una corrida con gradiente alto.

## 5. Decisión de fase 23

**Detener aquí el prototipo acotado** y conservarlo como módulo experimental separado
(`pc-sim`, `include/pc.h`, `src/pc/`, guardado `PC23`) sin integrarlo en la UI SDL3 y sin
añadir más reglas ni ampliar horizontes tras ver los resultados:

- Se cumplió el objetivo metodológico: especificación y criterios preinscritos, mecanismos
  separables con controles, libro energético exacto, fixtures vs disperso, presupuesto
  cerrado y resultados negativos documentados.
- **No se cumple C1 ni C5 en mundos dispersos**, C3 es negativo/mixto y C6–C8 no son
  evaluables. No hay evidencia de autoorganización de protocélulas, herencia ni
  reproducción diferencial; no se declara vida, evolución, metabolismo autónomo ni
  replicación.
- Integrar una UI solo tendría valor divulgativo una vez exista una configuración que
  resista el recambio; las reglas actuales no lo consiguen. LifeWorld y AltWorld siguen
  siendo las referencias estables (9/9 hashes intactos, formatos v1–v5 y ALT18 sin tocar).
- Si se retoma, el siguiente paso no es ampliar horizontes sino revisar el mecanismo de
  cierre de membrana (la unión 1↔3 y la movilidad/rotación actuales no forman lazos
  cerrados en materia dispersa) y definir un observable de linaje antes de cualquier
  nueva experimentación; no se modifica el motor para producir positivos.

## 6. Auditoría científica de la fase 24 (sin alterar las reglas)

Sin modificar `PcConfig`, `PcCounters`, `PcSite`, `pc_hash` ni el formato `PC23`,
se añadieron utilidades de solo lectura (`pc_classify_regions`,
`pc_audit_assembly_topology`, `pc_step_audited` y la bandera CLI
`--audit-out FILE`) y cuatro pruebas de regresión en `tests/test_pc.c` para
comprobar tres afirmaciones previas de este documento. Los datos reproducibles
están en `experiments/pc_phase24_audit.py` →
`experiments/results/pc_phase24_audit.csv` (45 corridas, 45/45 con
`audit_ok=1`).

### Correcciones obligatorias a la sección 1–4

1. **Atenuación térmica en `membrane_pair` (flujo tangencial frente a transversal):**
   La sección 1 decía que un enlace de membrana «atenúa localmente el flujo a
   través de ellos». En realidad, `pc_thermal_phase` y `pc_share_phase` solo
   comprobaban si existía un **enlace X–Y entre los dos sitios que intercambian
   calor o carga**, es decir, **flujo tangencial a lo largo de la pared**, no el
   cruce transversal desde el interior hacia el exterior. En el fixture de anillo
   (5 semillas), `ring_selective` frente a `ring_no_flux` dio en mediana:
   `heat_blocked_along` 581 frente a 0, `heat_across_wall_in/out` 2/12 frente a
   2/11 y `heat_blocked_across=0`. Por tanto, el `heat_blocked` reportado en la
   fase 23 (180 frente a 0) medía atenuación **tangencial**, no aislamiento
   transversal del interior del anillo.
2. **Enlaces Q–Q ordinarios frente a copia dirigida por plantilla (`pc_try_bond`):**
   La sección 2 (C5) afirmaba que «el enlace Q–Q solo puede formarse por la regla
   de copia junto a una plantilla emparejada». En realidad, `pc_try_bond` forma
   enlaces ordinarios Q–Q (`2↔2`, peso 1) **sin necesidad de P** siempre que
   `template_bonds` esté activo. En `qq_only_no_p` (solo Q, sin P,
   `template_bonds=ON`) la mediana fue `qq_bond_ordinary=48` y
   `qq_bond_template_copy=0`. Al desactivar `--no-template`
   (`qq_only_notpl_flag`) ambos cayeron a `0`, porque la bandera bloquea también
   los enlaces ordinarios Q–Q. En `pq_dispersed_nocopy` frente a
   `pq_dispersed_copy`: `qq_bond_ordinary` 11 frente a 13 y
   `qq_bond_template_copy` 0 frente a 1 (con 2/5 semillas en `0` y hasta `4` en
   la semilla 4). En `fixture_tpl_copy_on` frente a `fixture_tpl_copy_off`:
   ambos tuvieron `qq_bond_ordinary=3` y `pq_bond_ordinary=4`, con mediana
   `qq_bond_template_copy=0` (solo las semillas 1 y 5 lograron `1`).
3. **Ciclo geométrico (`closed_membranes`) frente a región cerrada (`enclosing_membranes`):**
   La métrica `closed_membranes` de la fase 23 cuenta cualquier componente X/Y
   con al menos un ciclo en su grafo, aunque sea un lazo sólido 2×2 que **no
   encierra ninguna celda interior**. Con `pc_audit_assembly_topology` y
   `pc_classify_regions`, en `xy_high_density` (5 semillas) la mediana fue
   `cycle_membranes=1` y `enclosing_membranes=0` (`interior_sites=6` en mediana
   por la geometría de borde/huecos del entorno, sin membrana que encierre el
   interior).

### Resumen cuantitativo (`experiments/results/pc_phase24_audit.csv`, medianas)

| Condición (n=5) | `cycle` / `enclosing` | `heat_blocked_along` | `heat_across` (in/out) | `heat_blocked_across` | `qq_ordinary` | `qq_copy` | `pq_ordinary` |
|---|---|---:|---:|---:|---:|---:|---:|
| `ring_selective` | 1 / 1 | 581 | 2 / 12 | 0 | 0 | 0 | 0 |
| `ring_no_flux` | 1 / 1 | 0 | 2 / 11 | 0 | 0 | 0 | 0 |
| `qq_only_no_p` | 0 / 0 | 0 | 0 / 0 | 0 | 48 | 0 | 0 |
| `qq_only_notpl_flag` | 0 / 0 | 0 | 0 / 0 | 0 | 0 | 0 | 0 |
| `pq_dispersed_nocopy` | 0 / 0 | 0 | 0 / 0 | 0 | 11 | 0 | 29 |
| `pq_dispersed_copy` | 0 / 0 | 0 | 0 / 0 | 0 | 13 | 1 | 27 |
| `fixture_tpl_copy_on` | 0 / 0 | 0 | 0 / 0 | 0 | 3 | 0 | 4 |
| `fixture_tpl_copy_off` | 0 / 0 | 0 | 0 / 0 | 0 | 3 | 0 | 4 |
| `xy_high_density` | 1 / 0 | 1923 | 0 / 10 | 0 | 0 | 0 | 0 |

**Conclusión metodológica:** las reglas de PCWorld no se modificaron para forzar
resultados positivos. El motor conserva su valor como referencia experimental
separada y auditable, y en la fase 24 se le añade únicamente una interfaz visual
(`pc-ui`) para inspeccionar directamente estos límites y el selector común
(`lab-ui`). No se declara vida espontánea, metabolismo autónomo, herencia ni
evolución.
