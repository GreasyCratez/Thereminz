"""The six knob pages, rendered in Blender 5.x (Cycles).

    python tools/panel_paint.py
    blender -b -P tools/render_plates.py -- [--draft] [PAGE ...]      writes tools/chassis/plate_<page>.png and pointer.json
"""
import json
import math
import sys
from pathlib import Path

import bpy

sys.path.insert(0, str(Path(__file__).resolve().parent))
import panel_geom as G  # noqa: E402
from blend_kit import *  # noqa: E402,F403

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
DRAFT = "--draft" in argv
PICK = [a for a in argv if not a.startswith("-")] or G.PAGES
Z = G.PANEL_Z
T = math.radians(G.TILT)
CT, ST = math.cos(T), math.sin(T)


def wx(px):
    return (px - G.W / 2.0) / G.PPU


def wy(py, z):
    return ((G.H / 2.0 - py) / G.PPU - z * ST) / CT


def slab(name, x0, y0, x1, y1, top, depth, mat, bevel=0.03, segments=4):
    ya, yb = wy(y1, top), wy(y0, top)
    return box(name, ((wx(x0) + wx(x1)) / 2, (ya + yb) / 2, top - depth / 2), (wx(x1) - wx(x0), yb - ya, depth), mat, bevel, segments)


def page(name, lit=False):
    scene = setup(DRAFT)
    black = material("Knob black", (0.012, 0.012, 0.013), 0.0, 0.38, 0.2)
    nickel = material("Turned nickel", (0.74, 0.73, 0.70), 1.0, 0.24, aniso=0.75)
    rim = material("Rim", (0.42, 0.41, 0.39), 1.0, 0.30)
    glass = material("Glass", (0.004, 0.004, 0.005), 0.0, 0.45, 0.0, 0.08)
    slot = material("Slot", (0.002, 0.002, 0.003), 0.0, 0.8)
    steel = material("Screw", (0.60, 0.59, 0.57), 1.0, 0.34)
    slab("Chassis", -120, -120, G.W + 120, G.H + 160, 0.10, 0.4, slot, 0)
    m = material("Plate", srgb((30, 30, 32)), 0.0, 0.55, 0.0, 0.18)
    w, h = G.W / G.PPU, G.H / G.PPU / CT
    printed(m, "print_%s.png" % name.lower(), (0, 1 / w, -wx(0) / w), (1, 1 / h, -wy(G.H, Z) / h), w, h)
    slab("Plate", G.CHEEK - 2, -60, G.W - G.CHEEK + 2, G.H + 90, Z, 0.30, m, 0.02, 3)
    cheek = wood("Cheeks", "Y")
    slab("Cheek L", -80, -90, G.CHEEK, G.H + 140, Z + 0.34, 0.9, cheek, 0.06, 8)
    slab("Cheek R", G.W - G.CHEEK, -90, G.W + 80, G.H + 140, Z + 0.34, 0.9, cheek, 0.06, 8)
    for _, cell in G.cells(name):
        x, y = G.parts(cell)["knob"]
        knob((wx(x), wy(y, Z), Z), G.KNOB[0], G.KNOB[1], (black, nickel))
    for x0, y0, x1, y1 in G.glasses(name):
        slab("Glass", x0, y0, x1, y1, Z + 0.010, 0.02, glass, 0)
        t = 2.6
        for a in ((x0 - t, y0 - t, x1 + t, y0), (x0 - t, y1, x1 + t, y1 + t), (x0 - t, y0 - t, x0, y1 + t), (x1, y0 - t, x1 + t, y1 + t)):
            slab("Rim", *a, Z + 0.035, 0.05, rim, 0.008, 2)
    if name == "FIELD":
        cap = material("Key", (0.020, 0.020, 0.022), 0.0, 0.42, 0.15)
        for pid, _, (x0, y0, x1, y1) in G.FIELD_KEYS:
            c = srgb((255, 50, 36) if pid == "rec" else (236, 233, 224))
            slab("Key well", x0, y0, x1, y1, Z + 0.004, 0.02, slot, 0)
            top = Z + (0.09 if lit else 0.15)
            slab("Key", x0 + 3, y0 + 3, x1 - 3, y1 - 3, top, 0.14, cap, 0.035, 5)
            m, cy = (x0 + x1) / 2.0, (y0 + y1) / 2.0
            slab("Lens", m - 22, cy - 6, m + 22, cy + 6, top + 0.015, 0.05, material("Lens", c if lit else tuple(v * 0.05 for v in c), 0.0, 0.3, 0.3, emit=3.2 if lit else 0.0), 0.02, 4)
    for x in (52, G.W - 52):
        lathe("Screw", (wx(x), wy(G.HEADER_Y, Z), Z), [(0, .075, 0), (0.02, .075, 0), (0.035, .06, 0), (0.04, .038, 0), (0.04, 0.01, 0)], steel, seg=48)
        box("Screw slot", (wx(x), wy(G.HEADER_Y, Z), Z + 0.04), (0.11, 0.017, 0.02), slot, 0)
    area("Key", (-8, 6, 15), 760, (1.0, 0.97, 0.92), 9, 6)
    area("Front", (2, -12, 9), 330, (1.0, 0.98, 0.96), 14, 4)
    area("Right edge", (12, 2, 7), 200, (0.94, 0.96, 1.0), 4, 8)
    area("Back strip", (0, 10, 7), 200, (1.0, 0.95, 0.88), 13, 1.2)
    area("Sky", (0, 4.6, 16), 420, (1.0, 0.98, 0.95), 26, 5)              # what every cap mirrors, so they shine alike
    camera(scene, (0, -ST * 40, CT * 40), (T, 0, 0))
    r = G.KNOB[0] * G.CAP * G.PPU
    (OUT / "pointer.json").write_text(json.dumps(dict(dy=round(-G.KNOB[1] * 1.03 * ST * G.PPU, 2), rx=round(r, 2), ry=round(r * CT, 2))) + "\n")
    scene.render.filepath = str(OUT / (("draft_" if DRAFT else "") + "plate_%s%s.png" % (name.lower(), "_lit" if lit else "")))
    bpy.ops.render.render(write_still=True)


for p in PICK:
    page(p)
    if p == "FIELD" and not DRAFT:
        page(p, True)
