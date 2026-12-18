# Vida artificial

[![CI](https://github.com/Leonisaurov/vida-artificial/actions/workflows/ci.yml/badge.svg)](https://github.com/Leonisaurov/vida-artificial/actions/workflows/ci.yml)

Laboratorio visual de materia y energía abstractas en una cuadrícula 2D. El motor determinista está escrito en C17 y la interfaz en SDL3 (Wayland/X11). Incluye ejecución sin ventana, guardados verificados, escenarios guiados reproducibles y herramientas de experimentación.

El modo disperso estudia organización local mediante enlaces. Los grupos enlazados observados **no son organismos vivos ni evidencia de replicación espontánea**. El replicante `R` y la copia con herencia y mutación solo existen en el control programado del escenario *Copia*. Las fases `--collective` y `--structural-copy` son mecanismos experimentales opcionales, desactivados por defecto y diseñados para estudiar movimiento y copia de grupos sin cambiar la trayectoria predeterminada.

![Selector de escenarios](docs/capturas/01-selector-escenarios.png)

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
5. Prueba las vistas con las teclas `1`–`4` o los botones superiores: **Materia**, **Calor**, **Energía** y **Estructuras**. La leyenda inferior cambia con la vista seleccionada; en *Estructuras* cada grupo conectado recibe un color y se dibujan sus enlaces.
6. Haz clic en una fila de **Actividad** para pausar y fijar ese suceso en el mapa; un segundo clic lo desfija. El inspector de **Detalles** conserva los valores técnicos (tick exacto, subpasos, semilla, energía, hash).
7. **Reiniciar** reconstruye exactamente el estado inicial del escenario con la misma semilla. **Guardar** (o `F5`) escribe `world.life` en el directorio actual.
8. **Ayuda** (`F1`) explica controles, lenguaje visual y límites del modelo en cualquier momento. Con `Tab` se recorre cada control con un foco visible y `Enter` o `Espacio` lo activa; `Esc` suelta el foco, cierra el diálogo o sale.

### Qué representa cada elemento

| Elemento | Representación | Significado |
|---|---|---|
| Vacío | Fondo oscuro | Sitio sin componente; puede contener calor |
| A | Círculo azul + letra A | Componente libre, masa 1, composición A |
| B | Cuadrado ámbar + letra B | Componente libre, masa 1, composición B |
| C | Rombo verde + letra C | Producto de A + B, masa 2, composición A+B |
| R | Anillo hexagonal magenta + letra R | Replicante del control programado; nunca aparece espontáneamente |
| Enlaces | Líneas entre centros de sitios | Unen componentes; consumen/devuelven 1 de calor al formarse/romperse |
| Calor / Energía | Escala de color con leyenda numérica | Calor entero por sitio; Energía añade energía interna y enlace contado en su origen E/S |
| Grupos | Halos y enlaces del mismo color | Componentes conectados por enlaces (agrupaciones, no organismos) |
| Sucesos | Flechas, anillos, etiquetas breves y filas de Actividad | Operaciones que el motor aceptó realmente en ese paso |

La **selección sigue una posición fija** del mundo, no una entidad móvil. Si el componente se desplaza, se transforma o desaparece, el inspector lo comunica en un aviso. En un sitio enlazado se puede seleccionar todo el grupo conectado y ver sus miembros resaltados.

### Controles y atajos

| Acción | Control visible | Atajo |
|---|---|---|
| Pausar / continuar | botón Pausar / Continuar | `Espacio` |
| Avanzar un paso | botón Paso | `→` (en pausa) |
| Reiniciar exactamente | botón Reiniciar | — |
| Cambiar velocidad | botones `−` / `+` y etiqueta Normal, Rápida… | `+` / `−` |
| Cambiar vista | botones Materia, Calor, Energía, Estructuras | `1`–`4` |
| Seleccionar sitio | clic izquierdo | — |
| Seleccionar grupo enlazado | botón del inspector | `G` |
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

Pruebas incluidas: motor, generador, conservación, guardados, eventos, escenarios, movimiento colectivo, copia estructural experimental, paleta de píxeles, geometría de cámara/selección, integración CLI, accesibilidad estática de contraste/foco y pruebas SDL de entrada, pausa de solo lectura, selector, foco de teclado y arranque. Con CMake se añaden `x11-ui` (prueba real bajo Xvfb con clics, selector, redimensionado, guardado + hash y reinicio si `Xvfb` y `xdotool` están instalados) y `wayland-smoke` (Weston headless aislado a escalas 1 y 2 si `weston` está instalado): 8 pruebas sin Weston y 9 con Weston. Para sanitizadores:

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

Validado localmente con Weston 15.0.1 headless a escalas 1 y 2 (`SDL video: wayland`, `SDL renderer: opengl`) y también como smoke test real no aislado sobre una sesión GNOME Wayland con GPU integrada AMD Radeon. HiDPI multipantalla real queda pendiente de hardware con varios monitores.

Validación X11 aislada con Xvfb (no usa la sesión gráfica del usuario):

```sh
Xvfb :99 -screen 0 1440x900x24 -nolisten tcp -ac &
DISPLAY=:99 ./build-linux/life-sim --video-driver x11 --renderer software --scenario reaccion
DISPLAY=:99 import -window root captura.png
python3 tests/test_x11.py build-linux/life-sim assets/fonts
```

Para Wayland se usa `--video-driver wayland` en una sesión con compositor (por ejemplo Weston headless en CI, que usa SDL3 del sistema, construye SDL3_ttf y ejecuta el smoke test aislado). En este entorno se validó X11 bajo Xvfb, el escalado mínimo 820×560, Wayland real sobre la sesión del host (no aislado) y Wayland aislado con Weston headless a escalas 1 y 2 (ver [docs/estado.md](docs/estado.md)).

## Ejecutar sin ventana

```sh
./build-linux/life-sim --headless --width 256 --height 256 --seed 42 --steps 1000 --check
./build-linux/life-sim --headless --mode control --flux 16 --mutation 500 --steps 1000 --csv control.csv --every 50 --save world.life
./build-linux/life-sim --headless --load world.life --steps 500 --save continued.life
./build-linux/life-sim --headless --scenario reaccion --steps 5 --check
./build-linux/life-sim --headless --width 24 --height 24 --density 350 --collective --steps 40 --check
./build-linux/life-sim --headless --width 24 --height 24 --density 450 --structural-copy --steps 60 --check
./build-linux/life-sim --help
```

`--scenario ID` abre uno de los escenarios reproducibles (`primeros-pasos`, `reaccion`, `enlaces`, `difusion`, `copia`, `disperso`). `--collective` activa la fase experimental de movimiento rígido de grupos enlazados y `--structural-copy` la copia estructural por plantilla con mutación por pérdida de enlace (ver [docs/modelo.md](docs/modelo.md)); ninguna se activa por defecto y no alteran la trayectoria ni los hashes de los mundos existentes. La copia estructural es un mecanismo diseñado y no evidencia de emergencia espontánea.

## Escenarios guiados

| # | Escenario | Qué observar |
|---|---|---|
| 1 | Primeros componentes y movimiento | Transporte de A, B y C libres; conservación de masa; flechas de desplazamiento |
| 2 | Reacción A + B → C con liberación de calor | Transformación aceptada, calor +1, reacción inversa posterior; energía total constante |
| 3 | Formación y ruptura de enlaces | Enlaces ya presentes y nuevos; vista Estructuras con grupos conectados |
| 4 | Difusión térmica | Bandas de calor que se suavizan con corrección entera; flechas de difusión y escala |
| 5 | Copia programada con herencia y mutación | Nacimientos de R, gen de dos bits, mutaciones y linaje; control diseñado, no emergencia |
| 6 | Mundo disperso para estudiar organización | Grupos enlazados sin R ni nacimientos; organización local que no demuestra replicación |

Los escenarios son configuraciones preparadas con semilla fija para enseñar reglas concretas. No fabrican organismos ni replicación espontánea. Se puede salir de cualquiera con **Escenarios** y volver a abrir otro.

## Experimentos

```sh
python3 experiments/run.py --binary build-linux/life-sim --output experiments/results/my-run --size 48 --steps 300 --every 30 --seeds 1 2 3 4 5
python3 experiments/summarize.py experiments/results/my-run
python3 experiments/emergence.py --binary build-linux/life-sim --output experiments/results/my-emergence --size 48 --steps 300 --every 30 --seeds 1 2 3 4 5
python3 experiments/collective_sensitivity.py --binary build-linux/life-sim --output experiments/results/collective_sensitivity.csv --duration 120 --seeds 1 2 3 4 5 6 7 8 9 10 --sizes 24 48 96 --substeps 1 2 4
python3 experiments/structural_copy.py --binary build-linux/life-sim --output experiments/results/structural_copy --seeds 1 2 3 4 5 6 7 8 9 10 --steps 300
python3 benchmarks/run.py --binary build-linux/life-sim --output benchmarks/results/my-machine.csv --steps 100 --repeats 3
python3 benchmarks/ui_frames.py --binary build-linux/life-sim --output experiments/results/ui_frames.csv --frames 300
python3 benchmarks/ui_frames.py --binary build-linux/life-sim --no-xvfb --video-driver wayland --renderer auto --output experiments/results/ui_frames_gpu.csv --frames 120
```

`emergence.py` aplica criterios predefinidos de persistencia, mantenimiento, recambio de componentes, recuperación tras perturbación y replicación estructural independientes de la posición, separando el control programado de los mundos dispersos. `structural_copy.py` ejecuta los controles positivos y negativos de la fase experimental de copia estructural. Los resultados de referencia y su interpretación están en [docs/experimentos.md](docs/experimentos.md).

## Tipografía y licencia

La interfaz usa **Liberation Sans** (Regular y Bold), incluida en `assets/fonts/` bajo SIL Open Font License 1.1; el texto de la licencia está en `assets/fonts/LiberationSans-LICENSE.txt`. Procede de los paquetes `ttf-liberation` del sistema (según la licencia incluida: datos digitalizados con copyright de Google Corporation y Red Hat, Inc.). Se renderiza con SDL3_ttf cuando está disponible; si no se encuentra, el programa avisa y recurre al texto de depuración de SDL. Las rutas de búsqueda incluyen `LIFE_FONT_DIR`, `assets/fonts`, rutas relativas al ejecutable instalado (`../share/vida-artificial/fonts`) y directorios habituales de Liberation Sans. La caché de texturas de texto tiene un tamaño acotado de 1024 entradas y sustituye una entrada con un cursor circular cuando se llena, sin vaciar toda la caché.

## Documentación

- [Modelo, eventos y balances](docs/modelo.md)
- [Decisiones, arquitectura y límites](docs/decisiones.md)
- [Experimentos, criterios y resultados](docs/experimentos.md)
- [Estado, validación y pendientes](docs/estado.md)

Capturas reales tomadas en X11 bajo Xvfb: `docs/capturas/`.
