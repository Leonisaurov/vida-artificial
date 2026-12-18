# Estado y continuidad

Actualizado tras la auditoría, las correcciones de accesibilidad/experimentos y las ampliaciones de la fase 7.

## Resumen

El proyecto compila en C17 con motor determinista, conservación de materia/energía, guardados compatibles y pruebas. La interfaz SDL3 es un laboratorio visual en español: barra superior con controles claros, panel lateral plegable con inspector y actividad, vistas de materia/calor/energía/estructuras con leyenda numérica, ayuda modal, selector de escenarios reproducibles, eventos del motor visibles con historial, selección de grupos enlazados, foco de teclado visible y tipografía escalable. El formato de guardado y la trayectoria del motor con la configuración predeterminada no cambiaron (9/9 hashes de benchmark idénticos a la referencia).

Hechos comprobados: el motor conserva masa y energía con `--check`; los escenarios producen los eventos esperados; la interfaz no modifica el mundo en pausa; la copia estructural experimental solo se activa con `--structural-copy` y supera sus controles positivos y negativos. Hipótesis abiertas: los grupos enlazados del modo disperso **no** son organismos y no se ha demostrado replicación espontánea; el movimiento colectivo y la copia estructural experimentales no se interpretan como emergencia.

## Entregado

| Fase | Estado | Evidencia |
|---|---|---|
| 1. Base C17 | Verificada | Compilación Make y CMake sin advertencias con `-Werror`; pruebas de generador y determinismo |
| 2. Transporte y calor | Verificada | Pruebas de límites, balances, subpasos y flujo |
| 3. Reacciones y enlaces | Verificada | Pruebas locales de energía, composición, simetría y eventos |
| 4. SDL3 y Linux | Verificada en X11/Xvfb | Render software y OpenGL; Wayland headless definido en CI, pendiente de compositor local |
| 5. Control heredable | Verificada | Copia, gradiente, mutación, coste, linaje; escenario Copia |
| 6. Experimentos | Verificada | Lotes de referencia, referencia10, sensibilidad, sensibilidad colectiva, emergencia10 y controles de copia estructural |
| 7. Guardados y medición | Verificada | Restauración idéntica, rechazo de dañados, CSV, benchmarks y `ui_frames.py` |
| 8. Optimización | Verificada para ruta del generador | 9/9 hashes iguales; paleta y textura reutilizadas; caché de texto acotada |
| 9. Eventos del motor | Verificada | Anillo de 2048 eventos sin RNG ni cambios de hash; pruebas de tipos, límites y no interferencia; evento `STRUCT_COPY` |
| 10. Interfaz visual | Verificada localmente | Escenarios, inspector, cursor, zoom/pan, leyendas, ayuda, panel, tipografía escalable y capturas reales |
| 11. Escenarios guiados | Verificada | 6 escenarios con semilla fija, guía, objetivos y pruebas de eventos esperados |
| 12. Fase 7 experimental colectiva | Verificada y acotada | Movimiento colectivo opcional con colisiones y balance; sensibilidad en 180 corridas; resultado negativo de replicación |
| 13. Correcciones y accesibilidad | Verificada | `emergence.py` coherente, pluralización, contraste ≥4.5:1 en texto atenuado, reinicio exacto tras `--load`, foco de teclado `Tab`/`Enter` y prueba X11 real |
| 14. Copia estructural experimental | Verificada y acotada | Fase opcional `--structural-copy` con coste de enlaces, mutación por pérdida de enlace y 70 corridas de controles; no altera hashes por defecto |

## Pruebas ejecutadas

Comandos y resultados en este entorno (Linux, GCC 16.2.1, SDL 3.4.22, SDL3_ttf 3.2.2):

```sh
make BUILD=build-linux all test
# All life tests passed / View tests passed / Camera geometry tests passed
python3 tests/test_cli.py build-linux/life-sim
# CLI integration passed
cmake -S . -B build-linux -G Ninja -DCMAKE_BUILD_TYPE=Release -DLIFE_REQUIRE_SDL=ON
cmake --build build-linux
ctest --test-dir build-linux --output-on-failure
# 7/7: life-tests, view-tests, camera-tests, cli-integration, sdl-input, sdl-smoke, x11-ui
cmake -S . -B build-sanitize -G Ninja -DLIFE_GRAPHICS=OFF -DLIFE_SANITIZE=ON -DCMAKE_BUILD_TYPE=Debug
cmake --build build-sanitize
ASAN_OPTIONS=detect_leaks=1 ctest --test-dir build-sanitize --output-on-failure
# 4/4 con AddressSanitizer, UndefinedBehaviorSanitizer y LeakSanitizer
```

