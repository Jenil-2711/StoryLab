"""Makes the room of the welcome page, with Blender.

    python room.py out=room.png w=1920 spp=170 group=screen

"group" is the light to paint: screen, neon or soft. Each one is saved by itself,
so that the app can colour the light of the screen. "mask" shows which part of the
screen is not hidden by the person. See README.md in this folder.
"""
import bpy
import numpy as np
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
# the person: from behind, in a black hoodie, with glasses and headphones
hx, hy = 0.265, -0.26
YAW = 0.66  # looks at the monitor
people = bpy.data.collections.new("person")
sc.collection.children.link(people)
before = set(bpy.data.objects)
skin = mat("skin", (0.30, 0.145, 0.082), 0.5, bump=0.05, scale=300)
cloth = mat("cloth", (0.0105, 0.0105, 0.013), 0.92, sheen=0.14, bump=0.08, scale=700)


def loft(rings, mt, seg=72):
    vs, fs = [], []
    for c, a, b, p, yaw in rings:
        for i in range(seg):
            t = 2 * math.pi * i / seg
            x = math.copysign(abs(math.cos(t)) ** p, math.cos(t)) * a
            y = math.copysign(abs(math.sin(t)) ** p, math.sin(t)) * b
            vs.append((c[0] + x * math.cos(yaw) - y * math.sin(yaw), c[1] + x * math.sin(yaw) + y * math.cos(yaw), c[2]))
    for r in range(len(rings) - 1):
        for i in range(seg):
            j = (i + 1) % seg
            fs.append((r * seg + i, r * seg + j, r * seg + seg + j, r * seg + seg + i))
    fs += [tuple(reversed(range(seg))), tuple(range(len(vs) - seg, len(vs)))]
    me = bpy.data.meshes.new("l")
    me.from_pydata(vs, [], fs)
    me.polygons.foreach_set("use_smooth", [True] * len(fs))
    o = bpy.data.objects.new("l", me)
    sc.collection.objects.link(o)
    me.materials.append(mt)
    return o


def tube(pts, rad, mt, resolution=12):
    cu = bpy.data.curves.new("c", "CURVE")
    cu.dimensions = "3D"
    cu.bevel_depth = 1
    cu.bevel_resolution = resolution
    cu.resolution_u = 24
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


def ring(z, a, b, p=0.85, dy=0.0):
    return ((hx - 0.02 * (z - 0.6), hy + 0.10 * (z - 0.62) + dy, z), a, b, p, 0.10)


# The hoodie: body and sleeves become one skin, which is then smoothed.
body = loft(
    [
        ring(0.45, 0.190, 0.140),
        ring(0.62, 0.192, 0.140),
        ring(0.78, 0.203, 0.140),
        ring(0.90, 0.220, 0.138),
        ring(0.99, 0.232, 0.130),
        ring(1.045, 0.228, 0.116, 0.9),
        ring(1.085, 0.196, 0.100, 1),
        ring(1.115, 0.135, 0.084, 1),
        ring(1.140, 0.082, 0.070, 1),
        ring(1.155, 0.066, 0.062, 1),
    ],
    cloth,
)
arms = {
    -1: [(hx - 0.160, hy + 0.030, 1.010), (hx - 0.245, hy + 0.055, 0.945), (hx - 0.292, hy + 0.105, 0.850), (hx - 0.300, hy + 0.25, 0.800), (hx - 0.325, hy + 0.40, 0.790)],
    1: [(hx + 0.160, hy + 0.062, 1.010), (hx + 0.250, hy + 0.095, 0.945), (hx + 0.295, hy + 0.145, 0.850), (hx + 0.240, hy + 0.27, 0.800), (hx + 0.070, hy + 0.39, 0.790)],
}


def between(a, b, t):
    return Vector(a).lerp(Vector(b), t)


