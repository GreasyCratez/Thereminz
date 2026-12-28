"""The instrument, rendered in Blender 5.x (Cycles): cabinet, loop and rod in front of a dark wall, and the read-out tower beside it.

    python tools/panel_paint.py
    blender -b -P tools/render_play.py -- [--draft]        writes tools/chassis/plate_play.png and plate_play_lit.png (keys lit)
"""
import json
import math
import sys
from pathlib import Path

import bpy
from mathutils import Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
import panel_geom as G  # noqa: E402
from blend_kit import *  # noqa: E402,F403

DRAFT = "--draft" in sys.argv
E = math.radians(G.ELEV)
SE, CE = math.sin(E), math.cos(E)


def wx(px):
    return (px - G.W / 2.0) / G.PPU


def wz(py, y=0.0):
    """height of the point that is seen at py, on the upright plane y"""
    return ((G.H / 2.0 - py) / G.PPU - y * SE) / CE


def wy(py, z):
    """depth of the point seen at py, at height z"""
    return ((G.H / 2.0 - py) / G.PPU - z * CE) / SE


def upright(name, q, y, thick, mat, bevel=0.02, segments=3):
    """a slab whose front face is the screen rectangle q on the plane y"""
    x0, y0, x1, y1 = q
    za, zb = wz(y0, y), wz(y1, y)
    return box(name, (wx((x0 + x1) / 2.0), y + thick / 2.0, (za + zb) / 2.0), ((x1 - x0) / G.PPU, thick, za - zb), mat, bevel, segments)


def tube(name, pts, r, mat):
    cu = bpy.data.curves.new(name, "CURVE")
    cu.dimensions, cu.bevel_depth, cu.bevel_resolution, cu.resolution_u = "3D", r, 10, 24
    sp = cu.splines.new("NURBS")
    sp.points.add(len(pts) - 1)
    for p, q in zip(sp.points, pts):
        p.co = (*q, 1)
    sp.use_endpoint_u, sp.order_u = True, 4
    cu.use_fill_caps = True
    o = bpy.data.objects.new(name, cu)
    bpy.context.scene.collection.objects.link(o)
    cu.materials.append(mat)
    return o


