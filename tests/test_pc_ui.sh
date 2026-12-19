#!/usr/bin/env bash
# Isolated X11 smoke test for PCWorld SDL3 UI (pc-ui).
set -euo pipefail
BIN="${1:?binary required}"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
shot="$tmp/pc_ui.bmp"
env -u WAYLAND_DISPLAY -u XDG_SESSION_TYPE \
  SDL_VIDEODRIVER=x11 SDL_AUDIODRIVER=dummy SDL_RENDER_DRIVER=software \
  xvfb-run -a -s "-screen 0 1400x900x24 -nolisten tcp" \
  "$BIN" --scenario puente-termico --view 4 --details --frames 6 --screenshot "$shot" \
  >"$tmp/out.log" 2>"$tmp/err.log"
test -s "$shot"
python3 - "$shot" <<'PY'
import struct, sys
data = open(sys.argv[1], 'rb').read(54)
assert data[:2] == b'BM', 'no es BMP'
w, h = struct.unpack_from('<ii', data, 18)
assert abs(w) >= 1200 and abs(h) >= 700, (w, h)
print(f"pc-ui renderizado {abs(w)}x{abs(h)}")
PY
