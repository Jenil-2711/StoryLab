"""Makes the small films on the monitor of the welcome page, with Blender.

    python clips.py <folder> peak sea street dune wood camp
"""
import bpy
import math
import random
import sys
from mathutils import Vector, noise

out = sys.argv[1]
which = sys.argv[2:]


def start(sky, strength=1):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    random.seed(3)
    sc = bpy.context.scene
    w = bpy.data.worlds.new("w")
    sc.world = w
    w.use_nodes = True
    n = w.node_tree.nodes
    l = w.node_tree.links
    tc = n.new("ShaderNodeTexCoord")
    sp = n.new("ShaderNodeSeparateXYZ")
    rp = n.new("ShaderNodeValToRGB")
    l.new(tc.outputs["Generated"], sp.inputs[0])
    l.new(sp.outputs["Z"], rp.inputs[0])
    l.new(rp.outputs[0], n["Background"].inputs[0])
    n["Background"].inputs[1].default_value = strength
    e = rp.color_ramp.elements
    for i, (p, c) in enumerate(sky):
        x = e[i] if i < 2 else e.new(p)
        x.position = p
        x.color = (*c, 1)
    return sc


def m(col, rough=0.8, fog=None, dist=40, emit=None, power=0, metal=0, bump=0, scale=5):
    a = bpy.data.materials.new("m")
    a.use_nodes = True
    n = a.node_tree.nodes
    l = a.node_tree.links
    b = n["Principled BSDF"]
    b.inputs["Base Color"].default_value = (*col, 1)
    b.inputs["Roughness"].default_value = rough
    b.inputs["Metallic"].default_value = metal
    if emit:
        b.inputs["Emission Color"].default_value = (*emit, 1)
        b.inputs["Emission Strength"].default_value = power
    if bump:
        t = n.new("ShaderNodeTexNoise")
        t.inputs["Scale"].default_value = scale
        t.inputs["Detail"].default_value = 8
        k = n.new("ShaderNodeBump")
        k.inputs["Strength"].default_value = bump
        l.new(t.outputs["Fac"], k.inputs["Height"])
        l.new(k.outputs["Normal"], b.inputs["Normal"])
    if fog:
        cd = n.new("ShaderNodeCameraData")
        mt = n.new("ShaderNodeMath")
        mt.operation = "DIVIDE"
        mt.inputs[1].default_value = dist
        mt.use_clamp = True
        em = n.new("ShaderNodeEmission")
        em.inputs[0].default_value = (*fog, 1)
        mx = n.new("ShaderNodeMixShader")
        l.new(cd.outputs["View Distance"], mt.inputs[0])
        l.new(mt.outputs[0], mx.inputs[0])
        l.new(b.outputs[0], mx.inputs[1])
        l.new(em.outputs[0], mx.inputs[2])
        l.new(mx.outputs[0], n["Material Output"].inputs[0])
    return a


def land(f, mt, size=80, n=260, loc=(0, 40, 0)):
    vs = [
        (x / n * size - size / 2 + loc[0], y / n * size - size / 2 + loc[1], 0)
        for y in range(n + 1)
        for x in range(n + 1)
    ]
    vs = [(x, y, f(x, y) + loc[2]) for x, y, _ in vs]
    fs = [
        (y * (n + 1) + x, y * (n + 1) + x + 1, (y + 1) * (n + 1) + x + 1, (y + 1) * (n + 1) + x)
        for y in range(n)
        for x in range(n)
    ]
    me = bpy.data.meshes.new("l")
    me.from_pydata(vs, [], fs)
    me.polygons.foreach_set("use_smooth", [True] * len(fs))
    me.materials.append(mt)
    o = bpy.data.objects.new("l", me)
    bpy.context.scene.collection.objects.link(o)
    return o


fb = lambda x, y, o=6: noise.fractal(Vector((x, y, 0)), 1, 2.1, o)
rid = lambda x, y, o=6: noise.ridged_multi_fractal(Vector((x, y, 0)), 1, 2.1, o, 1, 2)


def sun(rot, e, c, a=0.02):
    bpy.ops.object.light_add(type="SUN", rotation=[math.radians(v) for v in rot])
    o = bpy.context.object
    o.data.energy = e
    o.data.color = c
    o.data.angle = a


def ball(loc, r, mt):
    bpy.ops.mesh.primitive_uv_sphere_add(radius=r, location=loc, segments=48, ring_count=24)
    bpy.ops.object.shade_smooth()
    o = bpy.context.object
    o.data.materials.append(mt)
    return o


def cube(loc, s, mt):
    bpy.ops.mesh.primitive_cube_add(size=1, location=loc)
    o = bpy.context.object
    o.scale = s
    o.data.materials.append(mt)
    return o


