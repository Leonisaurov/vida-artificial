# Estado y continuidad

Actualizado tras crear el repositorio remoto, validar Wayland real/GPU local y cerrar los pendientes de pruebas.

Repositorio: https://github.com/Leonisaurov/vida-artificial

CI remota verificada en GitHub Actions (run `50249298937`, commit `23a08a3`): todos los pasos en verde — SDL3 del sistema, SDL3_ttf, `Build and test` (9/9 con `x11-ui` y `wayland-smoke`), Wayland smoke test con Weston headless aislado, X11 smoke test, Sanitizers y X11 sanitizers con supresión LSan.

## Resumen

El proyecto compila en C17 con motor determinista, conservación de materia/energía, guardados compatibles y pruebas. La interfaz SDL3 es un laboratorio visual en español: barra superior con controles claros, panel lateral plegable con inspector y actividad, vistas de materia/calor/energía/estructuras con leyenda numérica, ayuda modal, selector de escenarios reproducibles, eventos del motor visibles con historial, selección de grupos enlazados, foco de teclado visible y tipografía escalable. El formato de guardado y la trayectoria del motor con la configuración predeterminada no cambiaron (9/9 hashes de benchmark idénticos a la referencia).

Hechos comprobados: el motor conserva masa y energía con `--check`; los escenarios producen los eventos esperados; la interfaz no modifica el mundo en pausa; la copia estructural experimental solo se activa con `--structural-copy` y supera sus controles positivos y negativos; la interfaz se validó con GPU integrada AMD Radeon en Wayland real (sesión del host), X11/XWayland y Wayland aislado con Weston headless (escalas 1 y 2). Hipótesis abiertas: los grupos enlazados del modo disperso **no** son organismos y no se ha demostrado replicación espontánea; el movimiento colectivo y la copia estructural experimentales no se interpretan como emergencia.

## Entregado

| Fase | Estado | Evidencia |
|---|---|---|
| 1. Base C17 | Verificada | Compilación Make y CMake sin advertencias con `-Werror`; pruebas de generador y determinismo |
| 2. Transporte y calor | Verificada | Pruebas de límites, balances, subpasos y flujo |
| 3. Reacciones y enlaces | Verificada | Pruebas locales de energía, composición, simetría y eventos |
| 4. SDL3 y Linux | Verificada en X11/Xvfb, Wayland real y Wayland aislado | Render software y OpenGL; Wayland real con AMD Radeon; Weston headless aislado con escalas 1 y 2 |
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

## Pruebas ejecutadas

Comandos y resultados en este entorno (Arch Linux, GCC 16.2.1, SDL 3.4.22, SDL3_ttf 3.2.2, GPU AMD Radeon integrada):

```sh
make BUILD=build-linux all test
# All life tests passed / View tests passed / Camera geometry tests passed
python3 tests/test_cli.py build-linux/life-sim
# CLI integration passed
python3 tests/test_accessibility.py src/graphics/ui.c
# Accessibility contrast and focus checks passed
cmake -S . -B build-linux -G Ninja -DCMAKE_BUILD_TYPE=Release -DLIFE_REQUIRE_SDL=ON
cmake --build build-linux
ctest --test-dir build-linux --output-on-failure
# 9/9: life-tests, view-tests, camera-tests, cli-integration, accessibility,
#       sdl-input, sdl-smoke, x11-ui, wayland-smoke (weston instalado)
cmake -S . -B build-sanitize -G Ninja -DLIFE_GRAPHICS=OFF -DLIFE_SANITIZE=ON -DCMAKE_BUILD_TYPE=Debug
cmake --build build-sanitize
ASAN_OPTIONS=detect_leaks=1 ctest --test-dir build-sanitize --output-on-failure
# 5/5 con AddressSanitizer, UndefinedBehaviorSanitizer y LeakSanitizer
```

Compilación con `-Werror` (`-Wall -Wextra -Wpedantic`) sin avisos. `life-tests`, la CLI y `sdl-tests` (driver dummy) pasan con `ASAN_OPTIONS=detect_leaks=1`. En X11 con `detect_leaks=1` y `LSAN_OPTIONS=suppressions=tests/lsan.supp` se suprimen 2 asignaciones externas de 51 bytes en `libX11` (`_Xutf8TextListToTextProperty`) y el proceso termina con código 0.

Pruebas de interfaz en X11 aislado con `Xvfb` y `xdotool` (`tests/test_x11.py`, integrada en ctest): arranque real, clic en el selector, clic en Paso y Continuar/Pausar, Guardar + carga headless comparando hash con la referencia, redimensionado a 820×560, Reiniciar y Reiniciar tras `--load` habiendo sobrescrito el archivo cargado. En `tests/test_sdl.c`: teclado, pausa+paso determinista, interacciones en pausa sin mutar el mundo, selector, foco de teclado en tarjetas del selector y en el botón Paso.

