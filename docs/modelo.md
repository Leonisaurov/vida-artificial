# Modelo abstracto

## Espacio y unidades

La cuadrícula contiene entre 3 y 2048 sitios por lado. Cada sitio almacena un componente como máximo, una cantidad de calor entera de 32 bits y una máscara de enlaces ortogonales. Los bordes pueden ser periódicos o cerrados. El límite de tres sitios por eje evita vecinos duplicados en un mundo periódico.

Las unidades de masa, composición y energía son ficticias. La masa es la suma de las dos cantidades de composición abstracta.

| Tipo | Masa | A | B | Energía interna | Enlaces máximos |
|---|---:|---:|---:|---:|---:|
| Vacío | 0 | 0 | 0 | 0 | 0 |
| A | 1 | 1 | 0 | 3 | 1 |
| B | 1 | 0 | 1 | 1 | 1 |
| C | 2 | 1 | 1 | 3 | 2 |
| R | 2 | 1 | 1 | 5 | 0 |
| D | 2 | 1 | 1 | 4 | 3 |

C y D son isómeros de composición A+B (masa 2): C tiene energía interna 3 y valencia 2; D tiene energía interna 4 y valencia 3, y solo existe con la fase de química extendida. R existe solo en el control de copia. Su energía incluye el coste fijo de la información heredable. El estado del linaje es instrumentación y carece de efecto sobre las reglas.

## Balance

La energía total es la suma de las energías internas, el calor local, una unidad por enlace no dirigido y la **carga útil** local (0..15, un depósito abstracto de energía aprovechable; ver más abajo). Se cuentan los enlaces hacia el este y el sur una sola vez. Formar un enlace consume una unidad de calor en el extremo iniciador (o una unidad de carga útil en química extendida, si existe); romperlo devuelve una unidad de calor al extremo de menor índice y nunca devuelve carga. Una operación se rechaza si excede el calor o la carga representables.

Las reacciones libres A + B → C liberan una unidad de calor en el sitio del producto. La reacción inversa exige una unidad de calor en C y un sitio vecino vacío. Las reacciones no transforman componentes enlazados. Se conservan masa, composición y energía. En química extendida, si el par A + B libre está junto a algún sitio con enlaces, la reacción aceptada forma el isómero D sin liberar calor (A + B y D tienen ambos energía interna 4); el resto de casos sigue formando C con liberación de calor.

El transporte mueve componentes libres A, B y C hacia un vecino vacío. El calor permanece en su sitio. Los componentes enlazados y R permanecen fijos. La difusión transfiere `abs(calor_1 - calor_2) / (4 × substeps)` unidades enteras desde el sitio más caliente al más frío. Los gradientes pequeños pueden permanecer por el redondeo.

En un mundo cerrado se comprueba la igualdad entre la energía actual y la inicial. Con `--flux N` se intenta añadir hasta N unidades por unidad virtual y retirar hasta N en otro sitio. El flujo se reparte entre subpasos. Ambos flujos se registran por separado. La igualdad pasa a ser energía actual = energía inicial + entradas − salidas. La entrada se limita por los máximos representables.

## Química extendida (fase 8, opcional)

El bit opcional `LIFE_EXTENDED = 64` de `config.phases` se activa con `--extended`. Los mundos predeterminados no lo usan: no consumen números aleatorios adicionales, conservan sus trayectorias y sus hashes de referencia. No cambia el tamaño de `LifeConfig`: el bit 64 cabe en `phases` de 32 bits.

Reglas generales añadidas (todas locales y con las mismas operaciones de materia/energía):

- **Formación de D:** cuando una reacción A + B libre es aceptada y alguno de los dos sitios tiene un vecino con al menos un enlace, el producto es D (trivalente, energía interna 4) en el sitio iniciador y B desaparece, sin cambio de calor. Es una reacción catalizada por una estructura enlazada preexistente; no se exige un tipo concreto de catalizador.
- **Relajación de D:** en la fase extendida, un sitio D con grado ≤ 2 se relaja a C con probabilidad 1/24 por visita: si su carga es menor que 15, almacena una unidad de carga útil (`CHARGE`, carga +1, calor sin cambio porque la energía interna baja de 4 a 3); si la carga está llena, libera una unidad de calor (`RELAX`). Un D con grado 3 (ramificación completa) permanece estable mientras conserve sus tres enlaces.
- **Disipación de carga:** con probabilidad 1/64 por visita, una unidad de carga se convierte en una unidad de calor (`DISCHARGE`). La carga no se difunde ni viaja con los componentes: es un depósito local del sitio, igual que el calor.
- **Trabajo con carga:** en química extendida, formar un enlace consume 1 de carga del sitio iniciador si existe, y si no 1 de calor; la copia estructural y el movimiento colectivo pagan del mismo modo su trabajo con carga antes que con calor. El movimiento colectivo extendido exige 1 de carga en cada sitio origen y la convierte en calor en ese mismo sitio (el grupo no se mueve si falta carga en algún miembro). La carga gastada se disipa como calor: es trabajo abstracto, no una ganancia de energía.

