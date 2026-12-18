#!/usr/bin/env python3
"""Static accessibility regression checks for the SDL interface palette and keyboard focus."""
import pathlib
import re
import sys

UI = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else "src/graphics/ui.c")
source = UI.read_text()
colors = {}
for name, r, g, b in re.findall(
        r"static const SDL_Color (COL_\w+)\s*=\s*\{(\d+),\s*(\d+),\s*(\d+),\s*\d+\};", source):
    colors[name] = (int(r), int(g), int(b))
for name, r, g, b in re.findall(
        r"case (LIFE_\w+): return rgba\((\d+),\s*(\d+),\s*(\d+),\s*255\);", source):
    colors[name] = (int(r), int(g), int(b))


def luminance(rgb):
    def channel(value):
        v = value / 255.0
        return v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4
    r, g, b = rgb
    return 0.2126 * channel(r) + 0.7152 * channel(g) + 0.0722 * channel(b)


def contrast(a, b):
    la, lb = luminance(a), luminance(b)
    hi, lo = max(la, lb), min(la, lb)
    return (hi + 0.05) / (lo + 0.05)


required = [
    ("COL_TEXT", "COL_BG", 7.0), ("COL_TEXT", "COL_PANEL", 7.0),
    ("COL_MUTED", "COL_BG", 4.5), ("COL_MUTED", "COL_PANEL", 4.5),
    ("COL_MUTED", "COL_PANEL2", 4.5),
    ("COL_DIM", "COL_BG", 4.5), ("COL_DIM", "COL_PANEL", 4.5),
    ("COL_DIM", "COL_PANEL2", 4.5), ("COL_DIM", "COL_CANVAS", 4.5),
    ("COL_ACCENT", "COL_PANEL", 4.5), ("COL_ACCENT", "COL_PANEL2", 4.5),
    ("COL_WARN", "COL_PANEL", 4.5), ("COL_OK", "COL_PANEL", 4.5),
    ("COL_DARKTEXT", "COL_ACCENT", 4.5),
    ("COL_DARKTEXT", "LIFE_A", 4.5), ("COL_DARKTEXT", "LIFE_B", 4.5),
    ("COL_DARKTEXT", "LIFE_C", 4.5), ("COL_DARKTEXT", "LIFE_D", 4.5),
]
missing = [f"{fg}/{bg}" for fg, bg, _ in required if fg not in colors or bg not in colors]
if missing:
    raise SystemExit(f"missing colors: {missing}")
failures = []
for fg, bg, minimum in required:
    ratio = contrast(colors[fg], colors[bg])
    if ratio < minimum:
        failures.append(f"{fg} on {bg}: {ratio:.2f} < {minimum}")
if failures:
    raise SystemExit("contrast failures: " + "; ".join(failures))

# Keyboard focus must exist in the event loop and button/picker drawing.
for token in ("focus_cycle_buttons", "SDLK_TAB", "focus_keyboard", "focus_card",
              "focus_picker_buttons", "BTN_PICKER_GUIDED", "BTN_PICKER_LAB",
              "BTN_LAB_CREATE", "LIFE_VIEW_CHARGE", "draw_history_graph",
              "SDLK_5", "BTN_GRAPH_MODE", "graph_absolute", "group_ident_stable",
              "Identidad", "Química útil", "contador científico",
              "Reservorio externo", "Aristas de frontera", "energía externa",
              "compartimentos", "LIFE_EVENT_SUPPLY", "draw_tracker_panel",
              "LIFE_TRACK_SPLIT", "LIFE_TRACK_MERGE", "Historial observado",
              "BTN_TAB_TRACK", "draw_tracker_markers"):
    if token not in source:
        raise SystemExit(f"missing UI token: {token}")
if "outline_rect(app, ring, COL_TEXT" not in source:
    raise SystemExit("missing visible focus ring")
print("Accessibility contrast and focus checks passed")
