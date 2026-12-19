#!/usr/bin/env bash
# Prueba grafica aislada Xvfb para cont-ui (nunca toca el escritorio del usuario).
set -euo pipefail
BIN="${1:?binario cont-ui requerido}"
command -v xvfb-run >/dev/null 2>&1 || { echo "sin xvfb-run, omito"; exit 0; }
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
shot="$tmp/cont_ui.bmp"
env -u WAYLAND_DISPLAY -u XDG_SESSION_TYPE \
  SDL_VIDEODRIVER=x11 SDL_AUDIODRIVER=dummy SDL_RENDER_DRIVER=software \
  xvfb-run -a -s "-screen 0 1280x800x24 -nolisten tcp" \
  "$BIN" --particles 250 --seed 7 --frames 40 --screenshot "$shot" \
  >"$tmp/out.log" 2>"$tmp/err.log"
test -s "$shot"
python3 - "$shot" <<'PY'
import struct, sys
data = open(sys.argv[1], 'rb').read(54)
assert data[:2] == b'BM', 'no es BMP'
w, h = struct.unpack_from('<ii', data, 18)
assert abs(w) >= 1000 and abs(h) >= 600, (w, h)
print(f"cont-ui renderizado {abs(w)}x{abs(h)}")
PY
echo "cont-ui-x11 OK"
