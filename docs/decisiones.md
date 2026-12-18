# Decisiones y límites

Se integraron el informe de investigación, el plan técnico y el prompt de desarrollo proporcionados en la biblioteca. La investigación orienta las preguntas y el plan define criterios de ingeniería que requieren validación.

## Decisiones

| Área | Decisión | Motivo |
|---|---|---|
| Motor | C17, memoria contigua, un hilo | Control de memoria y trayectoria reproducible |
| Gráficos | SDL3, textura streaming reutilizada | Separación del motor y soporte previsto para Wayland |
| Tiempo | Pasos fijos, reloj de pantalla independiente | La frecuencia de presentación no modifica las reglas |
| Transporte | Actualización secuencial con orden variable | Resuelve conflictos de destino de forma reproducible |
| Energía | Enteros, calor local y energía positiva por enlace | Balance verificable después de cada paso |
| Control | Copia programada con dos bits heredables | Permite medir reproducción y variación en condiciones conocidas |
| Emergencia | Mundo disperso sin R ni copia | Conserva separadas las preguntas experimentales |
| Optimización | Ruta rápida para límites potencia de dos en el generador | Reduce divisiones y conserva la secuencia del generador |

El cambio del generador se comparó con una compilación que elimina únicamente la ruta rápida. Las nueve combinaciones de tamaño y densidad del benchmark dieron los mismos hashes. Los tiempos pequeños presentan ruido considerable. Las mediciones no justifican aún añadir regiones activas, paralelismo o GPU.

## Interpretación

La conservación discreta no establece equilibrio termodinámico ni tasas físicas. La energía térmica puede financiar la copia cuando existe un gradiente local definido por el modelo. La regla es una aproximación explícita y requiere estudiar sensibilidad a resolución, umbrales y orden de actualización.

Los grupos se definen por enlaces conectados. Su duración aparente depende del intervalo de muestreo y de la coincidencia espacial. Los enlaces inmóviles facilitan la persistencia de posición. No se ha demostrado mantenimiento autónomo ni replicación espontánea en el modo disperso.

El control inicial siembra R y programa la reproducción. La descendencia observada en ese modo permite estudiar un mecanismo heredable diseñado. La función de los genes y sus costes son decisiones del modelo. Las corridas disponibles tienen pocas réplicas para extraer conclusiones generales de adaptación.

## Energía y termodinámica (química extendida)

La conservación discreta de energía (interna + enlaces + calor + carga) es una contabilidad exacta por construcción, no un equilibrio termodinámico. En el modelo base el calor local es la única fuente de trabajo químico (formar enlaces) y la copia programada exige un gradiente local; la energía interna de los componentes libres viaja con ellos al transportarse. No hay una fuente de calor externa en universos cerrados y el flujo externo se contabiliza como entradas/salidas.

La química extendida añade un depósito explícito de **energía aprovechable** (`charge`, 0..15 por sitio) para separar trabajo de calor disperso. Se consideraron dos alternativas: (a) permitir que C absorbiera calor para volverse D y luego D→C cargara el sitio; se descartó porque crea un ciclo C→D→C que convierte calor disperso en carga sin límite y sin gradiente; (b) formar D desde A+B junto a un enlace preexistente sin liberar calor, de modo que la carga procede únicamente de la diferencia de energía interna D(4)→C(3). Se adoptó (b). **Auditoría posterior (v0.4):** la implementación inicial de (b) seguía teniendo una ruta indirecta calor→carga: C → A + B consumía 1 de calor y después A + B junto al mismo enlace formaba D sin coste y D → C almacenaba 1 de carga. Se reprodujo con una prueba (`test_energy_audit`) y se corrigió haciendo que, en química extendida, la reacción inversa C → A + B y la formación de R se paguen con carga útil (nunca con calor). Así se cumple la restricción global `energía interna + carga` no creciente en mundos extendidos (verificado en la prueba y en los lotes experimentales); la química base conserva la regla de calor como referencia. Consecuencias:

- Con la corrección no existe una ruta calor→carga en química extendida; la carga solo se gasta en enlaces, reacción inversa, formación de R, copia estructural y movimiento colectivo, y se disipa a calor al usarse o por decaimiento (probabilidad 1/64 por visita). La energía química útil (interna + carga) nunca aumenta en mundos extendidos.
- La carga es local y no se difunde ni acompaña al componente cuando se mueve, salvo con la fase opcional `LIFE_CARRIED = 128` (`--carried`), que la transporta con componentes libres y con el remanente de grupos movidos conservando el total y respetando el máximo 15; sin esa fase, el transporte de energía química entre sitios ocurre solo a través de componentes libres que se desplazan con su energía interna.
- La reorganización de enlaces (`LIFE_REORGANIZE = 256`, `--reorganize`) añade una regla local general de migración de un enlace a otro vecino compatible, conservando número de enlaces y energía total; permite cambios topológicos sin crear/destruir enlaces ni introducir organismos predefinidos.
- La formación de D depende de un entorno enlazado (catalizador abstracto, cualquier enlace vecino), no de un tipo de catalizador ni de una dirección privilegiada.
- D con grado 3 es un punto de ramificación estable mientras conserve sus tres enlaces; al perder enlaces (grado ≤ 2) se relaja a C y almacena carga o libera calor si el depósito está lleno.
- El modelo no incluye entropía, temperatura, cinética física ni tasas calibradas; las probabilidades son reglas estocásticas por visita. La reacción inversa pagada con carga, el catalizador no consumido y la capacidad finita son aproximaciones explícitas. Es una química artificial abstracta y comprobable por balances y restricciones de conversión, no una simulación molecular.

## Energía externa y compartimentos térmicos

Los universos cerrados siguen siendo el comportamiento predeterminado: el balance exige energía final igual a la inicial más entradas menos salidas. Para estudiar sostenibilidad energética se añadió un modo experimental abierto (`LIFE_OPEN_ENERGY`, `--open-energy`) que mantiene un reservorio externo contable fuera del mundo. El reservorio puede agotarse (`finite`), recibir un flujo constante (`constant`) o recibir energía en bloques alternos (`variable`); en todos los casos la única transferencia al mundo es carga útil hacia sitios no `R` respetando el máximo de 15, nunca calor. La contabilidad global incluye el reservorio y `life_validate` comprueba el libro; la energía química útil ajustada por las entradas externas no aumenta. Esto permite estudiar agotamiento, suministro constante y suministro variable sin introducir una fuente mágica de calor ni una ruta de calor a carga. Limitaciones: el reservorio es un contable abstracto sin tasa física ni modelo de fuente; la transferencia elige destinos al azar con el generador del mundo y la fase solo existe en combinación con química extendida.

Para la organización espacial se compararon prototipos locales en `experiments/prototype_compartments.py` antes de integrar la regla: bloquear solo aristas entre sitios enlazados retuvo 0,489 del calor interior frente a 0,484 sin bloqueo (casi nulo); bloquear la frontera completa de un grupo retuvo 1,000; bloquear la mitad de la frontera retuvo 0,661. Se eligió la frontera completa (arista sin enlace con al menos un extremo enlazado) por ser una regla local única, verificable y de bajo coste. El prototipo y los lotes del motor muestran que el aislamiento es real en el caso controlado (`frontera` retiene todo el calor interior) pero pequeño en mundos mixtos grandes, donde muchas fronteras son pequeñas y el calor sigue difundiendo por el resto del espacio: no se interpreta como compartimentación biológica ni como vida.