La fase extendida se ejecuta después de las fases ordinarias (y antes de la colectiva y de la copia estructural); el flujo externo se aplica al final como siempre. Con `substeps > 1`, la fase extendida solo visita cada sitio con probabilidad 1/substeps, como las demás fases gateadas.

**Termodinámica abstracta:** la única fuente de carga es la diferencia de energía interna entre D (4) y C (3); D solo se forma desde A + B (energía interna 4), nunca desde C ni desde calor. Por tanto no existe un ciclo que convierta calor disperso en carga útil: el calor solo puede pagar enlaces directamente (como en las reglas base), nunca recargar un depósito de carga. La carga puede degradarse a calor o almacenarse como enlace, pero no al contrario. Esta contabilidad de energía es exacta por construcción; no pretende representar equilibrio termodinámico, entropía ni tasas físicas reales. La conservación numérica no demuestra una termodinámica realista.

## Orden de las reglas

Cada paso ejecuta transporte, difusión, reacciones, enlaces, control (si procede), química extendida (si está activa), movimiento colectivo (si está activo), copia estructural (si está activa) y flujo externo. Cada fase visita todos los sitios una vez con inicio y sentido pseudoaleatorios. Las modificaciones son secuenciales y visibles a las visitas posteriores. Cada dirección se elige uniformemente entre cuatro opciones.

La opción `--substeps 1|2|4` fija cuántos pasos equivalen a una unidad de tiempo virtual. En las resoluciones más finas, transporte, reacciones y enlaces se habilitan con probabilidad 1/substeps por visita. La copia usa la misma puerta y la degradación divide su probabilidad por substeps. Esta aproximación modifica la distribución de eventos y el redondeo térmico puede congelar gradientes pequeños. El flujo configurado se reparte entre subpasos mediante cociente y resto.

Con substeps igual a 1, en reacciones se intenta una transformación con probabilidad 1/8 por sitio visitado. En enlaces se intenta formar un enlace con probabilidad 1/32 o romper uno existente con probabilidad 1/64, según la dirección elegida. Son probabilidades por paso discreto. No representan tasas físicas medidas.

El generador PCG-XSH-RR 64/32 conserva su estado y flujo en el guardado. La semilla inicial, la configuración, la versión de reglas y el estado forman parte del archivo.

## Control de copia

El mundo de control comienza con un R en el centro. Cada R presente al inicio de la fase de control busca un A vecino con calor suficiente y un B vecino de ese A. El sitio A debe tener al menos dos unidades de diferencia térmica respecto a algún vecino. La copia consume A, B y una unidad de calor local para formar R. La energía de entrada es 3 + 1 + 1 = 5.

El bit 0 del gen selecciona sitios A cálidos con calor ≥ 4 o sitios frescos con calor < 4. El bit 1 es neutral para las reglas. La mutación cambia al azar uno de los dos bits con la probabilidad por mil configurada. Se registra exposición en pasos de progenitor y descendencia por gen del progenitor. Los identificadores y las etiquetas de parentesco no otorgan recursos.

Con probabilidad 1/128 por visita, un R puede degradarse si hay un vecino vacío. La degradación devuelve A, B y una unidad de calor. Un recién nacido no participa en la misma fase de copia. La selección puede estudiarse comparando descendencia por paso de progenitor en condiciones concretas.

## Guardados

El formato binario versión 1 usa enteros en orden de bytes little-endian y una suma FNV-1a de 64 bits. Incluye semilla, configuración, estado del generador, contadores, sitios y, en el control, datos de linaje. La carga verifica dimensiones, tipos, simetría, límites, balance, contadores y unicidad de identificadores vivos. La suma detecta corrupción accidental y carece de autenticación criptográfica.