def shoot(name, loc, at, lens=35, f=None):
    sc = bpy.context.scene
    c = bpy.data.cameras.new("c")
    o = bpy.data.objects.new("c", c)
    sc.collection.objects.link(o)
    sc.camera = o
    o.location = loc
    o.rotation_euler = (Vector(at) - Vector(loc)).to_track_quat("-Z", "Y").to_euler()
    c.lens = lens
    c.clip_end = 2000
    sc.render.engine = "CYCLES"
    sc.cycles.samples = 70
    sc.cycles.use_denoising = True
    sc.render.resolution_x = 800
    sc.render.resolution_y = 450
    sc.view_settings.view_transform = "AgX"
    sc.view_settings.look = "AgX - Medium High Contrast"
    sc.render.image_settings.file_format = "PNG"
    sc.render.filepath = f"{out}/{name}.png"
    bpy.ops.render.render(write_still=True)


if "peak" in which:
    start(
        [
            (0, (0.9, 0.32, 0.12)),
            (0.08, (1, 0.45, 0.18)),
            (0.25, (0.45, 0.2, 0.4)),
            (0.7, (0.06, 0.07, 0.22)),
        ],
        1,
    )
    fog = (0.95, 0.36, 0.16)
    land(
        lambda x, y: 9 * rid(x * 0.045 + 3, y * 0.045) - 9 + max(0, (y - 30)) * 0.12,
        m((0.05, 0.04, 0.06), 0.9, fog, 150, bump=0.6, scale=0.8),
        120,
        420,
        (0, 70, 0),
    )
    ball((9, 190, 25), 9, m((0, 0, 0), 1, emit=(1, 0.72, 0.35), power=14))
    sun((78, 0, 176), 3.2, (1, 0.5, 0.25))
    shoot("peak", (0, -2, 10), (3, 60, 11), 38)
if "sea" in which:
    start(
        [
            (0, (0.05, 0.22, 0.3)),
            (0.05, (0.30, 0.55, 0.6)),
            (0.2, (0.08, 0.25, 0.42)),
            (0.8, (0.01, 0.04, 0.12)),
        ],
        1.1,
    )
    bpy.ops.mesh.primitive_plane_add(size=1)
    o = bpy.context.object
    k = o.modifiers.new("o", "OCEAN")
    k.geometry_mode = "GENERATE"
    k.repeat_x = k.repeat_y = 3
    k.resolution = k.viewport_resolution = 14
    k.spatial_size = 60
    k.wave_scale = 2.1
    k.choppiness = 1.25
    k.wind_velocity = 14
    k.time = 3
    o.location = (0, 0, 0)
    o.data.materials.append(m((0.004, 0.05, 0.07), 0.07))
    bpy.ops.object.shade_smooth()
    ball((-20, 170, 21), 5, m((0, 0, 0), 1, emit=(0.9, 1, 1), power=10))
    sun((80, 0, 190), 2.2, (0.75, 0.95, 1))
    shoot("sea", (0, -22, 5.2), (-3, 40, 5.6), 30)
if "street" in which:
    start([(0, (0.02, 0.005, 0.05)), (1, (0.01, 0.01, 0.05))], 0.6)
    fog = (0.16, 0.03, 0.22)
    bd = m((0.02, 0.02, 0.03), 0.6, fog, 70)
    bpy.ops.mesh.primitive_plane_add(size=300)
    bpy.context.object.data.materials.append(m((0.012, 0.012, 0.018), 0.13, bump=0.25, scale=2.2))
    col = [(1, 0.06, 0.35), (0.05, 0.75, 1), (0.6, 0.1, 1), (1, 0.35, 0.08)]
    em = [m((0, 0, 0), 1, emit=c, power=p) for c in col for p in (1.6, 4)]
    win = [
        m((0, 0, 0), 1, emit=c, power=p)
        for c in ((1, 0.6, 0.25), (0.4, 0.7, 1), (1, 0.3, 0.6))
        for p in (0.12, 0.5)
    ]
    for s in (-1, 1):
        y = 2
        while y < 80:
            d = random.uniform(4, 8)
            h = random.uniform(9, 26)
            cube((s * (6.2 + random.uniform(0, 0.8)), y + d / 2, h / 2), (4, d - 0.3, h), bd)
            for _ in range(int(h * d * 0.16)):
                cube(
                    (s * 4.12, y + random.uniform(0.5, d - 0.6), random.uniform(3.5, h - 0.5)),
                    (0.06, 0.5, 0.75),
                    random.choice(win),
                )
            for _ in range(2):
                cube(
                    (
                        s * random.uniform(3.3, 3.9),
                        y + random.uniform(0.5, d - 0.5),
                        random.uniform(2.3, 5.5),
                    ),
                    (random.uniform(0.5, 1.3), 0.08, random.uniform(0.5, 1.9)),
                    random.choice(em),
                )
            y += d
    for i in range(7):
        cube(
            (random.choice((-1.2, 1.3)), 12 + i * 9, 0.62),
            (1.4, 0.1, 0.12),
            m((0, 0, 0), 1, emit=(1, 0.1, 0.05), power=5),
        )
    shoot("street", (0.3, -4, 1.5), (0, 30, 4.2), 30)
