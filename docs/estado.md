# Estado y continuidad

Actualizado tras la auditoría energética de la química extendida, la corrección de la reacción inversa pagada con carga, la adición de las fases opcionales de carga transportada y reorganización de enlaces, los contadores científicos independientes del anillo visual, las métricas estructurales ampliadas, las mejoras de inspector/gráficas y los lotes experimentales ampliados.

Repositorio: https://github.com/Leonisaurov/vida-artificial

CI remota verificada en GitHub Actions (run `50361734250`, commit `892d5ec`): todos los pasos en verde — SDL3 del sistema, SDL3_ttf 3.2.0, `Build and test` (9/9: life-tests, view-tests, camera-tests, cli-integration, accessibility, sdl-input, sdl-smoke, x11-ui y wayland-smoke), Wayland smoke test, X11 smoke test, Sanitizers y X11 sanitizers con supresión LSan. El commit posterior solo ajusta documentación y la regla de validación Wayland aislada con Weston.

## Resumen

El proyecto compila en C17 con motor determinista, conservación de materia y energía, guardados v1/v2, y pruebas. La interfaz SDL3 es un laboratorio visual en español: selector con pestañas **Aprendizaje guiado** (ocho escenarios con previsualización real) y **Universo experimental** (materia dispersa 64×64 y creación de mundos con densidad, calor, semilla y química ajustables), barra superior con controles claros, panel lateral plegable con inspector (incluye D y carga útil), pestañas Actividad / Detalles / Serie, cinco vistas (Materia, Calor, Energía, Estructuras, Carga) con leyenda numérica, ayuda modal, foco de teclado visible y tipografía escalable. El formato de guardado v1 y la trayectoria del motor con la configuración predeterminada no cambiaron (9/9 hashes de benchmark idénticos a la referencia); los mundos con química extendida usan la versión 2 del guardado con un byte de carga por sitio.

Hechos comprobados: el motor conserva masa y energía con `--check`; la identidad de carga se cumple en 250/250 corridas de los lotes nuevos y la energía química útil no aumenta en 160/160 corridas extendidas; los escenarios producen los eventos esperados; la interfaz no modifica el mundo en pausa; la copia estructural y la química extendida solo se activan con sus bits opcionales y superan controles positivos y negativos; la interfaz se validó con Xvfb aislado y Wayland aislado con Weston headless (escalas 1 y 2), sin abrir ventanas en la sesión de escritorio. Hipótesis abiertas: los grupos enlazados del modo disperso **no** son organismos y no se ha demostrado replicación espontánea; la química extendida no muestra ventaja adaptativa en el lote exploratorio; el movimiento colectivo, la copia estructural y la química extendida son mecanismos diseñados y no se interpretan como emergencia.

## Entregado

