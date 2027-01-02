"""Makes the room of the welcome page, with Blender.

    python room.py out=room.png w=1920 spp=170 group=screen

"group" is the light to paint: screen, neon or soft. Each one is saved by itself,
so that the app can colour the light of the screen. "mask" shows which part of the
screen is not hidden by the person. See README.md in this folder.
"""
import bpy
import math
import random
import sys
import json
from mathutils import Euler, Vector, noise
from bpy_extras.object_utils import world_to_camera_view

args = dict(a.split("=") for a in sys.argv[1:])
group = args.get("group", "all")
W = int(args.get("w", 640))
SPP = int(args.get("spp", 40))
out = args["out"]
random.seed(5)
R = random.uniform
bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene


def on(g):
    return group in ("all", g)


def mat(name, col, rough=0.5, metal=0, emit=None, power=0, spec=0.5, sheen=0, bump=0, scale=60, trans=0):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    n = m.node_tree.nodes
    l = m.node_tree.links
    b = n["Principled BSDF"]
    b.inputs["Base Color"].default_value = (*col, 1)
    b.inputs["Roughness"].default_value = rough
    b.inputs["Metallic"].default_value = metal
    b.inputs["Specular IOR Level"].default_value = spec
    b.inputs["Sheen Weight"].default_value = sheen
    b.inputs["Transmission Weight"].default_value = trans
    if emit:
        b.inputs["Emission Color"].default_value = (*emit, 1)
        b.inputs["Emission Strength"].default_value = power
    if bump:
        t = n.new("ShaderNodeTexNoise")
        t.inputs["Scale"].default_value = scale
        t.inputs["Detail"].default_value = 6
        k = n.new("ShaderNodeBump")
        k.inputs["Strength"].default_value = bump
        k.inputs["Distance"].default_value = 0.01
        l.new(t.outputs["Fac"], k.inputs["Height"])
        l.new(k.outputs["Normal"], b.inputs["Normal"])
    return m


def obj(mesh_op, mt, loc=(0, 0, 0), rot=(0, 0, 0), scl=(1, 1, 1), bevel=0, smooth=False, **k):
    mesh_op(location=loc, rotation=rot, **k)
    o = bpy.context.object
    o.scale = scl
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    if bevel:
        m = o.modifiers.new("b", "BEVEL")
        m.width = bevel
        m.segments = 3
    if smooth or bevel:
        bpy.ops.object.shade_smooth()
    o.data.materials.append(mt)
    return o


M = bpy.ops.mesh
box = lambda mt, loc, size, **k: obj(M.primitive_cube_add, mt, loc, scl=size, size=1, **k)


def glow(col, p, g):
    return mat("glow", (0, 0, 0), 0.5, 0, col, p if on(g) else 0)


black = mat("black", (0.012, 0.012, 0.016), 0.35)
plastic = mat("plastic", (0.02, 0.02, 0.026), 0.45, bump=0.05, scale=900)
dark = mat("dark", (0.008, 0.008, 0.012), 0.6)
# desk: dark wood with a soft shine
desk = mat("desk", (0.035, 0.022, 0.02), 0.28, bump=0.12, scale=18)
n = desk.node_tree
t = n.nodes["Noise Texture"]
mp = n.nodes.new("ShaderNodeMapping")
tc = n.nodes.new("ShaderNodeTexCoord")
mp.inputs["Scale"].default_value = (1, 14, 1)
n.links.new(tc.outputs["Object"], mp.inputs["Vector"])
n.links.new(mp.outputs["Vector"], t.inputs["Vector"])
box(desk, (0, 0.42, 0.72), (2.6, 0.95, 0.045), bevel=0.008)
box(mat("wall", (0.03, 0.03, 0.045), 0.9, bump=0.1, scale=30), (0, 1.35, 0.35), (6, 0.1, 0.78))
box(dark, (0, 1.3, 0.76), (6, 0.16, 0.03))
for x in (-1.28, 0.55, 2.4):
    box(dark, (x, 1.36, 1.8), (0.05, 0.07, 2.2))
# monitor
mx, my, mz, ma = -0.20, 0.60, 1.155, math.radians(13)
rot = (math.radians(-3), 0, ma)
SW, SH = 0.72, 0.405


def local(x, y, z):
    v = Vector((x, y, z))
    v.rotate(Euler(rot))
    return v + Vector((mx, my, mz))