Wayland y GPU:

- `./build-linux/life-sim --video-driver wayland --ui-frames 3` sobre la sesión Wayland real del host (GNOME, AMD Radeon): `SDL video: wayland`, `SDL renderer: opengl`.
- `benchmarks/ui_frames.py` en `experiments/results/ui_frames.csv`: Xvfb/software 300 fotogramas 7,30 s de pared y 11,06 s CPU (37,49 ms CPU/fotograma); Wayland/opengl real 120 fotogramas 3,02 s de pared y 0,49 s CPU (5,47 ms CPU/fotograma); X11/XWayland/opengl 120 fotogramas 3,31 s y 0,37 s CPU (4,11 ms CPU/fotograma); Wayland/software 4,01 s y 2,17 s CPU (19,11 ms CPU/fotograma). El tiempo de pared está dominado por presentación/vsync. Esas pruebas Wayland fueron sobre la sesión del host, no en un compositor aislado.
- Wayland aislado: `weston` 15.0.1 instalado en la máquina local; `tests/test_wayland.sh` (integrado en ctest como `wayland-smoke`) arranca `weston --backend=headless-backend.so --socket=wayland-life` con `XDG_RUNTIME_DIR` temporal y valida `--ui-frames 3` a escala 1 y escala 2 (`--scale=2`, con `--scenario reaccion`); ambos casos terminan con `SDL video: wayland` y `SDL renderer: opengl`. La CI también ejecuta Weston headless aislado (paso propio y `wayland-smoke` en ctest) con SDL3 del sistema y SDL3_ttf 3.2.0 construida desde fuente, y pasó en verde.

Benchmarks: `benchmarks/run.py` con el binario nuevo produjo los 9 hashes de `benchmarks/results/reference.csv` sin cambios. Experimentos ejecutados: `emergence10` (40 corridas), `structural_copy` (70 corridas), `structural_dispersed` (60 corridas), `collective_sensitivity` (720 corridas), `reference20` (180 corridas), todos con `--check` y balance correcto; resultados en [experimentos.md](experimentos.md).

## Limitaciones registradas

- **Wayland aislado/HiDPI:** Weston headless aislado funciona a escalas 1 y 2; HiDPI multipantalla real (varios monitores o escala fraccional en hardware) queda pendiente de una sesión con esos monitores. La sesión Wayland real del host se probó además como smoke test no aislado.
- **Accesibilidad:** hay foco de teclado visible, contraste verificado por prueba estática y prueba X11 de interacción; no hay lector de pantalla ni auditoría automática completa de todas las vistas.
- **Modelo:** los grupos enlazados del modo disperso son agrupaciones de componentes, no organismos. No se ha demostrado replicación estructural espontánea: en `emergence10` los candidatos conservadores son árboles de 4–5 sitios sin ningún caso de ≥ 6. La difusión entera congela gradientes menores que `4 × substeps`; el movimiento colectivo es rígido, rechaza cruces de borde periódico y no cambia el calor de sitio. La copia estructural es una fase experimental diseñada, desactivada por defecto, con mutación por pérdida de enlace; no es evidencia de emergencia.
- **Interfaz:** el modo respaldo sin SDL3_ttf usa texto de depuración de SDL sin acentos escalables. La máscara de eventos de difusión se activa solo en vistas térmicas para no saturar el historial. El anillo de eventos conserva 2048 eventos; la UI conserva los 48 más recientes y dibuja solo las filas visibles del panel.
- **Medición:** los resultados de selección, recuperación funcional y sensibilidad se basan en 10–20 semillas y son exploratorios; no establecen ventaja adaptativa ni recuperación funcional general.

## Lista priorizada de trabajo pendiente

1. Validar HiDPI multipantalla/escala fraccional en hardware con varios monitores; el smoke test headless a escalas 1 y 2 ya está cubierto.
2. Completar accesibilidad con lector de pantalla y auditoría automática de foco/contraste en todas las vistas y tamaños.
3. Ampliar semillas, tamaños y condiciones de borde antes de interpretar selección adaptativa, recuperación funcional o sensibilidad del movimiento colectivo como conclusiones generales.
4. Evaluar regiones activas, atlas de sprites/glifos o paralelismo solo después de medir sus costes y verificar balances.
5. Definir si la fase experimental de copia estructural se mantiene como herramienta docente o se retira tras más estudios en mundos dispersos.
