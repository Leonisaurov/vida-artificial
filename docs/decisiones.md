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

## Trabajo pendiente

- Instalar Weston en local y validar Wayland aislado y HiDPI multipantalla; la CI ya define el smoke test headless.
- Completar la accesibilidad con lector de pantalla y auditoría automática de foco/contraste en todas las vistas.
- Ampliar semillas y tamaños antes de interpretar selección adaptativa o recuperación funcional como conclusiones generales; los lotes actuales son exploratorios.
- Evaluar regiones activas y paralelismo después de medir sus costes y verificar balances.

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
| Accesibilidad automática | `tests/test_accessibility.py` verifica contraste de la paleta y presencia de foco de teclado | Evita regresiones de contraste/foco sin depender de revisión manual |

### Límites de la interfaz

- El texto de SDL es respaldo si falta SDL3_ttf; no incluye escalado fino como la ruta TTF.
- La interfaz incluye foco de teclado visible y contraste corregido para texto atenuado (`COL_DIM` ≥ 4.5:1 sobre paneles), pero no es un lector de pantalla ni una aplicación accesible completa para tecnologías de asistencia.
- Las capturas y validación local se hicieron en X11 bajo Xvfb aislado con renderizador software y OpenGL; también se ejecutó un smoke test Wayland real no aislado sobre la sesión GNOME Wayland del host con GPU AMD Radeon. Wayland headless está definido en CI con Weston y SDL3_ttf; en local falta instalar `weston` (`sudo pacman -S --needed weston`). HiDPI multipantalla real queda pendiente de hardware.
- El experimento de emergencia no demuestra replicación estructural espontánea con las reglas predeterminadas: los criterios y resultados negativos están en [experimentos.md](experimentos.md). La fase opcional `--structural-copy` es un mecanismo diseñado de copia por plantilla, con controles negativos separados.