box(black, local(0, 0.022, 0), (SW + 0.022, 0.03, SH + 0.022), rot=rot, bevel=0.006)
box(plastic, local(0, 0.06, -0.02), (0.3, 0.06, 0.2), rot=rot, bevel=0.02)
box(plastic, (mx + 0.02, my + 0.07, 0.9), (0.05, 0.035, 0.34), rot=(0, 0, ma), bevel=0.008)
box(plastic, (mx + 0.02, my + 0.03, 0.749), (0.28, 0.2, 0.012), rot=(0, 0, ma), bevel=0.005)
glass = mat("glass", (0, 0, 0), 1, spec=0)
scr = box(glass, local(0, 0.0062, 0), (SW, 0.001, SH), rot=rot)
# the light of the screen: seen by the room, not by the camera
bpy.ops.object.light_add(
    type="AREA", location=local(0, -0.004, 0), rotation=(math.radians(90) + rot[0], 0, ma)
)
L = bpy.context.object
L.data.shape = "RECTANGLE"
L.data.size = SW
L.data.size_y = SH
L.data.energy = 34 if on("screen") else 0
L.data.color = (1, 1, 1)
L.visible_camera = False
L.data.spread = math.radians(150)
# light strip behind the monitor and under the desk edge
strip = glow((0.50, 0.10, 1), 6, "neon")
box(strip, (mx + 0.03, my + 0.105, 1.17), (0.56, 0.012, 0.012), rot=(0, 0, ma))
box(strip, (0, 0.885, 0.752), (2.5, 0.008, 0.008))
box(glow((1, 0.08, 0.45), 3.5, "neon"), (0, 1.24, 0.79), (4, 0.012, 0.012))
# keyboard
kx, ky, ka = -0.10, 0.16, math.radians(5)


def kb(x, y):
    return (kx + x * math.cos(ka) - y * math.sin(ka), ky + x * math.sin(ka) + y * math.cos(ka))


box(plastic, (kx, ky, 0.755), (0.44, 0.145, 0.018), rot=(math.radians(3), 0, ka), bevel=0.006)
for i, (c, p) in enumerate([((1, 0.05, 0.35), 5), ((0.75, 0.08, 1), 5), ((0.1, 0.35, 1), 5)]):
    X = kb(-0.145 + i * 0.145, 0)
    box(glow(c, p, "neon"), (X[0], X[1], 0.7652), (0.138, 0.128, 0.0008), rot=(math.radians(3), 0, ka))
cap = mat("cap", (0.022, 0.022, 0.03), 0.42)
for r in range(6):
    x = -0.212
    row = [1] * 15 if r not in (5,) else [1.25, 1.25, 1.25, 5.5, 1.25, 1.25, 1.25, 1]
    u = 0.424 / sum(row)
    for w in row:
        X = kb(x + w * u / 2, 0.056 - r * 0.0225)
        o = box(
            cap,
            (X[0], X[1], 0.7735 + (0.056 - r * 0.0225) * 0.05),
            (w * u - 0.0032, 0.0185, 0.0105),
            rot=(math.radians(3), 0, ka),
            bevel=0.0022,
        )
        x += w * u
box(mat("pad", (0.012, 0.012, 0.018), 0.85), (kx + 0.12, ky - 0.01, 0.7432), (0.86, 0.34, 0.002), bevel=0.001)
mouse = obj(
    M.primitive_uv_sphere_add,
    plastic,
    (kx + 0.34, ky - 0.01, 0.752),
    (0, 0, 0.1),
    (0.032, 0.056, 0.026),
    smooth=True,
    segments=40,
    ring_count=20,
    radius=1,
)
box(glow((0.2, 0.5, 1), 8, "neon"), (kx + 0.34, ky + 0.022, 0.7775), (0.004, 0.018, 0.003))
# speaker, mug, a small plant, books
box(plastic, (0.50, 0.66, 0.865), (0.13, 0.15, 0.24), rot=(0, 0, -0.35), bevel=0.01)
for z, r in ((0.83, 0.045), (0.93, 0.022)):
    obj(
        M.primitive_cylinder_add,
        black,
        (0.475, 0.582, z),
        (math.radians(90), 0, -0.35),
        smooth=False,
        radius=r,
        depth=0.006,
    )
    obj(
        M.primitive_torus_add,
        glow((0.15, 0.6, 1), 3, "neon"),
        (0.474, 0.580, z),
        (math.radians(90), 0, -0.35),
        smooth=True,
        major_radius=r,
        minor_radius=0.0016,
    )