El entorno espacial (`LIFE_SPATIAL_ENERGY`) y el análisis de regiones se añadieron tras el lote de 75 corridas de `experiments/spatial_regions.py` (5 semillas, horizontes 120/180 pasos) con verificación de conservación, identidad de carga, energía útil ajustada no creciente, `heat_sink_units == energy_out` y partición de regiones. Resultados principales: en mundos 32×32 con paredes, la mayoría de las semillas desarrollan alguna región interior pequeña (5/5 en base y 4/5 en extendida; mediana de 2–5 regiones, mayor región 1–4 sitios), pero la permeabilidad de frontera es 0 solo en el sentido de que todas las aristas de frontera están bloqueadas por la regla; el efecto térmico global sigue siendo pequeño y los grupos/estructura apenas cambian respecto al control permeable. En energía espacial, el suministro restringido a la izquierda reduce las transferencias desde el mismo reservorio finito (mediana 99 frente a 183 en suministro uniforme) y el sumidero derecho retira calor contabilizado (mediana 122 unidades, exactamente igual a `energy_out`); el suministro en el centro y el sumidero en el borde retiran menos (27) y dejan más reservorio sin usar, un resultado negativo sobre la eficacia de zonas estrechas en horizontes cortos. El escenario integrado (64×64, 180 pasos) conserva el balance en 20/20 corridas de sus cuatro variantes, mantiene 0 nacimientos/replicantes R, produce regiones interiores pequeñas (mediana 7–10 regiones, mayor de 3–4 sitios, 13–17 sitios interiores) y el sumidero retira ~91 unidades; la copia estructural añadida aparte produjo copias en 5/5 corridas (mediana 22) y costó ~0,015 s extra en el perfil de 128×128/100 pasos, mientras que la fase espacial añadió ~0,0002 s. Estas cifras son exploratorias (5 semillas, un tamaño) y no establecen compartimentación global, sostenibilidad ni vida.

## Trabajo pendiente actualizado

- Validar HiDPI multipantalla real (el smoke test headless a escalas 1 y 2 está cubierto).
- Completar la accesibilidad con lector de pantalla y auditoría automática amplia.
- Ampliar semillas, tamaños y horizontes de los experimentos de química extendida, selección adaptativa y recuperación funcional; los lotes actuales son exploratorios.
- Evaluar regiones activas, paralelismo o SIMD después de medir sus costes y verificar balances; la ruta actual es un hilo determinista.
- Ampliar semillas, tamaños y horizontes de los universos abiertos, entorno espacial, regiones y combinaciones integradas; los lotes actuales (50 + 75 corridas + perfilado) son exploratorios y no establecen sostenibilidad, compartimentación global ni adaptación.
- Contrastar la definición de exterior en borde periódico (componente no-pared mayor) con alternativas geométricas y más topologías de paredes; hoy es un análogo operativo documentado, no una noción topológica única.

## Referencias de partida

