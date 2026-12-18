#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
build_dir="${1:-build-linux}"
if ! command -v cmake >/dev/null; then
  echo "Falta CMake." >&2
  exit 1
fi
generator=()
if command -v ninja >/dev/null; then generator=(-G Ninja); fi
cmake -S . -B "$build_dir" "${generator[@]}" -DCMAKE_BUILD_TYPE=Release -DLIFE_REQUIRE_SDL=ON
cmake --build "$build_dir" --parallel
ctest --test-dir "$build_dir" --output-on-failure
"$build_dir/life-sim" --graphics-info
tested=0
wayland="${WAYLAND_DISPLAY:-wayland-0}"
if [[ "$wayland" = /* ]]; then socket="$wayland"; else socket="${XDG_RUNTIME_DIR:-/nonexistent}/$wayland"; fi
if [[ -S "$socket" ]]; then
  "$build_dir/life-sim" --video-driver wayland --ui-frames 3
  tested=$((tested + 1))
else
  echo "Wayland no disponible en esta sesión."
fi
if [[ -n "${DISPLAY:-}" ]]; then
  "$build_dir/life-sim" --video-driver x11 --renderer software --ui-frames 3
  tested=$((tested + 1))
else
  echo "X11 no disponible en esta sesión."
fi
if (( tested == 0 )) && [[ "${LIFE_REQUIRE_DISPLAY:-0}" = 1 ]]; then
  echo "Se solicitó una pantalla gráfica y no se encontró." >&2
  exit 1
fi
echo "Compilación y pruebas terminadas. Ejecuta $build_dir/life-sim para abrir la ventana."
