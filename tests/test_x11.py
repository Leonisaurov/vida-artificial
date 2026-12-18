#!/usr/bin/env python3
"""Isolated X11/Xvfb integration test: real mouse clicks, picker, save+hash, restart."""
import os
import pathlib
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import time

BINARY = pathlib.Path(sys.argv[1]).resolve()
FONT_DIR = pathlib.Path(sys.argv[2]).resolve() if len(sys.argv) > 2 else None


def wait_for(predicate, timeout=6.0, interval=0.05, message="timeout"):
    deadline = time.monotonic() + timeout
    last = None
    while time.monotonic() < deadline:
        last = predicate()
        if last:
            return last
        time.sleep(interval)
    raise AssertionError(f"{message} (last={last!r})")


def free_display():
    for n in range(90, 110):
        if not pathlib.Path(f"/tmp/.X11-unix/X{n}").exists() and not pathlib.Path(f"/tmp/.X{n}-lock").exists():
            return n
    raise AssertionError("no free X display number")


class Xvfb:
    def __init__(self):
        self.number = free_display()
        self.display = f":{self.number}"
        self.proc = subprocess.Popen(
            ["Xvfb", self.display, "-screen", "0", "1440x900x24", "-nolisten", "tcp", "-ac"],
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
        )
        wait_for(lambda: self.proc.poll() is None and pathlib.Path(f"/tmp/.X11-unix/X{self.number}").exists(),
                 timeout=5.0, message="Xvfb did not start")

    def close(self):
        if self.proc.poll() is None:
            self.proc.terminate()
            try:
                self.proc.wait(timeout=3.0)
            except subprocess.TimeoutExpired:
                self.proc.kill()


class Client:
    def __init__(self, xvfb, cwd, env_extra, extra_args):
        env = os.environ.copy()
        env["DISPLAY"] = xvfb.display
        env.pop("WAYLAND_DISPLAY", None)
        env.pop("SDL_VIDEODRIVER", None)
        env.pop("SDL_RENDER_DRIVER", None)
        if FONT_DIR:
            env["LIFE_FONT_DIR"] = str(FONT_DIR)
        env.update(env_extra)
        self.cwd = cwd
        self.env = env
        self.log_out = open(cwd / "ui.out", "wb")
        self.log_err = open(cwd / "ui.err", "wb")
        self.proc = subprocess.Popen(
            [str(BINARY), "--video-driver", "x11", "--renderer", "software", *extra_args],
            cwd=cwd, env=env, stdout=self.log_out, stderr=self.log_err,
        )
        self.wid, self.width, self.height = wait_for(
            self._window_ready, timeout=8.0, message="window not ready")
        self.scale = round(max(0.9, min(1.6, min(self.width / 1360.0, self.height / 860.0))) * 20.0) / 20.0

    def _window_ready(self):
        if self.proc.poll() is not None:
            raise AssertionError(f"life-sim exited early: {self.err_text()}")
        p = subprocess.run(["xdotool", "search", "--onlyvisible", "--name", "Vida artificial"],
                           env=self.env, text=True, capture_output=True)
        ids = [line.strip() for line in p.stdout.splitlines() if line.strip()]
        for wid in ids:
            p = subprocess.run(["xdotool", "getwindowgeometry", "--shell", wid],
                               env=self.env, text=True, capture_output=True)
            if p.returncode != 0:
                continue
            values = dict(line.split("=", 1) for line in p.stdout.splitlines() if "=" in line)
            if "WIDTH" not in values or "HEIGHT" not in values:
                continue
            time.sleep(0.35)
            if self.proc.poll() is not None:
                raise AssertionError(f"life-sim exited during startup: {self.err_text()}")
            # Re-check that the window still exists and is stable after startup.
            p2 = subprocess.run(["xdotool", "getwindowgeometry", "--shell", wid],
                                env=self.env, text=True, capture_output=True)
            if p2.returncode == 0:
                return wid, int(values["WIDTH"]), int(values["HEIGHT"])
        return None

    def err_text(self):
        self.log_err.flush()
        return (self.cwd / "ui.err").read_text(errors="replace")

    def xdo(self, *args):
        p = subprocess.run(["xdotool", *map(str, args)], env=self.env,
                           text=True, capture_output=True)
        if p.returncode != 0:
            self.log_err.flush()
            raise AssertionError(
                f"xdotool {' '.join(map(str, args))}: {p.stderr} "
                f"(alive={self.proc.poll() is None}, stderr={self.err_text()!r})")
        return p.stdout

    def click_at(self, x, y):
        self.xdo("mousemove", "--window", self.wid, int(round(x)), int(round(y)))
        time.sleep(0.03)
        self.xdo("click", "1")

    def geometry(self, wid=None):
        wid = wid or self.wid
        out = self.xdo("getwindowgeometry", "--shell", wid)
        values = dict(line.split("=", 1) for line in out.splitlines() if "=" in line)
        return int(values["WIDTH"]), int(values["HEIGHT"])

    def resize(self, width, height):
        self.xdo("windowsize", self.wid, width, height)
        wait_for(lambda: self.geometry() == (width, height), timeout=4.0,
                 message="window did not resize")
        time.sleep(0.35)
        self.width, self.height = self.geometry()
        self.scale = round(max(0.9, min(1.6, min(self.width / 1360.0, self.height / 860.0))) * 20.0) / 20.0

    # Layout coordinates derived from compute_layout() in src/graphics/ui.c.
    def click_paso(self):
        self.click_at(128.0 * self.scale, 74.0 * self.scale)

    def click_play(self):
        self.click_at(35.0 * self.scale, 74.0 * self.scale)

    def click_restart(self):
        self.click_at(200.0 * self.scale, 74.0 * self.scale)

    def click_save(self):
        self.click_at(self.width - 50.0 * self.scale, 74.0 * self.scale)

    def click_picker_card1(self):
        # Window at scale 1 is 1360x860; picker card 1 spans x=118..675, y=96..326.
        self.click_at(300.0 * self.scale, 180.0 * self.scale)

    def close(self):
        try:
            self.xdo("key", "--window", self.wid, "Escape")
        except Exception:
            pass
        try:
            self.proc.wait(timeout=3.0)
        except subprocess.TimeoutExpired:
            self.proc.terminate()
            try:
                self.proc.wait(timeout=2.0)
            except subprocess.TimeoutExpired:
                self.proc.kill()
        self.log_out.close()
        self.log_err.close()
        if self.proc.returncode not in (0, None, -signal.SIGTERM):
            raise AssertionError(f"life-sim exit={self.proc.returncode}: {self.err_text()}")