obj(
    M.primitive_cylinder_add,
    mat("mug", (0.05, 0.05, 0.07), 0.25),
    (-0.60, 0.22, 0.79),
    radius=0.038,
    depth=0.09,
    vertices=64,
    smooth=True,
    bevel=0.003,
)
obj(
    M.primitive_torus_add,
    mat("mug2", (0.05, 0.05, 0.07), 0.25),
    (-0.642, 0.22, 0.79),
    (math.radians(90), 0, 0),
    smooth=True,
    major_radius=0.024,
    minor_radius=0.005,
)
for i in range(5):
    box(
        mat("book", (R(0.02, 0.12), R(0.02, 0.06), R(0.03, 0.14)), 0.7),
        (0.70 + i * 0.034, 0.78, 0.85 + R(-0.01, 0.02)),
        (0.03, 0.15, 0.21),
        rot=(0, 0, 0),
        bevel=0.002,
    )
# light from the city; the city itself is drawn by the app
if True:
    bpy.ops.object.light_add(
        type="AREA", location=(-1.6, 2.3, 2.0), rotation=(math.radians(112), 0, math.radians(-28))
    )
    L2 = bpy.context.object
    L2.data.size = 2.2
    L2.data.energy = 22 if on("city") else 0
    L2.data.color = (0.45, 0.35, 1)
    L2.visible_camera = False
    bpy.ops.object.light_add(
        type="AREA", location=(1.5, 1.5, 1.95), rotation=(math.radians(108), 0, math.radians(34))
    )
    L3 = bpy.context.object
    L3.data.size = 1.0
    L3.data.energy = 20 if on("city") else 0
    L3.data.color = (1, 0.35, 0.3)
    L3.visible_camera = False
# a softbox lamp in the corner
sx, sy, sz = -0.63, 0.80, 1.69
sr = (math.radians(-62), 0, math.radians(24))
sd = mat("soft", (0, 0, 0), 1, 0, (1, 0.80, 0.62), 1.5 if on("soft") else 0)


def sl(x, y, z):
    v = Vector((x, y, z))
    v.rotate(Euler(sr))
    return v + Vector((sx, sy, sz))


nt = sd.node_tree
tc = nt.nodes.new("ShaderNodeTexCoord")
ln = nt.nodes.new("ShaderNodeVectorMath")
ln.operation = "LENGTH"
mr = nt.nodes.new("ShaderNodeMapRange")
mr.interpolation_type = "SMOOTHSTEP"
p0 = 0.95 if on("soft") else 0
mr.inputs["From Min"].default_value = 0
mr.inputs["From Max"].default_value = 0.33
mr.inputs["To Min"].default_value = p0
mr.inputs["To Max"].default_value = p0 * 0.22
bpy.ops.object.select_all(action="DESELECT")
pn = box(sd, sl(0, 0, 0), (0.52, 0.36, 0.002), rot=sr)
nt.links.new(tc.outputs["Object"], ln.inputs[0])
nt.links.new(ln.outputs["Value"], mr.inputs["Value"])
nt.links.new(mr.outputs[0], nt.nodes["Principled BSDF"].inputs["Emission Strength"])
# the cloth behind the panel, as a four-sided funnel
fv = [sl(a * 0.26, b * 0.18, 0.002) for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))] + [
    sl(a * 0.05, b * 0.05, 0.26) for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))
]
fm = bpy.data.meshes.new("f")
fm.from_pydata(fv, [], [(0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7), (4, 5, 6, 7)])
fm.materials.append(black)
sc.collection.objects.link(bpy.data.objects.new("f", fm))
for a, bb, c_, d_ in (
    (0, 0.19, 0.54, 0.014),
    (0, -0.19, 0.54, 0.014),
    (0.265, 0, 0.014, 0.39),
    (-0.265, 0, 0.014, 0.39),
):
    box(black, sl(a, bb, -0.004), (c_, d_, 0.03), rot=sr)