El informe recibido cita a Ono e Ikegami sobre un modelo de células abstractas, a Liu y Sumpter sobre sistemas de reacciones, a Lenski y colaboradores sobre evolución digital y a Gillespie sobre simulación estocástica. La documentación oficial de SDL3 sobre [Wayland](https://wiki.libsdl.org/SDL3/README-wayland), [texturas](https://wiki.libsdl.org/SDL3/SDL_LockTexture) y [CMake](https://wiki.libsdl.org/SDL3/README-cmake) orienta la interfaz.

## Presentación en Linux

SDL3 selecciona el sistema de ventanas disponible. La línea de comandos permite exigir Wayland o X11 y solicitar un renderizador por software. La selección efectiva se registra al iniciar la ventana.

La conversión de sitios a píxeles utiliza una paleta de calor reutilizable. La escala predeterminada conserva los colores de referencia. Para escalas superiores a 4096 se usan 4096 intervalos de color. La medición aislada está en `benchmarks/results/pixels.txt`.

## Rediseño de interfaz (v0.3)

| Área | Decisión | Motivo |
|---|---|---|
| Separación | `world.c`/`scenario.c` (motor y escenarios), `camera.c` (geometría pura), `view.c` (paleta), `ui.c` (SDL3, controles y dibujo) | El renderizado y la inspección leen el mundo; no lo mutan. La geometría se prueba sin SDL |
| Estado de UI | `App` en `ui.c` con selección, efectos, historial visible, cámara, panel y toasts | Un solo lugar para el estado de presentación; el motor no conoce la interfaz |
| Eventos | Anillo opcional en `LifeWorld`, fuera de hash/guardado, sin RNG | Hacer visibles las interacciones sin cambiar la trayectoria ni el formato |
| Escenarios | Configuraciones fijas con semilla y línea base recalculada | Reproducibilidad educativa sin reglas ocultas ni organismos artificiales |
| Tipografía | Liberation Sans Regular/Bold OFL 1.1 en `assets/fonts`, SDL3_ttf opcional | Texto legible con acentos, escalable con la ventana; el texto de depuración queda solo como respaldo |
| Renderizado | Textura streaming reutilizada; LOD por zoom: textura a poca escala, celdas + formas + letras a escala alta; sprites y anillos reutilizados; solo rango visible | Fluidez en mundos grandes y sin asignaciones por sitio |
| Jerarquía visual | Forma + letra + color; escala numérica en calor/energía; color de grupo y enlaces en estructuras | Accesibilidad para daltonismo y comprensión sin conocimiento previo |
| Selección | Posición fija con aviso de cambios; grupo conectado opcional | Politomía honesta: una entidad móvil no se sigue; el usuario entiende qué pasó |
| Historial | 48 eventos recientes disponibles; se dibujan las filas visibles del panel y hasta 16 efectos transitorios | Evitar ruido visual en pasos con cientos de sucesos sin ocultar el historial |
| Pausa | `WaitEventTimeout` y redibujado solo si hay cambios; sin pasos ni textura nueva en pausa | Bajo consumo en pausa y separación del reloj de pantalla |
| Escenarios al abrir | Selector modal si no se pasa `--scenario`/`--ui-frames`/configuración | Primera experiencia guiada; los atajos existentes siguen funcionando en pruebas |
| Colectivo | Bit experimental 16 en `phases`, activado solo por `--collective` | Preserva layout de guardado, hashes y trayectorias por defecto |
| Copia estructural | Bit experimental 32 en `phases`, activado solo por `--structural-copy`; plantilla + componentes libres + coste de enlaces + mutación por pérdida de enlace | Mecanismo diseñado y aislado del control R y de la emergencia predeterminada; conserva masa y energía |
| Foco de teclado | `Tab`/`Shift+Tab` recorren controles en orden visual, `Enter`/`Espacio` activan el control enfocado y `Esc` suelta el foco | Accesibilidad básica sin lector de pantalla; el foco se dibuja con un contorno claro |
| Caché de texto | 1024 entradas con reemplazo circular al llenarse | Evita vaciar toda la caché de glifos en un fotograma |
| Errores de control | `experiments/emergence.py` no calcula candidatos en el control programado; `summary.json` y `summary.csv` coinciden | Evita contar el control como replicación espontánea |
| LSan X11 | `tests/lsan.supp` suprime solo la fuga externa de `libX11` (`_Xutf8TextListToTextProperty`) | Permite ejecutar X11 con LeakSanitizer y detectar fugas propias |
| Accesibilidad automática | `tests/test_accessibility.py` verifica contraste de la paleta (incluido D) y presencia de foco de teclado, pestañas y gráficas | Evita regresiones de contraste/foco sin depender de revisión manual |
| Química extendida | Bit opcional 64 en `phases` (`--extended`); isómero D trivalente formado por A+B junto a un enlace, carga útil local (0..15) y disipación a calor | Añade ramificación y trabajo sin crear una clase por comportamiento; no toca mundos ni hashes predeterminados |
| Termodinámica de la carga | D solo se forma desde A+B (sin calor), la carga solo desde la energía interna de D y, tras la auditoría v0.4, la reacción inversa y la formación de R se pagan con carga en química extendida (`test_energy_audit`) | Cierra la ruta indirecta calor→carga que existía pagando C→A+B con calor; conserva energía y garantiza que la energía química útil no aumente en mundos extendidos |
| Estructuras dinámicas | Bits opcionales 128 (`--carried`, carga viaja con la materia) y 256 (`--reorganize`, migración local de enlaces a coste energético cero y conservando el número de enlaces) | Reglas locales generales, sin organismos predefinidos; hashes base y extendidos existentes intactos; guardado v1/v2 compatible |
| Guardado v2 | Solo los mundos con fase extendida usan versión 2 con `charge` por sitio; v1 permanece byte a byte; los bits nuevos viajan en `phases` | Compatibilidad con guardados y hashes existentes; rechaza mezclas incoherentes y versiones antiguas rechazan bits desconocidos |
| Instrumentación científica | `LifeCounters` en `LifeWorld` actualizado en cada operación aceptada, independiente del anillo de 2048 eventos y de su máscara; la CLI y la UI lo leen en lugar de muestrear el anillo; `LifeGroups` añade histograma de tamaños, anillos/árboles, grupos ramificados, grado máximo y diversidad de firmas | Evita perder conteos en pasos con más de 2048 eventos y mide organización sin confundir más enlaces con complejidad o evolución |
| UI del selector | Pestañas Aprendizaje guiado / Universo experimental con previsualización real de cada escenario y laboratorio de condiciones iniciales | Separa escenarios diseñados de materia dispersa y permite crear mundos comparables |
| UI de análisis | Vista Carga (tecla 5), inspector con desglose energético y topología de grupo, identidad fiable solo con el mismo conjunto de sitios, pestaña Detalles con contadores científicos, pestaña Serie con botón/tecla M para alternar escala absoluta y normalizada | Hace visible el balance, la organización y la evolución temporal con unidades y escalas explícitas, usando datos reales del motor |
| Energía y auditoría | Prueba reproducible de la ruta indirecta calor→carga y corrección del modelo; documentada la termodinámica abstracta y las aproximaciones restantes | Evidencia antes de corregir; conservación y restricción de conversión verificadas en pruebas y lotes |
| Energía externa | Bit opcional 512 (`--open-energy`, implica química extendida) con reservorio contable (`LifeExternal`) en modos finito, constante y variable; solo transfiere carga útil a sitios no R y nunca calor | Universos abiertos experimentales sin romper universos cerrados ni hashes predeterminados; conservación global verificable incluyendo el reservorio y separación entre energía útil y calor disperso |
| Compartimentos | Bit opcional 1024 (`--compartments`); una arista sin enlace que toca un sitio enlazado bloquea la difusión; métrica `boundary_edges` | Regla local general y barata elegida tras prototipos comparados; organización espacial observable sin predefinir organismos ni consumir RNG si la fase está inactiva |
| Guardado v3 | Solo los mundos con reservorio externo usan versión 3; v1/v2 se cargan sin cambios y se rechazan mezclas incoherentes | Compatibilidad hacia atrás y libro del reservorio persistido y validado |
| Escenarios nuevos | `frontera` (retensión completa en un anillo enlazado) y `reservorio` (reservorio finito de 200 unidades) en Aprendizaje guiado | Hacer visible cada mecanismo con datos reales y comparación con la ausencia de la fase |
| UI externa | Vista Estructuras dibuja paredes térmicas; Detalles muestra reservorio, flujo y eventos; gráfica de energía incluye el reservorio; eventos `SUPPLY`/`RESERVOIR_INFLOW` con título, color y balance propios | Inspector y visualización honestos de reservas, fronteras y cambio temporal |
| Tiempo externo | `ext_rate`, `ext_xfer`, `sink_rate` y `ext_period` se definen por unidad virtual y se reparten entre subpasos mediante cociente y resto (`virtual_time_quota`); con `substeps=1` coinciden con el tick | Elimina la incoherencia de que el mismo flujo dependiera de la resolución y deja unidades explícitas en CLI, ayuda y documentación |
| Entorno espacial | Bit opcional 2048 (`--spatial-energy`) con `supply_zone`, `sink_zone` y `sink_rate`; el sumidero retira calor a `history.energy_out` como salida contabilizada, nunca a carga ni al reservorio | Permite estudiar disponibilidad energética desigual y sumideros sin romper conservación ni separación entre trabajo útil y calor disperso |
| Regiones delimitadas | `life_groups` reutiliza relleno y `region_class` para distinguir paredes, exterior e interiores encerrados (cerrado) o componentes no-paredes frente al mayor componente (periódico); métricas de aristas bloqueadas/permeables, regiones, sitios, calor y mayor interior | Separa agrupaciones abiertas, ciclos y regiones realmente delimitadas con coste de inspección y sin consumir RNG ni alterar el estado |
| Universo integrado | Escenario `experimental-integrado` (índice 12) y laboratorio con reservorio, colectivo, reorganización, paredes, entorno espacial y copia estructural separada; guiados intactos | Reunir mecanismos compatibles para observación y comparación sin convertirlos en reglas por defecto ni mezclar copia programada con autoorganización |
| Guardado v4 | Solo los mundos con entorno espacial usan versión 4 con `supply_zone`, `sink_zone` y `sink_rate`; v1/v2/v3 se cargan sin cambios | Persistencia reproducible y compatible de la configuración espacial, rechazando mezclas incoherentes |
| Visualización espacial | Zonas de suministro (amarillo) y sumidero (turquesa) sobre el mapa; regiones interiores en violeta en Estructuras; inspector con clase de región, Detalles con métricas y eventos `HEAT_SINK` con etiqueta/color/balance propios | Hace comprensible dónde entra la energía, dónde se retira calor y qué regiones están realmente encerradas usando datos reales del motor |

### Límites de la interfaz

- El texto de SDL es respaldo si falta SDL3_ttf; no incluye escalado fino como la ruta TTF.
- La interfaz incluye foco de teclado visible y contraste corregido (`COL_DIM` ≥ 4.5:1 sobre paneles), pestañas de escenario navegables con flechas y botones de laboratorio con foco, pero no es un lector de pantalla ni una aplicación accesible completa para tecnologías de asistencia.
- Las capturas y la validación de interacción se hicieron en X11 bajo Xvfb aislado con renderizador software; la validación Wayland local se hizo con Weston headless aislado a escalas 1 y 2, sin abrir ventanas en la sesión de escritorio. Las mediciones GPU de la sesión del host que figuran en [experimentos.md](experimentos.md) son del cierre anterior y se conservan como referencia histórica. HiDPI multipantalla real queda pendiente de hardware.
- El experimento de emergencia no demuestra replicación estructural espontánea con las reglas predeterminadas: los criterios y resultados negativos están en [experimentos.md](experimentos.md). La fase opcional `--structural-copy` es un mecanismo diseñado de copia por plantilla, con controles negativos separados.
- La química extendida es un mecanismo diseñado y opcional; el experimento ampliado de 200 corridas (más lotes de densidad y horizonte) muestra aparición de D/carga y reacciones inversas pagadas con carga, pero menos grupos y enlaces que la base; no se interpreta como ventaja evolutiva ni los enlaces como complejidad funcional. Las gráficas de la pestaña Serie permiten alternar entre escala normalizada por serie y escala absoluta compartida (botón o tecla M), muestran unidades y máximo y solo conservan hasta 240 muestras.

## Trabajo pendiente

- Validar HiDPI multipantalla/escala fraccional real; el smoke test headless a escalas 1 y 2 ya está cubierto.
- Completar la accesibilidad con lector de pantalla y auditoría automática de foco/contraste en todas las vistas y tamaños.
- Ampliar semillas, tamaños y condiciones de borde antes de interpretar selección adaptativa o recuperación funcional como conclusiones generales; los lotes actuales son exploratorios.
- Estudiar la química extendida con más horizontes, densidades y combinaciones de fases (copia estructural + carga, colectivo + carga transportada, reorganización en mundos grandes) antes de extraer conclusiones; también su coste frente a las reglas base.
- Evaluar regiones activas y paralelismo después de medir sus costes y verificar balances; la ruta actual sigue siendo un hilo determinista.
