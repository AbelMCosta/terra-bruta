# Render check of the prop materials: builds test meshes with the same UV / vertex colour / tangent
# conventions as TerraPropMeshes.cpp, lights them (sun, sky, Lumen) and writes close and far PNGs.
# Run after tex_import.py and build_props.py, in a scratch project:
# UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this> -unattended -nosplash
#     -RenderOffscreen -AllowCommandletRendering -NoTextureStreaming
# env: TERRA_SHOTS output folder (default %TEMP%/terra/shots), TERRA_ONLY comma list of shot prefixes,
#      TERRA_BUILD=1 rebuilds the materials first.
import math
import os
import random
import runpy
import tempfile

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
if os.environ.get("TERRA_BUILD"):
    runpy.run_path(os.path.join(HERE, "build_props.py"), run_name="__main__")
lib = runpy.run_path(os.path.join(HERE, "build_props.py"), run_name="tb_lib")
MEL, MP, Graph, fail = lib["MEL"], lib["MP"], lib["Graph"], lib["fail"]

OUT = os.environ.get("TERRA_SHOTS") or os.path.join(tempfile.gettempdir(), "terra", "shots")
NAMES = ["M_BarkPine", "M_BarkBirch", "M_Needles", "M_Leaves", "M_WoodCut", "M_Rock", "M_Chain"]
V = unreal.Vector


# ------------------------------------------------------------------ tiny vector math (metres)
def add(*a):
    return tuple(map(sum, zip(*a)))


def mul(a, s):
    return (a[0] * s, a[1] * s, a[2] * s)


def sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def norm(a):
    length = math.sqrt(dot(a, a)) or 1.0
    return (a[0] / length, a[1] / length, a[2] / length)


class Buf:
    def __init__(self):
        self.p, self.n, self.t, self.uv, self.c, self.slots = [], [], [], [], [], {}

    def add(self, p, n, t, uv, c):
        self.p.append(p)
        self.n.append(n)
        self.t.append(t)
        self.uv.append(uv)
        self.c.append(c)
        return len(self.p) - 1

    def tri(self, slot, a, b, c):
        face = cross(sub(self.p[c], self.p[a]), sub(self.p[b], self.p[a]))
        flip = dot(face, add(self.n[a], self.n[b], self.n[c])) < 0
        self.slots.setdefault(slot, []).extend((a, c, b) if flip else (a, b, c))


def perp(d):
    return norm(cross(d, (0, 0, 1) if abs(d[2]) < 0.9 else (1, 0, 0)))


def tube(b, slot, pts, radii, sides, repeat, wind0, wind1, phase, ao, closed=False):
    count, first, along = len(pts), len(b.p), 0.0
    x = perp(norm(sub(pts[1], pts[0])))
    for i in range(count):
        prev = pts[i - 1] if i > 0 else (pts[count - 2] if closed else pts[0])
        nxt = pts[i + 1] if i < count - 1 else (pts[1] if closed else pts[count - 1])
        d = norm(sub(nxt, prev))
        x = norm(sub(x, mul(d, dot(x, d))))
        y = cross(d, x)
        if i > 0:
            along += math.dist(pts[i], pts[i - 1])
        w = wind0 + (wind1 - wind0) * i / (count - 1)
        for s in range(sides + 1):
            a = 2 * math.pi * s / sides
            o = add(mul(x, math.cos(a)), mul(y, math.sin(a)))
            b.add(add(pts[i], mul(o, radii[i])), o, d, (repeat * s / sides, along), (w, phase, ao))
    for i in range(count - 1):
        for s in range(sides):
            a = first + i * (sides + 1) + s
            c = a + sides + 1
            b.tri(slot, a, a + 1, c)
            b.tri(slot, a + 1, c + 1, c)


def disc(b, c, n, r, sides, jag, rnd):
    x = perp(n)
    y = cross(n, x)
    col = (0.0, rnd.random(), 1.0)
    mid = b.add(c, n, x, (0.5, 0.5), col)
    for s in range(sides + 1):
        a = 2 * math.pi * s / sides
        o = add(mul(x, math.cos(a)), mul(y, math.sin(a)))
        up = rnd.uniform(-jag, jag) if s % sides else 0.0
        b.add(add(c, mul(o, r), mul(n, up)), n, x, (0.5 + 0.5 * math.cos(a), 0.5 + 0.5 * math.sin(a)), col)
    for s in range(sides):
        b.tri("Wood", mid, mid + 1 + s, mid + 2 + s)