def melt(parts, voxel, rounds):
    """Makes one smooth skin out of several shapes."""
    bpy.ops.object.select_all(action="DESELECT")
    for o in parts:
        o.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.convert(target="MESH")
    bpy.ops.object.join()
    o = bpy.context.object
    m = o.modifiers.new("r", "REMESH")
    m.mode = "VOXEL"
    m.voxel_size = voxel
    m.use_smooth_shade = True
    m = o.modifiers.new("s", "SMOOTH")
    m.iterations = rounds
    m.factor = 0.6
    bpy.ops.object.convert(target="MESH")
    return bpy.context.object


def crease(x):
    """Soft hills with narrow valleys between them, as thick cloth has."""
    return 0.5 - math.sqrt(abs(x))


def push(o, how):
    """Moves every point of a surface outwards, by how(point)."""
    points = [v.co.copy() for v in o.data.vertices]
    normals = [v.normal.copy() for v in o.data.vertices]  # all of them first: moving one changes them
    moved = [c + n * how(c) for c, n in zip(points, normals)]
    o.data.vertices.foreach_set("co", [x for c in moved for x in c])
    o.data.update()


parts = [body]
for s, p in arms.items():
    parts.append(tube(p, [0.066, 0.071, 0.066, 0.056, 0.040], cloth))
body = melt(parts, 0.005, 16)


def folds(c):
    x = c.x - hx
    side = min(1, max(0, (abs(x) - 0.14) / 0.08))
    low = min(1, max(0, (1.07 - c.z) / 0.14))
    # the cloth hangs from the shoulders towards the middle of the back
    f = noise.noise(Vector((x * 8 + abs(x) * 3, c.y * 5, c.z * 5 + abs(x) * 9))) * 0.026 * low * (1 - 0.5 * side)
    f += crease(noise.noise(Vector((x * 7, c.y * 9 + c.z * 6, c.z * 12 + abs(x) * 7)))) * 0.008 * side * low
    f += crease(noise.noise(Vector((x * 5 + 4, c.y * 5, c.z * 9 - abs(x) * 10)))) * 0.012 * low
    return f


push(body, folds)
m = body.modifiers.new("s", "SMOOTH")
m.iterations = 8
m.factor = 0.5

# the hood lies around the neck and hangs down behind it
nx, ny = hx - 0.012, hy + 0.050
hood = melt(
    [
        obj(M.primitive_torus_add, cloth, (nx, ny - 0.006, 1.128), (math.radians(-13), 0, 0.1), (1.06, 0.95, 1.2), smooth=True, major_radius=0.089, minor_radius=0.031, major_segments=64, minor_segments=24),
        obj(M.primitive_uv_sphere_add, cloth, (nx + 0.004, ny - 0.072, 1.098), (math.radians(24), 0, 0.1), (0.122, 0.046, 0.072), smooth=True, segments=48, ring_count=32, radius=1),
        obj(M.primitive_uv_sphere_add, cloth, (nx + 0.008, ny - 0.092, 1.050), (math.radians(14), 0, 0.1), (0.078, 0.032, 0.066), smooth=True, segments=48, ring_count=32, radius=1),
    ],
    0.004,
    40,
)


def drape(c):
    """Folds that hang around the neck like half rings, and a seam down the middle."""
    x, y = c.x - nx, c.y - ny
    down = (1.15 - c.z) + 0.55 * math.hypot(x, y)
    angle = math.atan2(x, -y)
    f = crease(noise.noise(Vector((down * 27 + 3, angle * 0.9, 1.5)))) * 0.013
    f += noise.noise(Vector((angle * 2.2, down * 9, 7))) * 0.012
    f -= 0.005 * math.exp(-((x - 0.006) / 0.0035) ** 2) * (1 if y < -0.05 else 0)
    return f


push(hood, drape)
m = hood.modifiers.new("s", "SMOOTH")
m.iterations = 3
m.factor = 0.5
for s, p in arms.items():
    hand = Vector(p[4]) + (Vector(p[4]) - Vector(p[3])).normalized() * 0.045
    obj(M.primitive_uv_sphere_add, skin, (hand.x, hand.y, 0.787), (0, 0, math.atan2(-(p[4][0] - p[3][0]), p[4][1] - p[3][1])), (0.036, 0.056, 0.018), smooth=True, radius=1)