bpy.ops.object.light_add(type="AREA", location=sl(0, 0, -0.02), rotation=sr)
LS = bpy.context.object
LS.data.shape = "RECTANGLE"
LS.data.size = 0.5
LS.data.size_y = 0.34
LS.data.energy = 7 if on("soft") else 0
LS.data.color = (1, 0.78, 0.58)
LS.visible_camera = False
obj(M.primitive_cylinder_add, black, (sx - 0.12, sy + 0.12, 1.0), radius=0.012, depth=2)


# edges of light around the person: the glow of the screen from the left, the neon from the right
def rim(g, loc, at, size, power, col):
    bpy.ops.object.light_add(type="AREA", location=loc)
    o = bpy.context.object
    o.rotation_euler = (Vector(at) - Vector(loc)).to_track_quat("-Z", "Y").to_euler()
    o.data.size = size
    o.data.energy = power if on(g) else 0
    o.data.color = col
    o.visible_camera = False
    o.data.spread = math.radians(70)


rim("screen", (-0.30, 0.42, 1.55), (0.2, -0.25, 1.15), 0.35, 7.5, (1, 1, 1))
rim("neon", (0.86, 0.34, 1.60), (0.28, -0.28, 1.15), 0.3, 8.5, (0.75, 0.18, 1))
rim("neon", (0.42, 0.50, 1.95), (0.24, -0.25, 1.3), 0.25, 5, (0.5, 0.3, 1))
# the person: a dark figure from behind, with a hood and headphones
hx, hy = 0.265, -0.26
lean = Vector((-0.06, 0.12, 0))
cloth = mat("cloth", (0.018, 0.017, 0.024), 0.85, sheen=0.35, bump=0.35, scale=40)
skin = mat("skin", (0.25, 0.13, 0.09), 0.5)
hairm = mat("hair", (0.012, 0.009, 0.008), 0.32)


def loft(rings, mt, seg=72):
    vs = []
    fs = []
    for c, a, b, p, yaw in rings:
        for i in range(seg):
            t = 2 * math.pi * i / seg
            x = math.copysign(abs(math.cos(t)) ** p, math.cos(t)) * a
            y = math.copysign(abs(math.sin(t)) ** p, math.sin(t)) * b
            vs.append(
                (
                    c[0] + x * math.cos(yaw) - y * math.sin(yaw),
                    c[1] + x * math.sin(yaw) + y * math.cos(yaw),
                    c[2],
                )
            )
    for r in range(len(rings) - 1):
        for i in range(seg):
            a = r * seg + i
            b = r * seg + (i + 1) % seg
            fs.append((a, b, b + seg, a + seg))
    me = bpy.data.meshes.new("l")
    me.from_pydata(vs, [], fs)
    o = bpy.data.objects.new("l", me)
    sc.collection.objects.link(o)
    me.materials.append(mt)
    me.polygons.foreach_set("use_smooth", [True] * len(fs))
    s = o.modifiers.new("s", "SUBSURF")
    s.levels = s.render_levels = 2
    t = bpy.data.textures.new("w", "CLOUDS")
    t.noise_scale = 0.11
    d = o.modifiers.new("d", "DISPLACE")
    d.texture = t
    d.strength = 0.022
    d.mid_level = 0.5
    d.texture_coords = "GLOBAL"
    return o


def ring(z, a, b, p=0.8, dy=0, dx=0):
    k = (z - 0.62) / 0.6
    return ((hx + lean.x * k * 0.4 + dx, hy + lean.y * k * 0.5 + dy, z), a, b, p, 0.12)


loft(
    [
        ring(0.40, 0.19, 0.14),
        ring(0.60, 0.185, 0.135),
        ring(0.78, 0.20, 0.14),
        ring(0.92, 0.222, 0.142, 0.75),
        ring(1.01, 0.232, 0.135, 0.72),
        ring(1.065, 0.222, 0.118, 0.75),
        ring(1.10, 0.185, 0.098, 0.85),
        ring(1.125, 0.13, 0.085, 1),
        ring(1.15, 0.082, 0.074, 1),
        ring(1.19, 0.062, 0.064, 1),
    ],
    cloth,
)


def tube(pts, rad, mt):
    cu = bpy.data.curves.new("c", "CURVE")
    cu.dimensions = "3D"
    cu.bevel_depth = 1
    cu.bevel_resolution = 10
    sp = cu.splines.new("BEZIER")
    sp.bezier_points.add(len(pts) - 1)
    for bp, p, r in zip(sp.bezier_points, pts, rad):
        bp.co = p
        bp.radius = r
        bp.handle_left_type = bp.handle_right_type = "AUTO"
    o = bpy.data.objects.new("c", cu)
    sc.collection.objects.link(o)
    cu.materials.append(mt)
    cu.use_fill_caps = True
    return o


