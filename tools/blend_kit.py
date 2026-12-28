"""blend_kit.py - what both Blender scenes share: render settings, materials (cabinet wood, black enamel, nickel, glass) and solids.
Imported by render_play.py and render_plates.py inside Blender 5.x."""
import math
from pathlib import Path

import bmesh
import bpy
from mathutils import Vector

import panel_geom as G

OUT = Path(__file__).resolve().parent / "chassis"


def srgb(c):
    return tuple(((v / 255.0) / 12.92) if v / 255.0 <= 0.04045 else (((v / 255.0) + 0.055) / 1.055) ** 2.4 for v in c)


def setup(draft, world=(0.17, 0.17, 0.19), strength=0.55, exposure=0.42, samples=192):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 48 if draft else samples // 2
    scene.cycles.use_denoising = True
    prefs = bpy.context.preferences.addons["cycles"].preferences
    for backend in ("OPTIX", "CUDA", "HIP", "METAL"):
        try:
            prefs.compute_device_type = backend
            prefs.refresh_devices()
            if any(dev.type == backend for dev in prefs.devices):
                for dev in prefs.devices:
                    dev.use = dev.type == backend
                scene.cycles.device = "GPU"
                break
        except (TypeError, RuntimeError):
            continue
    scene.render.resolution_x, scene.render.resolution_y = G.W, G.H
    scene.render.resolution_percentage = 100 if draft else 200      # art.plate() halves it: the fine grain stays sharp
    scene.render.image_settings.color_mode = "RGB"
    scene.world = bpy.data.worlds.new("Room")
    scene.world.use_nodes = True
    bg = scene.world.node_tree.nodes["Background"]
    bg.inputs[0].default_value = (*world, 1)
    bg.inputs[1].default_value = strength
    scene.view_settings.view_transform = "Standard"
    scene.view_settings.look = "None"
    scene.view_settings.exposure = exposure
    return scene


def material(name, color, metal=0.0, rough=0.4, coat=0.0, spec=None, emit=0.0, aniso=0.0):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    p = m.node_tree.nodes["Principled BSDF"]
    p.inputs["Base Color"].default_value = (*color, 1)
    p.inputs["Metallic"].default_value = metal
    p.inputs["Roughness"].default_value = rough
    if coat:
        p.inputs["Coat Weight"].default_value = coat
        p.inputs["Coat Roughness"].default_value = 0.12
    if spec is not None:
        p.inputs["Specular IOR Level"].default_value = spec
    if emit:
        p.inputs["Emission Color"].default_value = (*color, 1)
        p.inputs["Emission Strength"].default_value = emit
    if aniso:
        p.inputs["Anisotropic"].default_value = aniso
        t = m.node_tree.nodes.new("ShaderNodeTangent")
        t.direction_type, t.axis = "RADIAL", "Z"
        m.node_tree.links.new(t.outputs["Tangent"], p.inputs["Tangent"])
    return m