# the head. "at" goes from its own directions (x right, y ahead, z up) to the room.
H = Vector((hx - 0.022, hy + 0.062, 1.302))
turn = Euler((math.radians(-7), 0, YAW)).to_matrix()
SKULL = Vector((0.075, 0.095, 0.110))


def at(v):
    return H + turn @ Vector(v)


obj(M.primitive_uv_sphere_add, skin, H, (math.radians(-7), 0, YAW), SKULL, smooth=True, segments=64, ring_count=40, radius=1)
# jaw and cheek, seen a little from the side
obj(M.primitive_uv_sphere_add, skin, at((0, 0.032, -0.062)), (math.radians(-7), 0, YAW), (0.056, 0.062, 0.058), smooth=True, segments=48, ring_count=32, radius=1)
tube([at((0, -0.012, -0.05)), (nx, ny, 1.20), (nx, ny - 0.004, 1.13)], [0.052, 0.053, 0.060], skin)
for s in (-1, 1):
    obj(M.primitive_uv_sphere_add, skin, at((s * 0.077, -0.004, -0.014)), (math.radians(-7), 0, YAW), (0.010, 0.019, 0.031), smooth=True, radius=1)
# glasses
frame = mat("frame", (0.012, 0.012, 0.014), 0.2)
for s in (-1, 1):
    tube([at((s * 0.079, -0.006, 0.004)), at((s * 0.080, 0.05, 0.008)), at((s * 0.077, 0.108, 0.008))], [0.0022, 0.0024, 0.003], frame, 4)
    c = [(0.010, 0.022), (0.072, 0.024), (0.076, 0.004), (0.066, -0.022), (0.018, -0.022), (0.008, 0.0)]
    pts = [at((s * x, 0.113 - 0.10 * x * x / 0.076, z)) for x, z in c]
    tube(pts + pts[:1], [0.0026] * 7, frame, 4)

# Hair: many thousands of fine strands. Neighbours go the same way and gather in
# loose locks, but never quite, and some go their own way.
hairm = mat("hair", (0.008, 0.0065, 0.006), 0.36, spec=0.55)
under = mat("under", (0.006, 0.005, 0.005), 0.9, spec=0.1)
crown = Vector((0.12, -0.30, 0.94)).normalized()
STEPS = 16
rng = np.random.default_rng(5)


def outside(p, h):
    """Keeps a point of a lock at the height h above the head."""
    far = Vector((p.x / SKULL.x, p.y / SKULL.y, p.z / SKULL.z)).length
    want = 1 + h / 0.093
    if far < want:
        return p * (want / far)
    return p * (1 + (want / far - 1) * (0.5 if p.z > -0.05 else 0.10))


def lock(d, length, high, own):
    """The way of one lock. "own" says how much it differs from its neighbours."""
    p = Vector((d.x * SKULL.x, d.y * SKULL.y, d.z * SKULL.z))
    path = [p.copy()]
    wave = noise.noise(d * 1.7) * 7 + R(-1.5, 1.5) * own
    turns = 1.15 + 0.5 * noise.noise(d * 2 + Vector((5, 5, 5)))
    strong = 1.05 + 0.6 * noise.noise(d * 2.3 + Vector((8, 1, 2))) + R(-0.2, 0.25) * own
    turned = R(-0.5, 1) * own
    for k in range(1, STEPS):
        t = k / (STEPS - 1)
        n_ = Vector((p.x / SKULL.x**2, p.y / SKULL.y**2, p.z / SKULL.z**2)).normalized()
        away = p.normalized() - crown
        away = away - n_ * away.dot(n_)
        away = away.normalized() if away.length > 0.02 else Vector((R(-1, 1), R(-1, 1), 0)).normalized()
        side = n_.cross(away)
        big = noise.noise(p * 11 + Vector((3, 7, 1))) * 1.3
        go = away + side * (strong * math.sin(wave + t * turns * 6.28) + big) + Vector((0, -0.15, -0.5 * t))
        p = p + go.normalized() * length / (STEPS - 1)
        lift = 0.005 + high * math.sin(min(1, t * 1.6) * math.pi / 2) * (1 - 0.25 * t)
        if t > 0.7:
            lift += (t - 0.7) * 0.085 * turned
        press = max(0, 1 - abs(p.y + 0.002) / 0.018) * (1 if p.z > 0 else 0)  # the headphones press it down
        p = outside(p, lift * (1 - 0.5 * press))
        if p.y > 0.055 and p.z < 0.030:  # keep the glasses free
            break
        path.append(p.copy())
    return path