if "dune" in which:
    start(
        [(0, (0.9, 0.55, 0.3)), (0.1, (0.75, 0.62, 0.5)), (0.45, (0.22, 0.42, 0.62)), (1, (0.05, 0.16, 0.4))],
        0.9,
    )
    land(
        lambda x, y: 6 * abs(fb(x * 0.03 + 2, y * 0.035, 2)) ** 1.0 * 2
        - 2
        + 0.02 * math.sin(x * 6 + fb(x * 0.3, y * 0.3) * 9),
        m((0.72, 0.36, 0.15), 0.95, (0.9, 0.6, 0.38), 240, bump=0.25, scale=9),
        140,
        520,
        (0, 62, 0),
    )
    sun((72, 0, -62), 5, (1, 0.72, 0.45))
    shoot("dune", (0, -3, 7.5), (3, 40, 4.5), 35)
if "wood" in which:
    start([(0, (0.10, 0.28, 0.27)), (0.15, (0.25, 0.5, 0.46)), (1, (0.12, 0.3, 0.34))], 1)
    fog = (0.17, 0.40, 0.38)
    t = m((0.01, 0.035, 0.025), 0.9, fog, 46)
    g = land(
        lambda x, y: 1.6 * fb(x * 0.06, y * 0.06, 4),
        m((0.02, 0.04, 0.02), 0.95, fog, 46, bump=0.5, scale=3),
        90,
        200,
        (0, 40, 0),
    )
    for i in range(330):
        x, y = random.uniform(-26, 26), random.uniform(5, 62)
        if abs(x) < 1.7 + y * 0.02:
            continue
        h = random.uniform(6, 13)
        z = 1.6 * fb(x * 0.06, y * 0.06, 4) - 0.3
        bpy.ops.mesh.primitive_cylinder_add(
            radius=0.1 + h * 0.008, depth=h * 0.9, location=(x, y, z + h * 0.45), vertices=8
        )
        bpy.context.object.data.materials.append(t)
        for k in range(6):
            bpy.ops.mesh.primitive_cone_add(
                vertices=9,
                radius1=h * 0.17 * (1 - k * 0.145),
                radius2=0,
                depth=h * 0.3,
                location=(x, y, z + h * (0.25 + k * 0.125)),
                rotation=(random.uniform(-0.06, 0.06), random.uniform(-0.06, 0.06), k),
            )
            bpy.context.object.data.materials.append(t)
    sun((60, 0, 160), 2, (0.85, 1, 0.9), 0.2)
    shoot("wood", (0, -2, 2.6), (0, 30, 5.2), 32)
if "camp" in which:
    sc = start(
        [
            (0, (0.03, 0.045, 0.12)),
            (0.12, (0.03, 0.05, 0.16)),
            (0.5, (0.006, 0.012, 0.05)),
            (1, (0.002, 0.004, 0.02)),
        ],
        1.3,
    )
    fog = (0.03, 0.05, 0.13)
    land(
        lambda x, y: 0.5 * fb(x * 0.1, y * 0.1, 5)
        + max(0, y - 26) ** 1.25 * 0.16 * (0.5 + rid(x * 0.04, y * 0.04, 5) * 0.6),
        m((0.03, 0.035, 0.05), 0.95, fog, 150, bump=0.5, scale=4),
        110,
        360,
        (0, 50, 0),
    )
    st = [m((0, 0, 0), 1, emit=(1, 0.95, 0.9), power=p) for p in (5, 12, 30)]
    for i in range(700):
        a = random.uniform(-0.75, 0.75)
        e = random.uniform(0.12, 0.7)
        d = 300
        bpy.ops.mesh.primitive_ico_sphere_add(
            subdivisions=1,
            radius=random.uniform(0.12, 0.34),
            location=(d * math.sin(a), d * math.cos(a), d * math.tan(e)),
        )
        bpy.context.object.data.materials.append(random.choice(st))
    bpy.ops.mesh.primitive_cone_add(
        vertices=4, radius1=1.7, radius2=0.05, depth=1.7, location=(1.6, 9, 1.0), rotation=(0, 0, 0.5)
    )
    bpy.context.object.data.materials.append(m((0.5, 0.2, 0.08), 0.8, emit=(1, 0.38, 0.08), power=1.5))
    bpy.ops.object.light_add(type="POINT", location=(0.1, 7.4, 0.7))
    o = bpy.context.object
    o.data.energy = 160
    o.data.color = (1, 0.45, 0.15)
    o.data.shadow_soft_size = 0.15
    shoot("camp", (-0.4, 0, 1.5), (0.9, 12, 3.0), 28)