def wood(name="Cabinet wood", along="X", tint=1.0, rough=0.38, spec=0.32, pith=(1.25, -2.32)):
    """The red-brown cabinet wood, cut from a round trunk: yearly rings about an axis that leans through the board, so the faces show
    cathedral arches between straight grain. Then fine fibres, short dark pores and a satin finish. pith: where the trunk's axis lies (across, up)."""
    m = material(name, (0.2, 0.07, 0.03), 0.0, rough, 0.0, spec)
    nt = m.node_tree
    N, L = nt.nodes.new, nt.links.new
    bsdf = nt.nodes["Principled BSDF"]
    geo = N("ShaderNodeTexCoord")
    turn = N("ShaderNodeMapping")                                   # the grain runs along X from here on
    turn.inputs["Rotation"].default_value = {"X": (0, 0, 0), "Y": (0, 0, -math.pi / 2), "Z": (0, math.pi / 2, 0)}[along]
    L(geo.outputs["Object"], turn.inputs["Vector"])

    def stretched(x, yz, detail, rough_):
        mp, t = N("ShaderNodeMapping"), N("ShaderNodeTexNoise")
        mp.inputs["Scale"].default_value = (x, yz, yz)
        t.inputs["Scale"].default_value, t.inputs["Detail"].default_value, t.inputs["Roughness"].default_value = 1.0, detail, rough_
        L(turn.outputs["Vector"], mp.inputs["Vector"])
        L(mp.outputs["Vector"], t.inputs["Vector"])
        return t.outputs["Fac"]

    def ranged(v, a, b, c, d):
        r = N("ShaderNodeMapRange")
        for k, q in zip(("From Min", "From Max", "To Min", "To Max"), (a, b, c, d)):
            r.inputs[k].default_value = q
        L(v, r.inputs["Value"])
        return r.outputs["Result"]

    def times(a, b):
        q = N("ShaderNodeMath")
        q.operation = "MULTIPLY"
        L(a, q.inputs[0])
        L(b, q.inputs[1])
        return q.outputs["Value"]

    lean = N("ShaderNodeMapping")                                   # squeezed along the grain, then tilted: the arches
    lean.inputs["Scale"].default_value = (0.15, 1.0, 1.0)
    lean.inputs["Rotation"].default_value = (0, 0, math.radians(27))
    lean.inputs["Location"].default_value = (0, -pith[0], -pith[1]) if along == "X" else (0, -1.3, 0.10)
    rings = N("ShaderNodeTexWave")
    rings.wave_type, rings.rings_direction, rings.wave_profile = "RINGS", "X", "SAW"
    for k, v in (("Scale", 6.2), ("Distortion", 4.0), ("Detail", 2.5), ("Detail Scale", 0.35), ("Detail Roughness", 0.45)):
        rings.inputs[k].default_value = v
    L(turn.outputs["Vector"], lean.inputs["Vector"])
    L(lean.outputs["Vector"], rings.inputs["Vector"])
    ramp = N("ShaderNodeValToRGB")
    e = ramp.color_ramp.elements
    pale, mid, dark = (158, 82, 54), (138, 66, 43), (104, 47, 31)
    e[0].position, e[0].color = 0.0, (*srgb([v * tint for v in pale]), 1)
    e[1].position, e[1].color = 1.0, (*srgb([v * tint for v in pale]), 1)
    for at, c in ((0.55, mid), (0.90, dark), (0.96, dark)):
        ramp.color_ramp.elements.new(at).color = (*srgb([v * tint for v in c]), 1)
    L(rings.outputs["Fac"], ramp.inputs["Fac"])
    broad = ranged(stretched(0.25, 1.7, 3.0, 0.5), 0.3, 0.7, 0.86, 1.12)
    fibre = stretched(0.9, 34.0, 4.0, 0.7)
    pores = ranged(stretched(3.2, 48.0, 1.0, 0.5), 0.30, 0.36, 0.45, 1.0)
    shade = times(times(broad, ranged(fibre, 0.3, 0.7, 0.70, 1.20)), pores)
    mul = N("ShaderNodeMix")
    mul.data_type, mul.blend_type = "RGBA", "MULTIPLY"
    mul.inputs["Factor"].default_value = 1.0
    L(ramp.outputs["Color"], mul.inputs["A"])
    L(shade, mul.inputs["B"])
    L(mul.outputs["Result"], bsdf.inputs["Base Color"])
    bump = N("ShaderNodeBump")
    bump.inputs["Strength"].default_value, bump.inputs["Distance"].default_value = 0.20, 0.006
    L(times(fibre, pores), bump.inputs["Height"])
    L(bump.outputs["Normal"], bsdf.inputs["Normal"])
    return m


def finish(o, name, mat, bevel=0.0, segments=4):
    o.name = name
    o.data.materials.append(mat)
    if bevel:
        mod = o.modifiers.new("Rolled edge", "BEVEL")
        mod.width, mod.segments = bevel, segments
        normal = o.modifiers.new("Machined normals", "WEIGHTED_NORMAL")
        normal.keep_sharp = True
    return o


def box(name, loc, dims, mat, bevel=0.03, segments=4):
    bpy.ops.mesh.primitive_cube_add(size=1, location=loc)
    o = bpy.context.object
    o.dimensions = dims
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    return finish(o, name, mat, bevel, segments)