También se compiló con `-Werror` (`-Wall -Wextra -Wpedantic`) sin avisos. `life-tests`, la CLI y `sdl-tests` (driver dummy) pasan con `ASAN_OPTIONS=detect_leaks=1`. En X11 con `detect_leaks=1` solo aparecen dos fugas de 51 bytes en `libX11` (`_Xutf8TextListToTextProperty`), ajenas al código del proyecto; por eso la ejecución X11 con LSan usa `detect_leaks=0` o requiere una supresión.

Pruebas de interfaz en X11 aislado con `Xvfb` (sin tocar la sesión gráfica del usuario) y `xdotool`:

- `tests/test_x11.py` automatiza el arranque real, clic en el selector, clic en Paso y Continuar/Pausar, clic en Guardar, guardado + carga headless comparando hash con la referencia, redimensionado a 820×560, Reiniciar y Reiniciar tras `--load` habiendo sobrescrito el archivo cargado (7/7 ctest).
- En `tests/test_sdl.c`: teclado, pausa+paso determinista, interacciones en pausa sin mutar el mundo, selector, foco de teclado en tarjetas del selector y en el botón Paso.
- Capturas reales en `docs/capturas/` (selector, reacción, estructuras/grupo, difusión, ayuda).

Benchmarks: `benchmarks/run.py` con el binario nuevo produjo los 9 hashes de `benchmarks/results/reference.csv` sin cambios. Experimentos ejecutados: `emergence10` (40 corridas), `structural_copy` (70 corridas), `collective_sensitivity` (180 corridas), `reference10` (90 corridas), todos con `--check` y balance correcto; resultados en [experimentos.md](experimentos.md).

## Limitaciones registradas

- **Entorno:** no hay compositor Wayland aislado instalado (`weston` ausente); Wayland real y HiDPI multipantalla no se validaron en esta máquina, solo X11/Xvfb, render software/OpenGL y escalado mínimo 820×560. La CI incluye smoke test de Weston headless y construye SDL3_ttf, pero no hay evidencia de una ejecución remota de CI en este directorio sin repositorio git. No hay sesión gráfica con GPU real/vsync; las mediciones de interfaz son con renderizador software.
- **Modelo:** los grupos enlazados del modo disperso son agrupaciones de componentes, no organismos. No se ha demostrado replicación estructural espontánea: en `emergence10` los candidatos conservadores son árboles de 4–5 sitios sin ningún caso de ≥ 6. La difusión entera congela gradientes menores que `4 × substeps`; el movimiento colectivo es rígido, rechaza cruces de borde periódico y no cambia el calor de sitio. La copia estructural es una fase experimental diseñada, desactivada por defecto, con mutación por pérdida de enlace; no es evidencia de emergencia.
- **Interfaz:** el modo respaldo sin SDL3_ttf usa texto de depuración de SDL sin acentos escalables; hay foco de teclado visible pero no lector de pantalla ni auditoría automática completa de accesibilidad. La máscara de eventos de difusión se activa solo en vistas térmicas para no saturar el historial. El anillo de eventos conserva 2048 eventos; la UI conserva los 48 más recientes y dibuja solo las filas visibles del panel.
- **Medición:** los resultados de selección, recuperación funcional y sensibilidad se basan en 10 semillas y son exploratorios; no establecen ventaja adaptativa ni recuperación funcional general.

## Lista priorizada de trabajo pendiente

1. Ejecutar el smoke test de Wayland en CI con Weston headless y validar Wayland real, HiDPI y multipantalla en hardware.
2. Medir la interfaz en GPU real con vsync y comparar renderizadores; las mediciones actuales son con Xvfb y software.
3. Completar accesibilidad con lector de pantalla y auditoría automática de contraste/foco en todas las vistas y tamaños.
4. Evaluar la fase experimental de copia estructural en mundos dispersos más grandes y con más semillas, y definir si se mantiene como herramienta docente o se retira.
5. Ampliar semillas, tamaños y condiciones de borde antes de interpretar selección adaptativa, recuperación funcional o sensibilidad del movimiento colectivo.
6. Añadir una supresión o prueba específica para la fuga externa de `libX11` bajo LSan en X11.
7. Evaluar regiones activas, atlas de sprites/glifos o paralelismo solo después de medir sus costes y verificar balances.