def grows(d):
    if d.y > 0.45 and d.z < 0.42:  # the face
        return False
    return not (abs(d.x) > 0.72 and d.z < -0.12 and d.y > -0.35)  # around the ears


def direction(low):
    while True:
        z, t = R(low, 1), R(0, 2 * math.pi)
        f = math.sqrt(1 - z * z)
        d = Vector((f * math.cos(t), f * math.sin(t), z))
        if grows(d):
            return d


def measure(d):
    top, front = max(0, d.z), max(0, d.y) * max(0, d.z)
    length = 0.122 + 0.034 * top + R(-0.03, 0.02)
    if d.z < -0.3:
        length = 0.074 + R(-0.022, 0.018)  # the neck
    return length, 0.012 + 0.014 * top + 0.016 * front + 0.020 * noise.noise(d * 3.2)


turned_head = np.array(turn)
places, sizes, widths = [], [], []


def grow(path, count, wide, gather):
    """Strands along one lock: apart at the head, and closer together at the end."""
    line = np.array([list(v) for v in path])
    n = len(line)
    t = np.linspace(0, 1, n)[None, :, None]
    away = rng.normal(0, 1, (count, 1, 3)) * wide * 0.6
    each = gather * rng.uniform(0.5, 1.1, (count, 1, 1))
    shape = 1 - np.clip(each, 0, 0.93) * t**1.3
    wander = rng.normal(0, 1, (count, 1, 3)) * t**1.6 * 0.0014 * rng.exponential(1, (count, 1, 1))
    phase, speed = rng.uniform(0, 6.28, (count, 1, 3)), rng.uniform(2, 6, (count, 1, 1))
    # a few strands each stick together, in groups of different sizes
    groups = max(2, int(count / rng.uniform(5, 14)))
    member = rng.integers(0, groups, count)
    middle = rng.normal(0, 1, (groups, 1, 3)) * wide * 0.75
    own = rng.normal(0, 1, (count, 1, 3)) * 0.00045
    away = away * (1 - t**0.6) + (middle[member] + own) * t**0.6
    wiggle = np.sin(phase + t * speed) * 0.0011 * t
    all_ = line[None] + away * shape + wander + wiggle
    # every strand has its own length
    stop = rng.uniform(0.85, 1.0, (count, 1)) * (n - 1)
    stop = stop * rng.uniform(0.7, 1.0, groups)[member][:, None]
    where = np.linspace(0, 1, n)[None] * stop
    low = np.clip(where.astype(int), 0, n - 2)
    part = (where - low)[..., None]
    rows = np.arange(count)[:, None]
    all_ = all_[rows, low] * (1 - part) + all_[rows, low + 1] * part
    places.append((all_.reshape(-1, 3) @ turned_head.T) + np.array(H))
    sizes.extend([n] * count)
    thick = rng.uniform(0.8, 1.25, (count, 1)) * 0.000105
    widths.append((thick * (1 - 0.75 * np.linspace(0, 1, n)[None] ** 3)).reshape(-1))


for _ in range(int(args.get("locks", 1500))):
    d = direction(-0.66)
    length, high = measure(d)
    path = lock(d, length, high + R(-0.004, 0.011), R(0.4, 1))
    if len(path) > 4:
        grow(path, int(R(30, 95)), R(0.0035, 0.0085), R(0.5, 1.15))