tube(
    [
        (hx - 0.19, hy + 0.02, 1.03),
        (hx - 0.27, hy + 0.07, 0.90),
        (hx - 0.27, hy + 0.20, 0.80),
        (hx - 0.235, hy + 0.38, 0.785),
    ],
    [0.062, 0.058, 0.05, 0.036],
    cloth,
)
tube(
    [
        (hx + 0.20, hy + 0.06, 1.03),
        (hx + 0.29, hy + 0.13, 0.90),
        (hx + 0.28, hy + 0.26, 0.80),
        (hx + 0.17, hy + 0.40, 0.785),
    ],
    [0.062, 0.058, 0.05, 0.036],
    cloth,
)
for p in ((hx - 0.225, hy + 0.42, 0.782), (hx + 0.155, hy + 0.44, 0.780)):
    obj(M.primitive_uv_sphere_add, skin, p, (0, 0, 0.1), (0.036, 0.055, 0.019), smooth=True, radius=1)
H = Vector((hx - 0.022, hy + 0.055, 1.285))
hood = obj(
    M.primitive_torus_add,
    cloth,
    (hx - 0.012, hy + 0.0, 1.118),
    (math.radians(-14), 0, 0.1),
    (1.05, 0.88, 1.15),
    smooth=True,
    major_radius=0.098,
    minor_radius=0.041,
    major_segments=64,
    minor_segments=24,
)
tx = bpy.data.textures.new("h", "CLOUDS")
tx.noise_scale = 0.07
dm = hood.modifiers.new("d", "DISPLACE")
dm.texture = tx
dm.strength = 0.03
head = obj(
    M.primitive_uv_sphere_add,
    skin,
    H,
    (math.radians(-6), 0, 0.25),
    (0.074, 0.096, 0.108),
    smooth=True,
    segments=64,
    ring_count=40,
    radius=1,
)
tube([(H.x, H.y - 0.01, H.z - 0.06), (H.x + 0.006, H.y - 0.02, 1.15)], [0.054, 0.058], skin)
for s in (-1, 1):
    obj(
        M.primitive_uv_sphere_add,
        skin,
        H + Vector((s * 0.077 * math.cos(0.25), s * 0.077 * math.sin(0.25) - 0.004, -0.012)),
        (0, 0, 0.25),
        (0.011, 0.021, 0.032),
        smooth=True,
        radius=1,
    )
# hair: thousands of short curves, so the light catches their edges
cu = bpy.data.curves.new("hair", "CURVE")
cu.dimensions = "3D"
cu.bevel_depth = 0.00042
cu.bevel_resolution = 0
for i in range(15000):
    t = R(0, 2 * math.pi)
    ph = math.acos(R(-0.42, 1))
    d = Vector((math.sin(ph) * math.cos(t), math.sin(ph) * math.sin(t), math.cos(ph)))
    if d.z < 0.25 and d.y > 0.25:
        continue
    if d.z < -0.15 and abs(d.x) > 0.80:
        continue
    p = H + Vector((d.x * 0.074, d.y * 0.096, d.z * 0.108))
    ln = 0.026 + 0.020 * max(0, d.z) + R(0, 0.010) + 0.014 * max(0, noise.noise(d * 3.1))
    flow = Vector(
        (
            0.35 * noise.noise(d * 4 + Vector((9, 0, 0))) + R(-0.22, 0.22),
            -0.35 + 0.5 * d.y + R(-0.2, 0.2),
            -0.55 + 0.5 * noise.noise(d * 3) + R(-0.15, 0.15),
        )
    )
    q = p + (d * 0.75 + flow * 0.35).normalized() * ln * 0.55
    e = q + (d * 0.28 + flow).normalized() * ln * 0.7
    sp = cu.splines.new("POLY")
    sp.points.add(2)
    for k, (v, r) in enumerate(((p, 1), (q, 0.85), (e, 0.15))):
        sp.points[k].co = (*v, 1)
        sp.points[k].radius = r