def card(b, base, direction, side, width, length, droop, segs, centre, wind, phase, ao):
    d = norm(direction)
    s = norm(sub(side, mul(d, dot(side, d))))
    flat = cross(s, d)
    n0 = mul(flat, -1) if flat[2] < 0 else flat
    first = len(b.p)
    for i in range(segs + 1):
        t = i / segs
        p = add(base, mul(d, length * t), (0, 0, -droop * length * t * t))
        n = norm(add(mul(n0, 0.6), mul(norm(sub(p, centre)), 0.8)))
        c = (min(1.0, wind * (0.6 + 0.4 * t)), phase, ao + (1 - ao) * 0.4 * t)
        b.add(add(p, mul(s, -width * 0.5)), n, s, (0.0, t), c)
        b.add(add(p, mul(s, width * 0.5)), n, s, (1.0, t), c)
    for i in range(segs):
        a = first + i * 2
        b.tri("Foliage", a, a + 1, a + 2)
        b.tri("Foliage", a + 1, a + 3, a + 2)


def trunk(b, rnd, height, r0, top, power, roots, line, sides=14, rings=14):
    pts, rad = [], []
    if roots:
        pts += [(0, 0, -0.55), (0, 0, -0.25), (0, 0, -0.02), (0, 0, 0.12), (0, 0, 0.35)]
        rad += [r0 * 0.5, r0 * 2.0, r0 * 1.75, r0 * 1.35, r0 * 1.12]
    else:
        pts.append((0, 0, 0.32))
        rad.append(r0 * 1.12)
    for i in range(1, rings + 1):
        z = 0.6 + (height - 0.6) * i / rings
        pts.append(line(z))
        rad.append(max(top, r0 * (1 - z / (height * 1.02)) ** power))
    tube(b, "Bark", pts, rad, sides, 2.0, 0.0, 0.25, 0.0, 0.9)
    if not roots:
        disc(b, pts[0], (0, 0, -1), rad[0], sides, 0.03, rnd)
    else:
        for i in range(5):
            a = 2 * math.pi * (i + rnd.uniform(-0.3, 0.3)) / 5
            o = (math.cos(a), math.sin(a), 0)
            length = rnd.uniform(0.6, 1.2)
            tube(b, "Bark", [add(mul(o, r0 * 0.8), (0, 0, 0.02)), add(mul(o, r0 + length * 0.45), (0, 0, -0.12)),
                             add(mul(o, r0 + length), (0, 0, -0.45))], [r0 * 0.55, r0 * 0.32, r0 * 0.08], 5, 1.0, 0, 0, 0, 0.7)


def pine(seed, roots):
    rnd = random.Random(seed)
    h = rnd.uniform(11, 14)
    r0 = h * 0.0125
    reach, start = h * 0.18, h * 0.22

    def line(z):
        k = 0.1 * (z / h) ** 2 + 0.05 * math.sin(z / h * 7)
        return (k, k * 0.5, z)

    b = Buf()
    trunk(b, rnd, h, r0, 0.012, 0.85, roots, line)
    z = start
    while z < h - 0.25:
        t = (z - start) / (h - start)
        count = 4 + rnd.randrange(3)
        turn = rnd.uniform(0, 6.28)
        for k in range(count):
            a = turn + 6.283 * (k + rnd.uniform(-0.25, 0.25)) / count
            shape = (1 - t) ** 0.75 * min(1.0, 0.65 + 2 * t)
            length = max(0.25, reach * shape * rnd.uniform(0.75, 1.15))
            rise = -0.25 + t + rnd.uniform(-0.12, 0.12)
            phase, dz = rnd.random(), rnd.uniform(-0.12, 0.12)
            radial = (math.cos(a), math.sin(a), 0)
            d = norm(add(radial, (0, 0, rise)))
            side = cross((0, 0, 1), radial)
            p0, centre = line(z + dz), line(max(0, z - 0.6))

            def at(s):
                return add(p0, mul(d, length * s), (0, 0, -0.16 * length * s * s))

            br = max(0.008, r0 * 0.16 * length / reach)
            tube(b, "Bark", [at(0), at(0.5), at(0.92)], [br, br * 0.6, 0.004], 4, 1.0, 0.05, 0.5, phase, 0.55)
            steps = max(2, min(7, round(length / 0.34)))
            for s in range(steps):
                sp = 0.18 + 0.77 * s / (steps - 1)
                ln = (0.75 - 0.35 * sp) * max(0.55, min(1.15, length / 1.5))
                tilt = 0.25 * math.sin(phase * 40 + s * 2.1)
                for hand in (-1, 1):
                    cd = add(mul(d, 0.75), mul(side, 0.8 * hand), (0, 0, 0.1))
                    cs = add(cross((0, 0, 1), cd), (0, 0, tilt))
                    card(b, at(sp), cd, cs, ln * 0.55, ln, 0.22, 2, centre, 0.3 + 0.6 * sp, phase, 0.35 + 0.5 * sp)
            card(b, at(0.8), d, side, 0.34, 0.2 * length + 0.28, 0.15, 1, centre, 0.95, phase, 0.9)
        z += (0.55 - 0.25 * t) * (h / 14)
    tip = line(h - 0.45)
    for side in ((1, 0, 0), (0, 1, 0)):
        card(b, tip, (0, 0, 1), side, 0.4, 0.75, 0.0, 1, add(tip, (0, 0, -1)), 1.0, 0.5, 0.9)
    return b