for _ in range(int(args.get("single", 900))):  # and single ones that go their own way
    d = direction(-0.6)
    length, high = measure(d)
    path = lock(d, length * R(0.6, 1.05), high + 0.002 + min(0.012, rng.exponential(0.003)), R(0.8, 1.6))
    if len(path) > 4:
        grow(path, 2, 0.004, 0)
strands = bpy.data.hair_curves.new("hair")
strands.add_curves(sizes or [2])
strands.points.foreach_set("position", np.concatenate(places).astype(np.float32).ravel())
strands.attributes.new("radius", "FLOAT", "POINT").data.foreach_set("value", np.concatenate(widths).astype(np.float32))
strands.materials.append(hairm)
sc.collection.objects.link(bpy.data.objects.new("hair", strands))
# the dark below the hair
obj(M.primitive_uv_sphere_add, under, at((0, -0.010, 0.010)), (math.radians(-7), 0, YAW), (0.0785, 0.095, 0.110), smooth=True, segments=48, ring_count=24, radius=1)

# headphones
arc = [at((math.cos(a) * 0.104, -0.002, -0.006 + math.sin(a) * 0.146)) for a in [math.pi * i / 24 for i in range(25)]]
for side in [i * 0.0012 - 0.0072 for i in range(13)]:
    tube([v + turn @ Vector((0, side, 0)) for v in arc], [0.0055] * 25, black)
for s in (-1, 1):
    c = at((s * 0.100, -0.002, -0.014))
    obj(M.primitive_cylinder_add, plastic, c, (0, math.radians(90), YAW), radius=0.043, depth=0.032, vertices=64, bevel=0.009)
    c = at((s * 0.1175, -0.002, -0.014))
    obj(M.primitive_torus_add, glow((1, 0.22, 0.03), 5, "soft"), c, (0, math.radians(90), YAW), smooth=True, major_radius=0.031, minor_radius=0.0022)
    if s < 0:
        RING = c
for o in set(bpy.data.objects) - before:
    people.objects.link(o)


def only_person(loc, aim, size, power, col, g):
    rim(g, loc, aim, size, power, col)
    bpy.context.object.light_linking.receiver_collection = people


# A little light from the room, so that the hoodie and the hair can be seen.
only_person((-0.75, -1.15, 1.75), (hx, hy, 1.08), 0.9, 0.75, (1, 0.86, 0.74), "soft")
only_person((-0.35, -0.55, 1.95), (hx, hy, 1.33), 0.3, 0.9, (1, 0.88, 0.78), "soft")
# chair behind
box(plastic, (hx + 0.02, hy - 0.19, 0.635), (0.44, 0.05, 0.52), rot=(math.radians(-6), 0, 0.12), bevel=0.03)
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
# The person is sharp. The app draws the screen, so that is always sharp.
cam.dof.focus_distance = (H - co.location).length * 1.03
cam.dof.aperture_fstop = 3.2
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
c.adaptive_threshold = float(args.get("noise", 0.007))
c.max_bounces = 6
c.sample_clamp_indirect = 4
c.caustics_reflective = c.caustics_refractive = False
sc.render.resolution_x = W
sc.render.resolution_y = int(W * 0.625)
sc.render.film_transparent = True
if "crop" in args:  # left, right, bottom, top, from 0 to 1: a closer look at one part
    sc.render.use_border = sc.render.use_crop_to_border = True
    sc.render.border_min_x, sc.render.border_max_x, sc.render.border_min_y, sc.render.border_max_y = map(float, args["crop"].split(","))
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
v = world_to_camera_view(sc, co, RING)
print("RING", round(v.x * 1280), round((1 - v.y) * 800))
print("CORNERS", [[round(v.x * 1280), round((1 - v.y) * 800)] for v in cor])
bpy.ops.render.render(write_still=True)
