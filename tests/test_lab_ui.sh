#!/usr/bin/env bash
# Isolated X11 smoke test for unified laboratory launcher (lab-ui).
set -euo pipefail
BIN="${1:?binary required}"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
shot="$tmp/lab_ui.bmp"
env -u WAYLAND_DISPLAY -u XDG_SESSION_TYPE \
  SDL_VIDEODRIVER=x11 SDL_AUDIODRIVER=dummy SDL_RENDER_DRIVER=software \
  xvfb-run -a -s "-screen 0 1400x900x24 -nolisten tcp" \
  "$BIN" --universe pc --mode guided --frames 6 --screenshot "$shot" \
  >"$tmp/out.log" 2>"$tmp/err.log"
test -s "$shot"
python3 - "$shot" <<'PY'
import struct, sys
data = open(sys.argv[1], 'rb').read(54)
assert data[:2] == b'BM', 'no es BMP'
w, h = struct.unpack_from('<ii', data, 18)
assert abs(w) >= 1200 and abs(h) >= 600, (w, h)
print(f"lab-ui renderizado {abs(w)}x{abs(h)}")
PY
cmd="$("$BIN" --universe pc --mode experimental --print-cmd)"
echo "$cmd" | grep -q "pc-ui --scenario disperso"
cmd2="$("$BIN" --universe life --mode guided --print-cmd)"
echo "$cmd2" | grep -q "life-sim --scenario primeros-pasos"
cmd3="$("$BIN" --universe alt --mode experimental --print-cmd)"
echo "$cmd3" | grep -q "alt-ui --scenario 0"
echo "lab-ui commands verified"