def birch(seed, roots):
    rnd = random.Random(seed)
    h = rnd.uniform(9, 11)
    r0 = h * 0.011
    reach, start = h * 0.23, h * 0.3

    def line(z):
        k = 0.5 * (z / h) ** 2 + 0.1 * math.sin(z / h * 6)
        return (-k * 0.3, k, z)

    b = Buf()
    trunk(b, rnd, h * 0.96, r0, 0.012, 0.75, roots, line)
    for i in range(34):
        t = i / 33
        z = start + (h * 0.95 - start) * t
        a = 2.4 * i + rnd.uniform(-0.4, 0.4)
        length = reach * math.sqrt(max(0.05, 1 - ((t - 0.35) / 0.72) ** 2)) * rnd.uniform(0.8, 1.2)
        rise, phase = rnd.uniform(0.7, 1.3), rnd.random()
        radial = (math.cos(a), math.sin(a), 0)
        d = norm(add(radial, (0, 0, rise)))
        side = cross((0, 0, 1), radial)
        p0, centre = line(z), line(start + (h - start) * 0.45)

        def at(s):
            return add(p0, mul(d, length * 1.2 * s), (0, 0, -0.35 * length * s ** 3))

        br = max(0.008, r0 * 0.26 * (1 - 0.6 * t))
        tube(b, "Bark", [at(0), at(0.35), at(0.7), at(1)], [br, br * 0.65, br * 0.35, 0.003], 5, 1.0, 0.05, 0.7, phase, 0.6)
        for c in range(7):
            s = 0.3 + 0.7 * c / 6
            ang, size, roll = rnd.uniform(0, 6.28), rnd.uniform(0.65, 1.0), rnd.uniform(-0.6, 0.6)
            k = size * 0.8
            hang = add(mul(side, math.cos(ang)), mul(radial, math.sin(ang)), (0, 0, roll - 0.35))
            s1 = add(cross((0, 0, 1), hang), (0, 0, roll))
            ao = 0.4 + 0.55 * s
            card(b, at(s), hang, s1, k * 0.85, k, 0.35, 2, centre, 0.4 + 0.6 * s, phase, ao)
            card(b, at(s), add(hang, mul(d, 0.8)), add(cross(hang, s1), mul(s1, 0.3)), k * 0.8, k * 0.95, 0.3, 1,
                 centre, 0.4 + 0.6 * s, phase, ao)
    return b


def stump(seed):
    rnd = random.Random(seed)
    b = Buf()
    r = 0.22
    tube(b, "Bark", [(0, 0, -0.4), (0, 0, -0.02), (0, 0, 0.12), (0, 0, 0.3)], [1.9 * r, 1.7 * r, 1.3 * r, 1.12 * r], 24,
         2.0, 0, 0, 0, 0.8)
    disc(b, (0, 0, 0.3), (0, 0, 1), 1.12 * r, 24, 0.02, rnd)
    return b