| Fase | Estado | Evidencia |
|---|---|---|
| 1. Base C17 | Verificada | Compilación Make y CMake sin advertencias con `-Werror`; pruebas de generador y determinismo |
| 2. Transporte y calor | Verificada | Pruebas de límites, balances, subpasos y flujo |
| 3. Reacciones y enlaces | Verificada | Pruebas locales de energía, composición, simetría y eventos |
| 4. SDL3 y Linux | Verificada en X11/Xvfb y Wayland aislado con Weston | Render software y OpenGL; Weston headless aislado con escalas 1 y 2 (validación Wayland local sin ventanas de escritorio) |
| 5. Control heredable | Verificada | Copia, gradiente, mutación, coste, linaje; escenario Copia |
| 6. Experimentos | Verificada | Lotes de referencia (5/10/20 semillas), sensibilidad colectiva (720 corridas), emergencia10, copia estructural (70 + 60 corridas) |
| 7. Guardados y medición | Verificada | Restauración idéntica, rechazo de dañados, CSV, benchmarks y `ui_frames.py` con GPU |
| 8. Optimización | Verificada para ruta del generador | 9/9 hashes iguales; paleta y textura reutilizadas; caché de texto acotada |
| 9. Eventos del motor | Verificada | Anillo de 2048 eventos sin RNG ni cambios de hash; pruebas de tipos, límites y no interferencia; evento `STRUCT_COPY` |
| 10. Interfaz visual | Verificada localmente | Escenarios, inspector, cursor, zoom/pan, leyendas, ayuda, panel, tipografía escalable y capturas reales |
| 11. Escenarios guiados | Verificada | 6 escenarios con semilla fija, guía, objetivos y pruebas de eventos esperados |
| 12. Fase 7 experimental colectiva | Verificada y acotada | Movimiento colectivo opcional con colisiones y balance; sensibilidad en 720 corridas con 20 semillas y bordes periódico/cerrado |
| 13. Correcciones y accesibilidad | Verificada | `emergence.py` coherente, pluralización, contraste ≥4.5:1 en texto atenuado, reinicio exacto tras `--load`, foco de teclado `Tab`/`Enter`, prueba X11 real y test estático `accessibility` |
| 14. Copia estructural experimental | Verificada y acotada | Fase opcional `--structural-copy` con coste de enlaces, mutación por pérdida de enlace, rechazo de plantillas con enlaces que cruzan borde periódico y 130 corridas de controles/dispersión |
| 15. LSan y CI | Verificada | `tests/lsan.supp` suprime la fuga externa de libX11; CI usa SDL3 del sistema (Ubuntu), construye SDL3_ttf, ejecuta ctest, Weston headless aislado, X11, sanitizers y LSan X11 |
| 16. Química extendida y laboratorio visual | Verificada localmente | Bit opcional 64 (`--extended`): D trivalente catalizado por enlace, carga útil local 0..15, disipación y trabajo (enlaces, copia, colectivo), guardado v2 con `charge`; 9/9 hashes base intactos; selector con previsualizaciones, laboratorio de condiciones iniciales, vista Carga, pestaña Serie y capturas nuevas |
| 17. Auditoría energética | Verificada | `test_energy_audit` reproduce la ruta indirecta calor→carga, comprueba el rechazo sin carga y la aceptación con carga, y verifica en 4 semillas que `interna + carga` no aumenta en mundos extendidos (control negativo en base); documentadas las aproximaciones restantes |
| 18. Estructuras dinámicas | Verificada | Bits opcionales 128 (`--carried`) y 256 (`--reorganize`) con pruebas positivas/negativas de conservación, capacidad y energía; guardados v1/v2 compatibles y 9/9 hashes sin cambios |
| 19. Instrumentación científica | Verificada | `LifeCounters` independiente del anillo de 2048 y de su máscara (`test_counters` con 6000 operaciones, no guardado ni en hash); `LifeGroups` con histograma de tamaños, anillos/árboles, ramificados, grado máximo y firmas distintas; CSV de 69 columnas sin muestreo del anillo |
| 20. Visualización | Verificada localmente | Inspector con desglose energético y topología de grupo, identidad fiable solo mientras persiste el mismo conjunto de sitios, pestaña Detalles con contadores científicos, gráficas con escala absoluta/normalizada explícita (botón o tecla M) y unidades; eventos REWIRE/CARRY dibujados |
| 21. Experimentos y rendimiento | Verificada localmente | 200 + 25 + 25 corridas con identidad de carga 250/250 y restricción de energía útil 160/160 en extendidas; perfilado de fases nuevas (`--profile`) en 256×256; sanitizadores y 9/9 hashes verificados |

## Pruebas ejecutadas

Comandos y resultados en este entorno (Arch Linux, GCC 16.2.1, SDL 3.4.22, SDL3_ttf 3.2.2, GPU AMD Radeon integrada):

```sh
cmake -S . -B build-linux -G Ninja -DCMAKE_BUILD_TYPE=Release -DLIFE_REQUIRE_SDL=ON
cmake --build build-linux
ctest --test-dir build-linux --output-on-failure
# 9/9: life-tests, view-tests, camera-tests, cli-integration, accessibility,
#       sdl-input, sdl-smoke, x11-ui, wayland-smoke (weston instalado)
make BUILD=/tmp/.../make-linux-test CFLAGS='-O2 -g -std=c17 -Wall -Wextra -Wpedantic -Werror' all
# compilación Make con -Werror sin avisos
SAN=$(mktemp -d -p ~/Develop/.tmp vida-san-XXXXXX)
cmake -S . -B "$SAN/build" -G Ninja -DLIFE_GRAPHICS=OFF -DLIFE_SANITIZE=ON -DCMAKE_BUILD_TYPE=Debug
cmake --build "$SAN/build"
ASAN_OPTIONS=detect_leaks=1 ctest --test-dir "$SAN/build" --output-on-failure
# 5/5 con AddressSanitizer, UndefinedBehaviorSanitizer y LeakSanitizer
# SDL sanitizado: sdl-tests con driver dummy y ASAN_OPTIONS=detect_leaks=1 pasa;
# life-sim X11 con LSAN_OPTIONS=suppressions=tests/lsan.supp termina exit=0
# (se suprimen 2 asignaciones externas de 51 bytes de libX11).
```

`life-tests`, la CLI y `sdl-tests` (driver dummy) pasan con `ASAN_OPTIONS=detect_leaks=1`. En X11 con `detect_leaks=1` y `LSAN_OPTIONS=suppressions=tests/lsan.supp` se suprimen 2 asignaciones externas de 51 bytes en `libX11` (`_Xutf8TextListToTextProperty`) y el proceso termina con código 0.