Los mundos con química extendida usan la versión 2 del mismo formato: añade un byte `charge` por sitio después de `heat` y exige que la fase extendida esté presente; el guardado v1 sigue siendo exactamente el mismo y se carga sin cambios. Un archivo v2 sin la fase extendida, o v1 con ella, se rechaza. El byte que en v1 estaba reservado y debía ser cero es ahora `charge` en memoria (el tamaño de `LifeSite` no cambia); en mundos sin fase extendida la validación exige `charge == 0`. El guardado escribe un archivo temporal exclusivo y después lo renombra. La sustitución depende de las garantías del sistema de archivos. No se fuerza la escritura al almacenamiento físico mediante fsync.

## Instrumentación de eventos

El motor puede registrar las operaciones que acepta en un anillo de 2048 eventos (`LifeEvent`), asignado solo cuando la interfaz o una prueba lo activan con `life_events_enable`. El registro está separado del estado simulado:

- No consume números aleatorios ni modifica el estado del generador.
- No se guarda en `world.life`, no entra en `life_hash` y no altera `life_validate` ni `life_balance`.
- Cada evento guarda `seq`, `tick` (el tick resultante del paso), `index`, `other` (segundo sitio cuando existe), tipo, dirección/gen, `heat_delta` (cambio del calor total del sistema), `energy_delta` (cambio de energía total del sistema) y `amount`.
- Cuando el anillo se llena, se sobrescribe el más antiguo conservando `seq`; `life_events_poll` permite detectar el salto y `life_events_recent` devuelve los últimos eventos.
- Las máscaras permiten separar transporte, reacciones, enlaces, control, difusión, intercambio, movimiento colectivo (`LIFE_EMASK_COLLECTIVE`), copia estructural (`LIFE_EMASK_STRUCT`) y química extendida (`LIFE_EMASK_EXTENDED`). La interfaz activa la difusión solo en las vistas Calor y Energía para no inundar el historial en mundos grandes; es una decisión de presentación, no del motor.

Tipos registrados: `MOVE` (A/B/C/D a sitio vacío), `REACTION_FORWARD` (A+B→C, calor +1), `REACTION_REVERSE` (C→A+B, calor −1), `BOND_FORM` (calor −1 en el extremo iniciador; en química extendida puede ser carga −1 con `heat_delta = 0`), `BOND_BREAK` (calor +1 en el extremo canónico), `BIRTH` (hijo/padre, gen y calor −1), `DEATH` (R→A+B, calor +1), `DIFFUSION` (unidades transferidas de `index` a `other`), `EXCHANGE_IN`/`EXCHANGE_OUT` (entrada/salida de energía con ΔE), `GROUP_MOVE` (fase colectiva experimental; con química extendida `heat_delta = amount` porque la carga gastada se disipa), `STRUCT_COPY` (copia estructural experimental; `index` plantilla, `other` ancla de la copia, `amount` sitios copiados, `aux` dirección; `heat_delta` es el calor realmente gastado, puede ser 0 si se pagó con carga) y los eventos extendidos `BRANCH` (A+B→D sin calor), `CHARGE` (D→C, carga +1), `DISCHARGE` (carga → calor +1) y `RELAX` (D→C con la carga llena, calor +1).

La interfaz dibuja solo los últimos 16 efectos transitorios para no saturar mapas densos; el historial conserva hasta 48 eventos recientes procedentes del anillo del motor y cada fila enlaza con el evento real. Fijar un evento desde el historial lo mantiene resaltado y pausa la simulación.

## Escenarios preparados

Los escenarios de `src/core/scenario.c` son configuraciones fijas con semilla propia. Algunos parten de `life_world_create` y otros rellenan sitios concretos (parejas A/B, enlaces ya formados, bandas de calor, un R con recursos alrededor, cadenas con D) y recalculan la línea base de masa/energía con `life_totals` antes de empezar. Se separan en **Aprendizaje guiado** (ocho escenarios pequeños con una regla concreta y guía) y **Universo experimental** (dos mundos 64×64 de materia dispersa, sin estructuras diseñadas, con química base o extendida); además el selector permite crear un universo experimental 64×64 con densidad, calor, semilla y química elegidas, que se comporta como un mundo creado por `life_world_create` y se reinicia exactamente con la misma configuración. No añaden reglas al motor: usan las mismas fases y operaciones. Los grupos enlazados del escenario disperso siguen siendo agrupaciones de componentes, no organismos. `LifeGroups` informa además del rango de ciclos del grafo de enlaces (`cycles = enlaces − sitios enlazados + grupos`) y de los sitios con grado ≥ 3 (`branched`); son descriptores estructurales, no una puntuación de complejidad ni una aptitud.

