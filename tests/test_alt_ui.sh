#!/usr/bin/env bash
# Isolated X11 smoke test for the second engine UI.  Runs its own Xvfb display,
# clears WAYLAND_DISPLAY and forces SDL's X11 video driver so SDL3 can never
# fall back to the user's desktop session (the earlier run lacked this and
# opened a Wayland window on the host).
set -euo pipefail
BIN="${1:?binary required}"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
shot="$tmp/alt_ui.bmp"
env -u WAYLAND_DISPLAY -u XDG_SESSION_TYPE \
  SDL_VIDEODRIVER=x11 SDL_AUDIODRIVER=dummy SDL_RENDER_DRIVER=software \
  xvfb-run -a -s "-screen 0 1400x900x24 -nolisten tcp" \
  "$BIN" --mode D --size 32 --seed 7 --frames 8 --screenshot "$shot" \
  >"$tmp/out.log" 2>"$tmp/err.log"
test -s "$shot"
bytes=$(stat -c%s "$shot")
if [ "$bytes" -lt 10000 ]; then
  echo "captura demasiado pequena: $bytes" >&2
  exit 1
fi
python3 - "$shot" <<'PY'
import struct, sys
data = open(sys.argv[1], 'rb').read(54)
assert data[:2] == b'BM', 'no es BMP'
w, h = struct.unpack_from('<ii', data, 18)
assert abs(w) >= 1200 and abs(h) >= 700, (w, h)
print(f"alt-ui renderizado {abs(w)}x{abs(h)} ({sys.argv[1]})")
PY