ho = bpy.data.objects.new("hair", cu)
sc.collection.objects.link(ho)
cu.materials.append(hairm)
obj(
    M.primitive_uv_sphere_add,
    hairm,
    H + Vector((0, -0.007, 0.007)),
    (math.radians(-6), 0, 0.25),
    (0.079, 0.098, 0.110),
    smooth=True,
    segments=48,
    ring_count=24,
    radius=1,
)
# headphones
arc = []
yaw = 0.25
for i in range(25):
    a = math.pi * i / 24
    arc.append(
        H
        + Vector(
            (
                math.cos(a) * 0.101 * math.cos(yaw),
                math.cos(a) * 0.101 * math.sin(yaw),
                -0.005 + math.sin(a) * 0.141,
            )
        )
    )
tube(arc, [0.0085] * 25, black)
for s in (-1, 1):
    c = H + Vector((s * 0.098 * math.cos(yaw), s * 0.098 * math.sin(yaw), -0.012))
    obj(
        M.primitive_cylinder_add,
        plastic,
        c,
        (0, math.radians(90), yaw),
        radius=0.043,
        depth=0.030,
        vertices=64,
        bevel=0.008,
    )
    obj(
        M.primitive_torus_add,
        glow((1, 0.22, 0.03), 5, "soft"),
        c + Vector((s * 0.0165 * math.cos(yaw), s * 0.0165 * math.sin(yaw), 0)),
        (0, math.radians(90), yaw),
        smooth=True,
        major_radius=0.031,
        minor_radius=0.0022,
    )
# chair behind
box(plastic, (hx + 0.02, hy - 0.19, 0.74), (0.44, 0.05, 0.52), rot=(math.radians(-6), 0, 0.12), bevel=0.03)
# camera
cam = bpy.data.cameras.new("c")
co = bpy.data.objects.new("c", cam)
sc.collection.objects.link(co)
sc.camera = co
co.location = (0.08, -1.52, 1.40)
tgt = Vector((0.08, 0.6, 1.10))
co.rotation_euler = (tgt - co.location).to_track_quat("-Z", "Y").to_euler()
cam.lens = 35
cam.shift_x = 0.135
cam.shift_y = -0.02
cam.dof.use_dof = True
cam.dof.focus_distance = (local(0, 0, 0) - co.location).length * 0.985
cam.dof.aperture_fstop = 1.5
cam.dof.aperture_blades = 0
w = bpy.data.worlds.new("w")
sc.world = w
w.use_nodes = True
w.node_tree.nodes["Background"].inputs[0].default_value = (0.02, 0.015, 0.05, 1)
w.node_tree.nodes["Background"].inputs[1].default_value = 0.25 if on("city") else 0
if group == "mask":
    for o in bpy.data.objects:
        if hasattr(o.data, "materials"):
            for i in range(len(o.data.materials)):
                o.data.materials[i] = bpy.data.materials.get("M0") or mat("M0", (0, 0, 0), 1, spec=0)
        if o.type == "LIGHT":
            o.data.energy = 0
    sc.render.film_transparent = False
    scr.data.materials[0] = mat("M1", (0, 0, 0), 1, 0, (1, 1, 1), 1, spec=0)
    sc.world.node_tree.nodes["Background"].inputs[1].default_value = 0
sc.render.engine = "CYCLES"
c = sc.cycles
c.samples = SPP
c.use_denoising = True
c.denoiser = "OPENIMAGEDENOISE"
c.use_adaptive_sampling = True
c.adaptive_threshold = 0.02
c.max_bounces = 6
c.sample_clamp_indirect = 4
c.caustics_reflective = c.caustics_refractive = False
sc.render.resolution_x = W
sc.render.resolution_y = int(W * 0.625)
sc.render.film_transparent = True
sc.render.image_settings.file_format = "PNG"
sc.render.image_settings.color_mode = "RGBA"
sc.render.image_settings.color_depth = "16"
sc.view_settings.view_transform = "Standard"
sc.render.filepath = out
bpy.context.view_layer.update()
cor = [
    world_to_camera_view(sc, co, local(x * SW / 2, 0, z * SH / 2))
    for x, z in ((-1, 1), (1, 1), (1, -1), (-1, -1))
]
json.dump([[v.x * 1280, (1 - v.y) * 800] for v in cor], open(out + ".json", "w"))
print("CORNERS", [[round(v.x * 1280), round((1 - v.y) * 800)] for v in cor])
bpy.ops.render.render(write_still=True)