## Movimiento colectivo experimental

La fase opcional `LIFE_COLLECTIVE = 16` se activa solo con `--collective` (o poniendo ese bit en `config.phases`). Se eligió un bit libre de la máscara `phases` existente para no cambiar el diseño ni el tamaño del archivo de guardado; los mundos con la configuración predeterminada (`LIFE_ALL = 15`) conservan exactamente su trayectoria y sus hashes. Un archivo con los bits 16 o 32 se guarda y carga con esta versión, pero versiones anteriores que no conozcan esos bits lo rechazarán.

Regla: tras las fases ordinarias, cada grupo conectado por enlaces intenta con probabilidad 1/4 un desplazamiento rígido de una celda en una dirección uniforme entre norte, este, sur y oeste. El intento se rechaza completo si algún destino cruza el borde periódico o está ocupado por un sitio que no pertenece al grupo. Si se acepta, se trasladan tipo, enlaces y gen de cada miembro (el calor permanece en el sitio, igual que en el transporte libre) en orden de frente a cola; se conservan masa, energía interna, enlaces y calor. En combinación con la química extendida, el movimiento es trabajo activo: cada sitio origen debe tener al menos una unidad de carga útil (si falta en algún miembro, el movimiento se rechaza) y cada miembro gasta una unidad de su depósito local convirtiéndola en calor en el mismo sitio origen; el grupo en sí no transporta la carga. El generador solo consume números adicionales cuando la fase está activa, de modo que los mundos sin ella no cambian. El evento `GROUP_MOVE` registra origen, destino, número de sitios y dirección (y `heat_delta = amount` cuando se pagó con carga). Las colisiones, el determinismo y el balance se comprueban en `tests/test_life.c`.

## Copia estructural experimental (fase 7, opcional)

La fase opcional `LIFE_STRUCT_COPY = 32` se activa solo con `--structural-copy` (o poniendo ese bit en `config.phases`). Está separada del control R y de la fase colectiva; los mundos predeterminados y los que solo usan `--collective` conservan su trayectoria y hashes porque el generador solo consume números adicionales cuando este bit está activo. No cambia el formato de guardado versión 1: reutiliza la máscara `phases` de 32 bits.

Regla: tras las fases ordinarias y la colectiva, cada grupo conectado por enlaces intenta con probabilidad 1/8 copiar su plantilla en una región traducida adyacente (norte, este, sur u oeste, con una celda de separación y sin cruzar bordes). Si la plantilla tiene algún enlace que cruza un borde periódico, la copia se rechaza para mantener la traslación rígida en coordenadas sin envoltura. La región destino debe contener componentes libres A, B, C o D cuyos tipos coincidan uno a uno con los de la plantilla y sin enlaces; los componentes libres no se mueven ni transforman de tipo, por lo que masa, composición y energía interna se conservan. Por cada enlace de la plantilla se intenta formar el enlace correspondiente en la copia: cada enlace formado consume una unidad de calor del sitio iniciador del destino (o de carga útil en química extendida, si el destino tiene) y añade una unidad de energía de enlace, de modo que la energía total no cambia. Con probabilidad `mutation/1000` por enlace candidato (el mismo parámetro `--mutation` del control) el enlace se omite, lo que produce una mutación estructural por pérdida de enlace; si ningún enlace sobrevive no se registra copia. Los destinos sin calor ni carga suficientes para pagar sus enlaces, con tipos distintos o ya enlazados rechazan la copia completa. La operación aceptada emite `STRUCT_COPY`.

Los controles positivos y negativos están en `experiments/structural_copy.py`: con plantilla y componentes libres compatibles se copian 10/10 semillas; sin fase, con tipos cambiados, sin calor en el iniciador o con mutación 1000 no se copia ninguna; con mutación 500 sobre una cadena de tres sitios aparecen copias exactas y copias de dos sitios. Es un mecanismo diseñado, no emergencia espontánea: el experimento de emergencia con las reglas predeterminadas sigue evaluando la formación de grupos sin esta fase y concluye que los candidatos observados son pequeñas estructuras arbóreas de 4–5 sitios compatibles con formación independiente (ver [experimentos.md](experimentos.md)).