def lathe(name, at, profile, mat, flutes=0, depth=0.0, seg=160, turn=None):
    """profile: (height, radius, how deep the flutes are there). turn: rotation (euler) of the axis, Z up by default"""
    bm = bmesh.new()
    loops = []
    for zf, rf, kw in profile:
        loop = []
        for i in range(seg):
            a = i * math.tau / seg
            g = (0.5 - 0.5 * math.cos(flutes * a)) ** 1.6 if flutes else 0.0
            r = rf * (1.0 - depth * kw * g)
            loop.append(bm.verts.new((r * math.cos(a), r * math.sin(a), zf)))
        loops.append(loop)
    for la, lb in zip(loops, loops[1:]):
        for i in range(seg):
            j = (i + 1) % seg
            bm.faces.new((la[i], la[j], lb[j], lb[i]))
    bm.faces.new(loops[-1])
    bm.faces.new(list(reversed(loops[0])))
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    for f in me.polygons:
        f.use_smooth = len(f.vertices) == 4
    o = bpy.data.objects.new(name, me)
    o.location = at
    if turn:
        o.rotation_euler = turn
    bpy.context.scene.collection.objects.link(o)
    me.materials.append(mat)
    return o


def knob(at, r, h, mats, turn=None):
    """black fluted skirt and grip, a turned nickel cap: the real instrument's knob. mats = (black, nickel)"""
    black, nickel = mats
    lathe("Knob skirt", at, [(0, 0.96 * r, 0), (0.03 * h, r, 0), (0.20 * h, 0.98 * r, 0), (0.30 * h, 0.90 * r, 0), (0.34 * h, 0.80 * r, 0)], black, turn=turn)
    lathe("Knob grip", at, [(0.30 * h, 0.80 * r, 0), (0.36 * h, 0.79 * r, 1), (0.88 * h, 0.735 * r, 1), (0.94 * h, 0.71 * r, 0), (0.965 * h, 0.66 * r, 0)], black, flutes=36, depth=0.05, seg=360, turn=turn)
    c = G.CAP * r
    lathe("Knob cap", at, [(0.95 * h, c, 0), (1.03 * h, c, 0), (1.06 * h, 0.95 * c, 0), (1.045 * h, 0.88 * c, 0), (1.03 * h, 0.5 * c, 0), (1.025 * h, 0.02 * c, 0)], nickel, turn=turn)


def area(name, loc, power, color, size, height, aim=(0, 0, 0.3), glossy=True):
    bpy.ops.object.light_add(type="AREA", location=loc)
    o = bpy.context.object
    o.name = name
    o.rotation_euler = (Vector(aim) - o.location).to_track_quat("-Z", "Y").to_euler()
    o.data.energy, o.data.color = power, color
    o.data.shape = "RECTANGLE"
    o.data.size, o.data.size_y = size, height
    o.visible_glossy = glossy
    return o


def camera(scene, loc, rot):
    bpy.ops.object.camera_add(location=loc, rotation=rot)
    cam = bpy.context.object
    cam.data.type = "ORTHO"
    cam.data.ortho_scale = G.W / G.PPU
    cam.data.clip_end = 500
    scene.camera = cam


def printed(m, picture, x_of, y_of, w, h):
    """lays a picture on by position: x_of and y_of are (axis index, scale, offset) from world units to 0..1"""
    nt = m.node_tree
    geo = nt.nodes.new("ShaderNodeNewGeometry")
    sep = nt.nodes.new("ShaderNodeSeparateXYZ")
    com = nt.nodes.new("ShaderNodeCombineXYZ")
    nt.links.new(geo.outputs["Position"], sep.inputs["Vector"])
    for k, (axis, s, o) in enumerate((x_of, y_of)):
        q = nt.nodes.new("ShaderNodeMath")
        q.operation = "MULTIPLY_ADD"
        q.inputs[1].default_value, q.inputs[2].default_value = s, o
        nt.links.new(sep.outputs[axis], q.inputs[0])
        nt.links.new(q.outputs["Value"], com.inputs[k])
    tex = nt.nodes.new("ShaderNodeTexImage")
    tex.image = bpy.data.images.load(str(OUT / picture))
    tex.extension, tex.interpolation = "EXTEND", "Cubic"
    nt.links.new(com.outputs["Vector"], tex.inputs["Vector"])
    nt.links.new(tex.outputs["Color"], nt.nodes["Principled BSDF"].inputs["Base Color"])
    return m