def headless(*args, cwd):
    p = subprocess.run([str(BINARY), "--headless", *map(str, args)],
                       cwd=cwd, text=True, capture_output=True)
    if p.returncode != 0:
        raise AssertionError(f"headless {args}: exit={p.returncode}\n{p.stdout}\n{p.stderr}")
    m = re.search(r"tick=(\d+) .*hash=([0-9a-f]+) .*balanced=yes", p.stdout)
    if not m:
        raise AssertionError(f"unexpected headless output: {p.stdout!r} {p.stderr!r}")
    return int(m.group(1)), m.group(2)


def save_and_load(client, expected_hash, expected_tick=None):
    path = client.cwd / "world.life"
    if path.exists():
        path.unlink()
    client.click_save()
    wait_for(path.exists, timeout=4.0, message="world.life was not written")
    tick, digest = headless("--load", "world.life", "--steps", "0", "--check", cwd=client.cwd)
    if digest != expected_hash:
        raise AssertionError(f"saved hash {digest} != expected {expected_hash}")
    if expected_tick is not None and tick != expected_tick:
        raise AssertionError(f"saved tick {tick} != expected {expected_tick}")
    return tick, digest


def main():
    if not shutil.which("Xvfb") or not shutil.which("xdotool"):
        raise SystemExit("Xvfb and xdotool are required")
    xvfb = Xvfb()
    try:
        with tempfile.TemporaryDirectory(prefix="life-x11-a-") as tmp:
            tmp = pathlib.Path(tmp)
            scenario2_2 = headless("--scenario", "reaccion", "--steps", "2", "--check", cwd=tmp)
            scenario2_0 = headless("--scenario", "reaccion", "--steps", "0", "--check", cwd=tmp)
            client = Client(xvfb, tmp, {}, ["--scenario", "reaccion"])
            try:
                client.click_paso()
                time.sleep(0.25)
                client.click_paso()
                time.sleep(0.35)
                save_and_load(client, scenario2_2[1], expected_tick=2)
                # Continuar avanza y el botón (mismo rectángulo) pausa. Se
                # comprueba guardando mientras corre para no depender de sleeps
                # fijos en runners lentos; si el primer clic se pierde, se reintenta.
                client.click_play()
                path = client.cwd / "world.life"
                ran_tick = None
                for attempt in range(20):
                    time.sleep(0.25)
                    if path.exists():
                        path.unlink()
                    client.click_save()
                    wait_for(path.exists, timeout=4.0, message="world.life not written while running")
                    tick, _ = headless("--load", "world.life", "--steps", "0", "--check",
                                       cwd=client.cwd)
                    if tick > 2:
                        ran_tick = tick
                        break
                    if attempt == 4:
                        client.click_play()  # reintentar si el primer clic no llegó
                if ran_tick is None:
                    raise AssertionError(
                        f"Continuar did not advance simulation (tick={tick}, "
                        f"geometry={client.width}x{client.height}, scale={client.scale})")
                client.click_play()  # pausar
                time.sleep(0.3)
            finally:
                client.close()

        with tempfile.TemporaryDirectory(prefix="life-x11-load-") as tmp:
            tmp = pathlib.Path(tmp)
            initial = headless("--scenario", "reaccion", "--steps", "2", "--save", "world.life",
                               "--check", cwd=tmp)
            client = Client(xvfb, tmp, {}, ["--load", "world.life"])
            try:
                time.sleep(0.4)
                client.click_play()  # --load arranca en marcha; el clic pausa
                time.sleep(0.35)
                client.click_save()
                wait_for((tmp / "world.life").exists, timeout=4.0, message="loaded save missing")
                ran_tick, _ = headless("--load", "world.life", "--steps", "0", "--check", cwd=tmp)
                if ran_tick <= 2:
                    raise AssertionError(f"loaded world did not run before save (tick={ran_tick})")
                # Reiniciar debe volver al estado cargado al inicio, aunque el archivo se haya sobrescrito.
                client.click_restart()
                time.sleep(0.45)
                save_and_load(client, initial[1], expected_tick=2)
            finally:
                client.close()

        with tempfile.TemporaryDirectory(prefix="life-x11-b-") as tmp:
            tmp = pathlib.Path(tmp)
            scenario1_0 = headless("--scenario", "primeros-pasos", "--steps", "0", "--check", cwd=tmp)
            scenario1_1 = headless("--scenario", "primeros-pasos", "--steps", "1", "--check", cwd=tmp)
            scenario1_2 = headless("--scenario", "primeros-pasos", "--steps", "2", "--check", cwd=tmp)
            client = Client(xvfb, tmp, {}, [])
            try:
                client.click_picker_card1()
                time.sleep(0.55)
                client.click_paso()
                time.sleep(0.35)
                save_and_load(client, scenario1_1[1], expected_tick=1)
                # Redimensionar al mínimo soportado (820x560) y repetir clic + guardado.
                client.resize(820, 560)
                client.click_paso()
                time.sleep(0.35)
                save_and_load(client, scenario1_2[1], expected_tick=2)
                # Reiniciar reconstruye exactamente el estado inicial del escenario.
                client.click_restart()
                time.sleep(0.45)
                save_and_load(client, scenario1_0[1], expected_tick=0)
            finally:
                client.close()

        with tempfile.TemporaryDirectory(prefix="life-x11-lab-") as tmp:
            tmp = pathlib.Path(tmp)
            ref = headless("--width", "64", "--height", "64", "--density", "450",
                           "--heat", "12", "--seed", "20260000", "--extended",
                           "--steps", "0", "--check", cwd=tmp)
            client = Client(xvfb, tmp, {}, [])
            try:
                time.sleep(0.35)
                # Right: pestaña experimental; Tab x5: química; Enter: alternar;
                # Tab x3: Crear universo; Enter: crear.
                for k in ["Right", "Tab", "Tab", "Tab", "Tab", "Tab", "Return",
                          "Tab", "Tab", "Tab", "Return"]:
                    client.xdo("key", "--window", client.wid, k)
                    time.sleep(0.06)
                time.sleep(0.6)
                client.xdo("key", "--window", client.wid, "5")  # vista Carga
                time.sleep(0.25)
                save_and_load(client, ref[1], expected_tick=0)
            finally:
                client.close()
    finally:
        xvfb.close()
    print("X11 UI integration passed")


if __name__ == "__main__":
    main()