Pruebas de interfaz en X11 aislado con `Xvfb` y `xdotool` (`tests/test_x11.py`, integrada en ctest): arranque real, clic en el selector, clic en Paso y Continuar/Pausar, Guardar + carga headless comparando hash con la referencia, redimensionado a 820×560, Reiniciar, Reiniciar tras `--load` habiendo sobrescrito el archivo cargado, y creación por teclado de un universo experimental extendido (pestaña, química, Crear universo) comparando su hash con la referencia headless. En `tests/test_sdl.c`: teclado, pausa+paso determinista, interacciones en pausa sin mutar el mundo (incluida la vista Carga), selector, foco de teclado en tarjetas del selector y en el botón Paso, pestañas y creación del universo experimental. `tests/test_life.c` cubre D trivalente, ramificación catalizada, relajación a carga, disipación, enlaces pagados con carga, movimiento colectivo extendido, guardado v2, rechazo de mezclas v1/v2 y métricas de ciclos/ramas.

Wayland y GPU:

- Smoke test Wayland aislado tras los cambios: `bash tests/test_wayland.sh build-linux/life-sim` con Weston 15.0.1 (`--backend=headless-backend.so`, `XDG_RUNTIME_DIR` temporal) pasó a escala 1 y escala 2: `SDL video: wayland`, `SDL renderer: opengl`, `Wayland headless smoke tests passed (scale 1 and 2)`. No se abrieron ventanas en la sesión de escritorio.
- `benchmarks/ui_frames.py` (mediciones del cierre anterior en `experiments/results/ui_frames.csv`, conservadas como referencia histórica): Xvfb/software 300 fotogramas 7,30 s de pared y 11,06 s CPU (37,49 ms CPU/fotograma); Wayland/opengl 120 fotogramas 3,02 s de pared y 0,49 s CPU (5,47 ms CPU/fotograma); X11/opengl 120 fotogramas 3,31 s y 0,37 s CPU (4,11 ms CPU/fotograma); Wayland/software 4,01 s y 2,17 s CPU (19,11 ms CPU/fotograma). Tras el rediseño de interfaz, la medición aislada en Xvfb/software (`experiments/results/ui_frames_v2.csv`, 300 fotogramas) dio 8,21 s de pared y 12,27 s CPU (41,64 ms CPU/fotograma), compatible con la medición previa dentro del ruido de la máquina compartida; no se lanzaron ventanas GPU en la sesión visible para esta validación.
- Wayland aislado: `weston` 15.0.1 instalado en la máquina local; `tests/test_wayland.sh` (integrado en ctest como `wayland-smoke`) arranca `weston --backend=headless-backend.so --socket=wayland-life` con `XDG_RUNTIME_DIR` temporal y valida `--ui-frames 3` a escala 1 y escala 2 (`--scale=2`, con `--scenario reaccion`); ambos casos terminan con `SDL video: wayland` y `SDL renderer: opengl`. La CI también ejecuta Weston headless aislado (paso propio y `wayland-smoke` en ctest) con SDL3 del sistema y SDL3_ttf 3.2.0 construida desde fuente; run `50361734250` pasó en verde.

Benchmarks: `benchmarks/run.py --steps 100 --repeats 1` con el binario actual produjo los 9 hashes de `benchmarks/results/reference.csv` sin cambios (9/9 coincidencias). Experimentos ejecutados: `emergence10` (40 corridas), `structural_copy` (70 corridas), `structural_dispersed` (60 corridas), `collective_sensitivity` (720 corridas), `reference20` (180 corridas) y los lotes nuevos de química extendida `extended_chemistry_v2` (200 corridas, identidad 200/200 y restricción de energía útil 160/160 en extendidas), `extended_chemistry_density` (25 corridas a densidad 200) y `extended_chemistry_long` (25 corridas a 600 pasos), todos con `--check` y balance correcto; resultados en [experimentos.md](experimentos.md). Perfilado (`--profile`, 100 pasos, 256×256, semilla 42, densidad 450): `transport` ~0,10 s, `diffusion` ~0,16 s, `chemistry` ~0,06 s, `bonds` ~0,07 s; fases nuevas: `extended` ~0,014 s, `reorganization` ~0,065 s, `collective` ~0,049 s, `structural_copy` ~0,045 s (sin optimizar todavía; se midió antes de decidir). Capturas nuevas revisadas visualmente en `docs/capturas/` (generadas en Xvfb aislado; la ventana real de Wayland solo se usó para el smoke test de 3 fotogramas).

## Limitaciones registradas