def rock(seed, n=40):
    rnd = random.Random(seed)
    planes = []
    for _ in range(13):
        nn = norm((rnd.gauss(0, 1), rnd.gauss(0, 1), rnd.gauss(0, 1)))
        planes.append((nn, rnd.uniform(0.62, 0.95)))

    def radius(d):
        r = 1.0
        for nn, w in planes:
            k = dot(d, nn)
            if k > 0.01:
                r = min(r, w / k)
        q = unreal.Vector(*mul(d, 2.3))
        wob = (unreal.MathLibrary.perlin_noise1d(q.x + q.y * 3.1 + q.z * 7.7) * 0.03
               + unreal.MathLibrary.perlin_noise1d(q.x * 5.3 - q.y * 2.9 + q.z * 3.3) * 0.015)
        return r + wob

    b = Buf()
    for face in range(6):
        first = len(b.p)
        sg = 1.0 if face & 1 else -1.0

        def on_cube(u, v):
            x, y = math.tan((u - 0.5) * math.pi / 2), math.tan((v - 0.5) * math.pi / 2)
            d = [(sg, x, y), (x, sg, y), (x, y, sg)][face // 2]
            d = norm(d)
            return mul(d, radius(d))

        for j in range(n + 1):
            for i in range(n + 1):
                u, v, e = i / n, j / n, 0.35 / n
                p = on_cube(u, v)
                du = sub(on_cube(u + e, v), on_cube(u - e, v))
                dv = sub(on_cube(u, v + e), on_cube(u, v - e))
                nn = norm(cross(du, dv))
                if dot(nn, p) < 0:
                    nn = mul(nn, -1)
                cav = max(0.0, min(1.0, (math.sqrt(dot(p, p)) - 0.55) / 0.45))
                b.add(p, nn, norm(du), (u, v), (cav, 0.5 + 0.5 * nn[2], 1.0))
        for j in range(n):
            for i in range(n):
                a = first + j * (n + 1) + i
                c = a + n + 1
                b.tri("Rock", a, a + 1, c)
                b.tri("Rock", a + 1, c + 1, c)
    return b


def chain_link():
    wire, half, bow, arc = 0.011, 0.05 + 0.011, 0.022, 10
    pts = []
    for end in range(2):
        sg = -1.0 if end else 1.0
        for i in range(arc + 1):
            a = math.pi * (i / arc - 0.5)
            pts.append((sg * (half - bow + bow * math.cos(a)), sg * bow * math.sin(a), 0.0))
    pts.append(pts[0])
    b = Buf()
    tube(b, "Chain", pts, [wire] * len(pts), 14, 1.0, 0, 0, 0, 1.0, True)
    return b


# ------------------------------------------------------------------ scene
def actors():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def spawn(cls, loc=(0, 0, 0), rot=(0, 0, 0)):
    a = actors().spawn_actor_from_class(cls, V(*loc), unreal.Rotator(roll=rot[0], pitch=rot[1], yaw=rot[2]))
    if not a:
        fail("cannot spawn " + str(cls))
    return a


def add_component(actor, cls):
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    root = sds.k2_gather_subobject_data_for_instance(actor)[0]
    params = unreal.AddNewSubobjectParams(parent_handle=root, new_class=cls, blueprint_context=None)
    handle, why = sds.add_new_subobject(params)
    bfl = unreal.SubobjectDataBlueprintFunctionLibrary
    obj = bfl.get_associated_object(bfl.get_data(handle))
    if not obj:
        fail("cannot add %s: %s" % (cls, why))
    return obj


def place(buf, mats, loc, scale=1.0, yaw=0.0, pitch=0.0, roll=0.0):
    """One ProceduralMeshComponent actor; buf is in metres, loc in cm."""
    actor = spawn(unreal.Actor)
    pmc = add_component(actor, unreal.ProceduralMeshComponent)
    for section, (slot, idx) in enumerate(buf.slots.items()):
        used = {}
        for i in idx:
            used.setdefault(i, len(used))
        verts = list(used)
        pmc.create_mesh_section_linear_color(
            section, [V(*mul(buf.p[i], 100)) for i in verts], [used[i] for i in idx],
            [V(*buf.n[i]) for i in verts], [unreal.Vector2D(*buf.uv[i]) for i in verts], [], [], [],
            [unreal.LinearColor(*buf.c[i], 1.0) for i in verts],
            [unreal.ProcMeshTangent(V(*buf.t[i]), False) for i in verts], False, False)
        pmc.set_material(section, mats[slot])
    pmc.set_world_scale3d(V(scale, scale, scale))
    pmc.set_world_location_and_rotation(V(*loc), unreal.Rotator(roll=roll, pitch=pitch, yaw=yaw), False, False)
    return actor


def ground_material():
    path = "/Game/TerraShots/M_Ground"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        return unreal.load_asset(path)
    mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset("M_Ground", "/Game/TerraShots", unreal.Material,
                                                                  unreal.MaterialFactoryNew())
    g = Graph(mat)
    n = g.custom("ground", lib["LIB"] + """
float2 uv = WP.xy / 260.0;
float3 m = L.S(TNoise, WP.xy / 2100.0).rgb;
ONrm = L.Nrm(TN, uv);
return L.S(TC, uv).rgb * lerp(0.6, 1.15, m.r);
""", [("WP", g.node("WorldPosition")), ("TC", g.tex("dirt_color")), ("TN", g.tex("dirt_normal")),
      ("TNoise", g.tex("/Game/Terra/Props/T_Noise"))], 3, [("ONrm", 3)])
    lib["out"](n, "", MP.MP_BASE_COLOR)
    lib["out"](n, "ONrm", MP.MP_NORMAL)
    lib["out"](g.node("Constant", r=0.9), "", MP.MP_ROUGHNESS)
    lib["finish"](mat)
    return mat


def build_scene():
    unreal.EditorLoadingAndSavingUtils.new_blank_map(False)
    sun = spawn(unreal.DirectionalLight, (0, 0, 2000), (0, -38, 55))
    sc = sun.light_component
    sc.set_mobility(unreal.ComponentMobility.MOVABLE)
    sc.set_editor_property("intensity", 8.0)
    sc.set_editor_property("atmosphere_sun_light", True)
    spawn(unreal.SkyAtmosphere)
    sky = spawn(unreal.SkyLight, (0, 0, 500))
    kc = sky.light_component
    kc.set_mobility(unreal.ComponentMobility.MOVABLE)
    kc.set_editor_property("real_time_capture", True)
    ground = actors().spawn_actor_from_object(unreal.load_asset("/Engine/BasicShapes/Plane"), V(0, 0, -2))
    ground.static_mesh_component.set_material(0, ground_material())
    ground.set_actor_scale3d(V(600, 600, 1))

    m = {n: unreal.load_asset("/Game/Terra/Props/" + n) for n in NAMES}
    for name, mat in m.items():
        if not mat:
            fail("missing material %s (run build_props.py)" % name)
    pine_m = {"Bark": m["M_BarkPine"], "Foliage": m["M_Needles"], "Wood": m["M_WoodCut"]}
    birch_m = {"Bark": m["M_BarkBirch"], "Foliage": m["M_Leaves"], "Wood": m["M_WoodCut"]}

    # pines around x=0, birches around x=40 m, rocks at x=-30 m, stumps and chain near y=-20 m
    place(pine(3, True), pine_m, (0, 0, 0))
    place(pine(8, True), pine_m, (-150, 650, 0), 0.9, 80)
    place(pine(12, True), pine_m, (500, 500, 0), 0.8, 200)
    place(birch(5, True), birch_m, (4000, 0, 0))
    place(birch(9, True), birch_m, (3700, 600, 0), 0.85, 130)
    place(stump(2), pine_m, (0, -2000, 0))
    place(stump(4), birch_m, (80, -1970, 0), 0.8, 40)
    r = rock(21)
    place(r, {"Rock": m["M_Rock"]}, (-3000, 0, 55), 0.9)
    place(rock(5), {"Rock": m["M_Rock"]}, (-3170, 160, 25), 0.45, 70)
    place(rock(9, 20), {"Rock": m["M_Rock"]}, (-2870, -130, 10), 0.22, 30)
    link = chain_link()
    for i in range(9):
        place(link, {"Chain": m["M_Chain"]}, (2000 + i * 10.0, -2000, 4.0 + (i % 2) * 0.4), 1.0, 0, 0, 90 if i % 2 else 0)

    # instanced permutation of every material: must compile and look the same
    holder = spawn(unreal.Actor, (-2000, -2000, 0))
    for i, name in enumerate(NAMES):
        ism = add_component(holder, unreal.InstancedStaticMeshComponent)
        ism.set_static_mesh(unreal.load_asset("/Engine/BasicShapes/Sphere" if i % 2 == 0 else "/Engine/BasicShapes/Cube"))
        ism.set_material(0, m[name])
        for k in range(2):
            ism.add_instance(unreal.Transform(V(-2000 + i * 130, -2000 + k * 130, 55), unreal.Rotator(0, 0, k * 30),
                                              V(1, 1, 1)), True)
    return m


# name: (camera position cm, look-at cm, fov)
SHOTS = {
    "pine_far": ((-1500, -1300, 450), (0, 200, 550), 55),
    "pine_mid": ((-270, -250, 330), (20, 0, 380), 55),
    "pine_bark": ((-85, -75, 140), (0, 0, 135), 40),
    "pine_bark_high": ((-120, -110, 620), (5, 3, 620), 40),
    "pine_needles": ((-230, -140, 385), (-90, -20, 355), 40),
    "pine_crown": ((-320, -220, 620), (0, 0, 640), 50),
    "birch_far": ((2700, -1100, 400), (4000, 100, 500), 55),
    "birch_bark": ((3920, -90, 130), (4000, 0, 115), 45),
    "birch_bark_high": ((3890, -120, 330), (4000, 5, 320), 40),
    "birch_leaves": ((3760, -200, 430), (3880, -40, 420), 40),
    "stump_close": ((-45, -2075, 115), (5, -2000, 28), 45),
    "stump_far": ((-260, -2330, 230), (40, -1990, 10), 40),
    "rock_far": ((-3500, -560, 260), (-3010, 20, 40), 40),
    "rock_close": ((-3155, -150, 120), (-3040, -30, 75), 40),
    "chain_close": ((2028, -2031, 30), (2042, -2000, 3), 36),
    "chain_far": ((1960, -2110, 90), (2040, -2000, 0), 40),
    "instanced": ((-1610, -2650, 420), (-1610, -1940, 30), 55),
}


def capture_shots(world):
    os.makedirs(OUT, exist_ok=True)
    only = [s for s in os.environ.get("TERRA_ONLY", "").split(",") if s]
    rt = unreal.RenderingLibrary.create_render_target2d(world, 1600, 1000, unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB)
    cam = spawn(unreal.SceneCapture2D)
    cc = cam.capture_component2d
    cc.set_editor_property("texture_target", rt)
    cc.set_editor_property("capture_source", unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
    cc.set_editor_property("capture_every_frame", False)
    cc.set_editor_property("capture_on_movement", False)
    cc.set_editor_property("always_persist_rendering_state", True)
    pp = cc.get_editor_property("post_process_settings")
    for key, value in (("auto_exposure_method", unreal.AutoExposureMethod.AEM_MANUAL),
                       ("auto_exposure_apply_physical_camera_exposure", False),
                       ("auto_exposure_bias", float(os.environ.get("TERRA_EV", "-1.0"))),
                       ("motion_blur_amount", 0.0), ("vignette_intensity", 0.0)):
        pp.set_editor_property("override_" + key, True)
        pp.set_editor_property(key, value)
    cc.set_editor_property("post_process_settings", pp)
    done = 0
    for name, (pos, at, fov) in SHOTS.items():
        if only and not any(name.startswith(o) for o in only):
            continue
        cam.set_actor_location_and_rotation(V(*pos), unreal.MathLibrary.find_look_at_rotation(V(*pos), V(*at)), False, False)
        cc.set_editor_property("fov_angle", float(fov))
        for _ in range(24):  # lets Lumen, the sky light and TSR converge
            cc.capture_scene()
        unreal.RenderingLibrary.export_render_target(world, rt, OUT, name + ".png")
        if not os.path.isfile(os.path.join(OUT, name + ".png")):
            fail("no screenshot " + name)
        done += 1
    unreal.log("TERRA_ASSETS shots: %d written to %s" % (done, OUT))


def statistics(mats):
    for name, mat in mats.items():
        s = MEL.get_statistics(mat)
        ps, vs = s.num_pixel_shader_instructions, s.num_vertex_shader_instructions
        unreal.log_warning("TERRA_ASSETS stats %s: PS %d, VS %d, samplers %d, PS texture samples %d" %
                           (name, ps, vs, s.num_samplers, s.num_pixel_texture_samples))
        if ps <= 0:
            fail(name + " did not compile (see the shader errors above)")


def main():
    mats = build_scene()
    statistics(mats)
    capture_shots(unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world())


main()