def build(lit):
    scene = setup(DRAFT, (0.20, 0.19, 0.20), 0.55, 0.75, 256)
    nw = scene.world.node_tree                              # what the metal mirrors is a dark room
    lp = nw.nodes.new("ShaderNodeLightPath")
    dim = nw.nodes.new("ShaderNodeMapRange")
    dim.inputs["To Min"].default_value, dim.inputs["To Max"].default_value = 0.55, 0.05
    nw.links.new(lp.outputs["Is Glossy Ray"], dim.inputs["Value"])
    nw.links.new(dim.outputs["Result"], nw.nodes["Background"].inputs[1])
    red = wood()
    red_y = wood("Tower wood", "Z")
    black = material("Knob black", (0.012, 0.012, 0.013), 0.0, 0.38, 0.2)
    nickel = material("Turned nickel", (0.74, 0.73, 0.70), 1.0, 0.24, aniso=0.75)
    chrome = material("Nickel plate", (0.80, 0.79, 0.77), 1.0, 0.07)
    steel = material("Screw", (0.30, 0.29, 0.28), 1.0, 0.35)
    slot = material("Slot", (0.002, 0.002, 0.003), 0.0, 0.8)
    glass = material("Glass", (0.004, 0.004, 0.005), 0.0, 0.45, 0.0, 0.08)
    rim = material("Rim", (0.42, 0.41, 0.39), 1.0, 0.30)
    dark = material("Stand", (0.012, 0.012, 0.013), 0.0, 0.45)

    # ---- the wall: dark plaster, one soft pool of light
    wall = material("Plaster", srgb((74, 63, 62)), 0.0, 0.88, 0.0, 0.15)
    nt = wall.node_tree
    n1 = nt.nodes.new("ShaderNodeTexNoise")
    n1.inputs["Scale"].default_value, n1.inputs["Detail"].default_value = 7.0, 7.0
    b = nt.nodes.new("ShaderNodeBump")
    b.inputs["Strength"].default_value, b.inputs["Distance"].default_value = 0.35, 0.04
    nt.links.new(n1.outputs["Fac"], b.inputs["Height"])
    nt.links.new(b.outputs["Normal"], nt.nodes["Principled BSDF"].inputs["Normal"])
    box("Wall", (0, 2.6, 0), (40, 0.2, 40), wall, 0).visible_glossy = False      # or the loop mirrors the wall and vanishes in front of it

    # ---- the cabinet: front, sloping lid, ends
    fx0, fy0, fx1, fy1 = G.FACE
    top, bottom = wz(fy0), wz(fy1)
    back = wy(G.LID_Y, top + 0.10)
    x0, x1, i = wx(fx0), wx(fx1), G.LID_IN / G.PPU
    v = [(x0, 0, bottom), (x1, 0, bottom), (x1, 0, top), (x0, 0, top), (x0 + i, back, bottom), (x1 - i, back, bottom), (x1 - i, back, top + 0.10), (x0 + i, back, top + 0.10)]
    me = bpy.data.meshes.new("Cabinet")
    me.from_pydata(v, [], [(0, 1, 2, 3), (3, 2, 6, 7), (1, 5, 6, 2), (4, 0, 3, 7), (5, 4, 7, 6), (4, 5, 1, 0)])
    o = bpy.data.objects.new("Cabinet", me)
    scene.collection.objects.link(o)
    finish(o, "Cabinet", red, 0.055, 2)
    me.materials.append(wood("Cabinet edge", tint=1.38, spec=0.5))          # the bevel catches the light
    o.modifiers["Rolled edge"].material = 1
    for px in (258, 966):                                   # one screw at each end of the front, two feet
        lathe("Screw", (wx(px), 0, wz(588)), [(0, 0.055, 0), (0.012, 0.055, 0), (0.02, 0.04, 0), (0.02, 0.005, 0)], steel, seg=48, turn=(math.pi / 2, 0, 0))
        box("Foot", (wx(px + (14 if px < 600 else -14)), 0.5, bottom - 0.06), (0.36, 0.5, 0.14), dark, 0.03)
    lathe("Stand", (wx(600), 0.9, bottom - 6), [(0, 0.12, 0), (6.0, 0.12, 0)], dark, seg=48)
    lathe("Flange", (wx(600), 0.9, bottom - 0.20), [(0, 0.17, 0), (0.12, 0.17, 0), (0.14, 0.30, 0), (0.20, 0.30, 0)], dark, seg=64)

    # ---- the plate and what is on it
    a0, b0, a1, b1 = G.PLATE
    front = material("Plate", srgb((30, 30, 32)), 0.0, 0.55, 0.0, 0.20)
    w, h = (a1 - a0) / G.PPU, (b1 - b0) / G.PPU / CE
    F = -0.035
    printed(front, "print_front.png", (0, 1 / w, -wx(a0) / w), (2, 1 / h, -wz(b1, F) / h), w, h)
    upright("Plate", G.PLATE, F, 0.06, front, 0.012, 2)
    turn = (math.pi / 2, 0, 0)
    H = 0.30
    for _, _, px in G.PLAY_KNOBS:
        knob((wx(px), F, wz(G.PLAY_KNOB_Y, F)), G.PLAY_R, H, (black, nickel), turn)
    cap = material("Key", (0.020, 0.020, 0.022), 0.0, 0.42, 0.15)
    for pid, _, q in G.PLAY_KEYS:
        kx0, ky0, kx1, ky1 = q
        upright("Key well", (kx0, ky0, kx1, ky1), F - 0.004, 0.02, slot, 0)
        upright("Key", (kx0 + 3, ky0 + 3, kx1 - 3, ky1 - 3), F - (0.07 if lit else 0.12), 0.12, cap, 0.035, 5)
        c = (255, 176, 74) if pid == "hold" else (255, 50, 36)
        lens = material("Lens", srgb(c) if lit else tuple(v * 0.05 for v in srgb(c)), 0.0, 0.3, 0.3, emit=3.2 if lit else 0.0)
        m = (kx0 + kx1) / 2.0
        upright("Lens", (m - 14, ky0 + 22, m + 14, ky0 + 32), F - (0.085 if lit else 0.135), 0.05, lens, 0.02, 4)
    px, py = G.PILOT
    lathe("Pilot ring", (wx(px), F, wz(py, F)), [(0, 0.105, 0), (0.05, 0.105, 0), (0.07, 0.085, 0), (0.05, 0.07, 0)], chrome, seg=64, turn=turn)
    lathe("Pilot", (wx(px), F, wz(py, F)), [(0.03, 0.072, 0), (0.07, 0.066, 0), (0.10, 0.045, 0), (0.112, 0.01, 0)], material("Jewel", (0.10, 0.006, 0.004), 0.0, 0.12, 0.6), seg=64, turn=turn)

    # ---- the rod
    rx, r0, r1 = G.ROD
    zr = top + 0.07
    yr = wy(r1, zr)
    foot, tip = zr, wz(r0, yr)
    lathe("Rod", (wx(rx), yr, foot), [(0, 0.064, 0), (tip - foot - 0.05, 0.064, 0), (tip - foot - 0.02, 0.055, 0), (tip - foot, 0.02, 0)], chrome, seg=64)
    lathe("Rod nut", (wx(rx), yr, foot - 0.03), [(0, 0.12, 0), (0.05, 0.12, 0), (0.05, 0.095, 0), (0.20, 0.095, 0), (0.22, 0.07, 0), (0.30, 0.066, 0)], chrome, seg=6)

    # ---- the loop: leaves the left end twice, and lies flat in the air
    z0 = wz(512)
    P = lambda sx, sy: (wx(sx), wy(sy, z0), z0)            # noqa: E731
    far, front_y = 482, 540
    pts = [P(236, far), P(206, far), P(170, far), P(134, far), P(100, far), P(68, 484), P(42, 491), P(25, 503), P(20, 518), P(27, 533), P(46, 546), P(72, 553), P(100, 554),
           P(130, 550), P(158, 544), P(184, front_y), P(210, front_y), P(236, front_y)]
    tube("Loop", pts, 0.068, chrome)
    for sy in (far, front_y):
        c = P(234, sy)
        lathe("Loop nut", c, [(0, 0.115, 0), (0.10, 0.115, 0), (0.10, 0.09, 0), (0.17, 0.09, 0)], chrome, seg=6, turn=(0, -math.pi / 2, 0))

    # ---- the tower
    Y = -0.10
    t0, u0, t1, u1 = G.TOWER
    m = 9
    for q in ((t0, u0, t0 + m, u1), (t1 - m, u0, t1, u1), (t0, u0, t1, u0 + m), (t0, u1 - m, t1, u1)):
        upright("Tower wood", q, Y - 0.10, 0.5, red_y if q[3] - q[1] > 100 else red, 0.03, 4)
    pl = material("Tower plate", srgb((30, 30, 32)), 0.0, 0.55, 0.0, 0.20)
    w, h = (t1 - t0) / G.PPU, (u1 - u0) / G.PPU / CE
    printed(pl, "print_tower.png", (0, 1 / w, -wx(t0) / w), (2, 1 / h, -wz(u1, Y) / h), w, h)
    upright("Tower plate", (t0 + 2, u0 + 2, t1 - 2, u1 - 2), Y, 0.3, pl, 0)
    for _, _, col in G.tower():
        for _, cell in col:
            p = G.tower_parts(cell)
            for q in (p["window"], p["gauge"]):
                a, b_, c, d = q
                upright("Glass", q, Y - 0.006, 0.02, glass, 0)
                t = 2.5
                for e in ((a - t, b_ - t, c + t, b_), (a - t, d, c + t, d + t), (a - t, b_ - t, a, d + t), (c, b_ - t, c + t, d + t)):
                    upright("Rim", e, Y - 0.03, 0.05, rim, 0.008, 2)

    # ---- light
    area("Key", (-7, -10, 9), 700, (1.0, 0.95, 0.88), 3.5, 3.5, (0.5, 0, -1.0))
    area("Front", (0, -14, 1.0), 470, (1.0, 0.97, 0.94), 22, 3, (0.5, 0, -1.5))
    area("Pool", (-1.0, -0.2, 6.2), 330, (1.0, 0.82, 0.66), 2, 1, (-1.0, 2.6, 0.8), False)
    area("Strip left", (-10, -1.0, 1), 150, (0.92, 0.95, 1.0), 2.5, 9, (-4, 0.5, -1))
    area("Edge", (0, -2.9, 10), 150, (1.0, 0.95, 0.88), 11, 1.0, (0, 0, -1.6))              # the shine along the top front edge
    area("Low card", (0, -14, -5.0), 260, (1.0, 0.98, 0.95), 20, 4, (0, 0, -1.8))        # what the knob caps mirror
    area("Loop card", (-15, -7.0, 1.5), 420, (0.95, 0.97, 1.0), 5, 10, (-6, 0, -2))
    area("Strip right", (10, -3.0, 3), 150, (1.0, 0.92, 0.82), 0.9, 9, (2, 0.5, 0))
    area("Over", (0, 0.4, 10), 150, (1.0, 0.92, 0.85), 10, 1.5, (0, 0.8, -1.5))
    camera(scene, (0, -CE * 40, SE * 40), (math.pi / 2 - E, 0, 0))
    k = G.PLAY_R * G.CAP * G.PPU
    (OUT / "pointer_play.json").write_text(json.dumps(dict(dy=round(H * 1.03 * SE * G.PPU, 2), rx=round(k, 2), ry=round(k * CE, 2), skirt=round(G.PLAY_R * G.PPU, 2), flat=CE)) + "\n")
    name = "plate_play_lit.png" if lit else "plate_play.png"
    scene.render.filepath = str(OUT / (("draft_" if DRAFT else "") + name))
    bpy.ops.render.render(write_still=True)


build(False)
if not DRAFT:
    build(True)