- **Wayland aislado/HiDPI:** Weston headless aislado funciona a escalas 1 y 2; toda la validación Wayland local y las capturas se hacen aisladas (Weston headless / Xvfb), sin ventanas en el escritorio del usuario. HiDPI multipantalla real (varios monitores o escala fraccional en hardware) queda pendiente de una sesión con esos monitores.
- **Accesibilidad:** hay foco de teclado visible, contraste verificado por prueba estática y prueba X11 de interacción; no hay lector de pantalla ni auditoría automática completa de todas las vistas.
- **Modelo:** los grupos enlazados del modo disperso son agrupaciones de componentes, no organismos. No se ha demostrado replicación estructural espontánea: en `emergence10` los candidatos conservadores son árboles de 4–5 sitios sin ningún caso de ≥ 6. La difusión entera congela gradientes menores que `4 × substeps`; el movimiento colectivo es rígido, rechaza cruces de borde periódico y no cambia el calor de sitio. La copia estructural es una fase experimental diseñada, desactivada por defecto, con mutación por pérdida de enlace; no es evidencia de emergencia.
- **Interfaz:** el modo respaldo sin SDL3_ttf usa texto de depuración de SDL sin acentos escalables. La máscara de eventos de difusión se activa solo en vistas térmicas para no saturar el historial. El anillo de eventos conserva 2048 eventos; la UI conserva los 48 más recientes y dibuja solo las filas visibles del panel. La pestaña Serie dibuja hasta 200 puntos recientes de un anillo de 240 muestras, con escala normalizada por serie o absoluta compartida (botón o tecla M), unidades y máximo visible; se muestrea al cambiar de tick (como máximo ~5 veces/s corriendo, y en cada paso manual). La identidad de un grupo seleccionado solo se declara fiable mientras persiste exactamente el mismo conjunto de sitios conectados; si cambia, se avisa y se deja de rastrear.
- **Química extendida:** la carga útil es un depósito de 0..15 por sitio; sin `--carried` no se difunde ni viaja con el componente, y con `--carried` viaja con componentes libres y con el remanente de grupos movidos respetando el máximo 15. La reacción inversa C→A+B y la formación de R se pagan con carga en mundos extendidos (nunca con calor), y el trabajo se paga en enlaces, copia estructural y movimiento colectivo; la carga gastada o decaída se convierte en calor. La única fuente de carga es la relajación D→C (energía interna 4→3) y D solo se forma desde A+B junto a un enlace; no existe ruta calor→carga y la energía química útil (interna+carga) es no creciente en mundos extendidos (verificado). Aproximaciones restantes: el enlace vecino actúa como catalizador abstracto no consumido, la capacidad está limitada a 15, el trabajo se disipa como calor sin temperatura ni entropía, y las probabilidades son reglas estocásticas por visita. `--reorganize` migra un enlace localmente conservando número de enlaces y energía, sin crear/destruir enlaces. Son mecanismos diseñados y opcionales; los lotes de 200/25/25 corridas no muestran aumento de grupos/enlaces frente a la base ni ventaja adaptativa, sí menos grupos y enlaces, más configuraciones distintas, D y carga en la mayoría de corridas, reacción inversa pagada con carga, y rewires/carry cuando se activan. Hacen falta más horizontes, densidades, tamaños y semillas antes de conclusiones generales.
- **Instrumentación:** `LifeCounters` se actualiza en cada operación aceptada con independencia del anillo visual; es tiempo de ejecución y no se guarda. La diversidad de configuraciones usa firmas gruesas (conteos de tipo/grado, parejas enlazadas y ciclos), no isomorfismo exacto; los ciclos se calculan por rango (enlaces−sitios+grupos). Un mayor número de enlaces no se trata como complejidad funcional ni evolución.
- **Medición:** los resultados de selección, recuperación funcional, sensibilidad y química extendida se basan en 5–20 semillas y son exploratorios; no establecen ventaja adaptativa ni recuperación funcional general. Los contadores de eventos del CSV de la CLI ya no muestrean el anillo de 2048 eventos: usan `LifeCounters` del motor y no pierden conteos en pasos grandes.

## Lista priorizada de trabajo pendiente

1. Validar HiDPI multipantalla/escala fraccional en hardware con varios monitores; el smoke test headless a escalas 1 y 2 ya está cubierto.
2. Completar accesibilidad con lector de pantalla y auditoría automática de foco/contraste en todas las vistas y tamaños (el foco de teclado y las pestañas del selector ya son navegables).
3. Ampliar semillas, tamaños, densidades y horizontes de la química extendida, la selección adaptativa, la recuperación funcional y la sensibilidad del movimiento colectivo antes de interpretarlas como conclusiones generales.
4. Estudiar combinaciones de fases (copia estructural + carga, colectivo + carga en mundos grandes) y medir el coste de la química extendida frente a la base.
5. Evaluar regiones activas, atlas de sprites/glifos, SIMD o paralelismo solo después de medir sus costes y verificar balances; la ruta actual sigue siendo un hilo determinista.
6. Definir si las fases experimentales (colectiva, copia estructural, química extendida) se mantienen como herramientas didácticas o se retiran tras más estudios en mundos dispersos.
