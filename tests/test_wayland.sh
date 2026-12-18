#!/usr/bin/env bash
# Isolated Wayland smoke test with Weston headless (never touches the user session).
set -euo pipefail
binary="${1:?usage: test_wayland.sh /path/to/life-sim}"
binary="$(realpath "$binary")"
if ! command -v weston >/dev/null; then
  echo "weston not installed" >&2
  exit 1
fi

run_case() {
  local scale="$1"
  local extra="$2"
  local runtime
  runtime="$(mktemp -d)"
  chmod 700 "$runtime"
  local log
  log="$(mktemp)"
  XDG_RUNTIME_DIR="$runtime" weston --backend=headless-backend.so --socket=wayland-life \
    --idle-time=0 --width=1440 --height=900 --scale="$scale" >"$log" 2>&1 &
  local weston_pid=$!
  trap 'kill "$weston_pid" 2>/dev/null || true; wait "$weston_pid" 2>/dev/null || true; rm -rf "$runtime" "$log"' RETURN
  for _ in $(seq 1 100); do
    [ -S "$runtime/wayland-life" ] && break
    if ! kill -0 "$weston_pid" 2>/dev/null; then
      echo "weston exited during startup:" >&2
      cat "$log" >&2
      return 1
    fi
    sleep 0.1
  done
  if [ ! -S "$runtime/wayland-life" ]; then
    echo "weston did not create the Wayland socket:" >&2
    cat "$log" >&2
    return 1
  fi
  set +e
  XDG_RUNTIME_DIR="$runtime" WAYLAND_DISPLAY=wayland-life SDL_VIDEODRIVER=wayland \
    timeout 30 "$binary" --video-driver wayland --ui-frames 3 $extra >"$log.ui" 2>&1
  local code=$?
  set -e
  cat "$log.ui"
  if [ "$code" -ne 0 ]; then
    echo "life-sim failed under headless weston scale=$scale (exit $code):" >&2
    cat "$log" >&2
    return 1
  fi
  grep -q '^SDL video: wayland$' "$log.ui"
}

run_case 1 ""
run_case 2 "--scenario reaccion"
echo "Wayland headless smoke tests passed (scale 1 and 2)"
