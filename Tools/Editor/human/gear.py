# Hard hat, cap, motocross helmet and glasses shaped on each person's own head. Imported by people.py.
# Head mesh space: cm, faces +Y, X sideways, Z up. Each piece becomes a static mesh held by the head bone.
import math, unreal

DIR = "/Game/Terra/Character/Human"
eal = unreal.EditorAssetLibrary
lib = unreal.MaterialEditingLibrary
MP = unreal.MaterialProperty
SEG = 48


def material(name, color, rough, translucent=0.0):
    path = DIR + "/" + name
    if eal.does_asset_exist(path):
        return unreal.load_asset(path)
    m = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, DIR, unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("two_sided", True)
    if translucent:
        m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
        m.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    node = lambda cls: lib.create_material_expression(m, getattr(unreal, "MaterialExpression" + cls), -400, 0)
    c = node("VectorParameter")
    c.set_editor_property("parameter_name", "Color")
    c.set_editor_property("default_value", unreal.LinearColor(*color, 1.0))
    lib.connect_material_property(c, "", MP.MP_BASE_COLOR)
    for value, prop in ((rough, MP.MP_ROUGHNESS), (translucent, MP.MP_OPACITY)):
        if prop == MP.MP_OPACITY and not translucent:
            continue
        s = node("ScalarParameter")
        s.set_editor_property("parameter_name", "Rough" if prop == MP.MP_ROUGHNESS else "Opacity")
        s.set_editor_property("default_value", value)
        lib.connect_material_property(s, "", prop)
    lib.recompile_material(m)
    eal.save_loaded_asset(m, False)
    return m


class Head:
    def __init__(self, skin, eyes):
        """skin, eyes: lists of (x, y, z)."""
        self.pts = skin
        self.top = max(p[2] for p in skin)
        self.eye_z = sum(p[2] for p in eyes) / len(eyes)
        right = [p for p in eyes if p[0] > 0]
        self.eye_x = sum(p[0] for p in right) / len(right)
        self.eye_front = max(p[1] for p in eyes)
        upper = [p for p in skin if p[2] > self.eye_z + 3]
        self.cy = (max(p[1] for p in upper) + min(p[1] for p in upper)) * 0.5
        self.chin_z = self.eye_z - 11.8
        self.chin_y = max(p[1] for p in skin if abs(p[0]) < 1.5 and self.chin_z - 0.5 < p[2] < self.chin_z + 2.0)
        self.cache = {}

    def ring(self, z):
        """Largest distance from the head axis at height z, for SEG directions (0 = front, then towards +X)."""
        key = round(z * 2)
        if key not in self.cache:
            r = [0.0] * SEG
            for p in self.pts:
                if abs(p[2] - z) < 0.9:
                    a = int(round(math.atan2(p[0], p[1] - self.cy) / (2 * math.pi) * SEG)) % SEG
                    r[a] = max(r[a], math.hypot(p[0], p[1] - self.cy))
            if max(r) > 0:
                for i in range(SEG):
                    k = 1
                    while r[i] == 0.0:
                        r[i] = max(r[(i + k) % SEG], r[(i - k) % SEG])
                        k += 1
                s = [max(r[i], (r[i - 1] + r[i] * 2 + r[(i + 1) % SEG]) * 0.25) for i in range(SEG)]
                r = [(s[i - 1] + s[i] * 2 + s[(i + 1) % SEG]) * 0.25 for i in range(SEG)]
            self.cache[key] = r
        return self.cache[key]

    def at(self, a, r, z):
        t = a / SEG * 2 * math.pi
        return (math.sin(t) * r, self.cy + math.cos(t) * r, z)


class Mesh:
    def __init__(self):
        self.parts = {}

    def part(self, slot):
        return self.parts.setdefault(slot, ([], []))

    def grid(self, slot, rows, closed=True):
        """rows of equally long point lists."""
        pos, tri = self.part(slot)
        base, n = len(pos), len(rows[0])
        for row in rows:
            pos.extend(row)
        for j in range(len(rows) - 1):
            for i in range(n if closed else n - 1):
                a, b = base + j * n + i, base + j * n + (i + 1) % n
                c, d = a + n, b + n
                tri.extend(((a, c, b), (b, c, d)))

    def tube(self, slot, points, radius, sides=6):
        rows = []
        for k, p in enumerate(points):
            q0, q1 = points[max(k - 1, 0)], points[min(k + 1, len(points) - 1)]
            d = [q1[i] - q0[i] for i in range(3)]
            l = math.sqrt(sum(v * v for v in d)) or 1.0
            d = [v / l for v in d]
            up = (0.0, 0.0, 1.0) if abs(d[2]) < 0.9 else (1.0, 0.0, 0.0)
            u = (d[1] * up[2] - d[2] * up[1], d[2] * up[0] - d[0] * up[2], d[0] * up[1] - d[1] * up[0])
            l = math.sqrt(sum(v * v for v in u)) or 1.0
            u = [v / l for v in u]
            w = (d[1] * u[2] - d[2] * u[1], d[2] * u[0] - d[0] * u[2], d[0] * u[1] - d[1] * u[0])
            rows.append([tuple(p[i] + radius * (u[i] * math.cos(s * 2 * math.pi / sides) + w[i] * math.sin(s * 2 * math.pi / sides))
                               for i in range(3)) for s in range(sides)])
        self.grid(slot, rows)

    def save(self, name, materials):
        dm = unreal.DynamicMesh()
        for slot in range(len(materials)):
            pos, tri = self.part(slot)
            buf = unreal.GeometryScriptSimpleMeshBuffers()
            buf.set_editor_property("vertices", [unreal.Vector(*p) for p in pos])
            buf.set_editor_property("triangles", [unreal.IntVector(*t) for t in tri])
            buf.set_editor_property("uv0", [unreal.Vector2D(p[0] * 0.05, p[2] * 0.05) for p in pos])
            unreal.GeometryScript_MeshEdits.append_buffers_to_mesh(dm, buf, slot)
        unreal.GeometryScript_Normals.compute_split_normals(dm, unreal.GeometryScriptSplitNormalsOptions(), unreal.GeometryScriptCalculateNormalsOptions())
        path = DIR + "/" + name
        if eal.does_asset_exist(path):
            eal.delete_asset(path)
        opts = unreal.GeometryScriptCreateNewStaticMeshAssetOptions()
        opts.set_editor_property("enable_recompute_normals", False)
        opts.set_editor_property("enable_collision", False)
        unreal.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(dm, path, opts)
        made = unreal.load_asset(path)
        slots = [unreal.StaticMaterial(material_interface=m, material_slot_name="s%d" % i) for i, m in enumerate(materials)]
        made.set_editor_property("static_materials", slots)
        eal.save_loaded_asset(made, False)


def brim(head):
    """Height of the hat's lower edge along the head: z = base + slope * y. Higher in front."""
    front, back = head.eye_z + 5.6, head.eye_z + 2.4
    ring = head.ring(head.eye_z + 4)
    y0, y1 = head.cy - ring[SEG // 2], head.cy + ring[0]
    slope = (front - back) / (y1 - y0)
    return back - slope * y0, slope


def dome(head, m, slot, gap, over, base, slope, levels=12):
    """A shell from the brim line to just above the crown; returns the lower ring."""
    ztop = head.top + over
    at_brim = []
    for a in range(SEG):
        y = head.cy + math.cos(a / SEG * 2 * math.pi) * head.ring(head.eye_z + 4)[a]
        at_brim.append(base + slope * y)
    widest = [max(head.ring(at_brim[a] + d)[a] for d in (0.0, 1.5, 3.0)) + gap for a in range(SEG)]
    widest = [(widest[a - 2] + widest[a - 1] * 2 + widest[a] * 3 + widest[(a + 1) % SEG] * 2 + widest[(a + 2) % SEG]) / 9 for a in range(SEG)]
    rows = []
    for j in range(levels + 1):
        t = j / levels * math.pi / 2
        row = []
        for a in range(SEG):
            z = at_brim[a] + (ztop - at_brim[a]) * math.sin(t)
            r = widest[a] * max(math.cos(t), 0.0) ** 0.62
            if z < head.top - 0.3:
                r = max(r, head.ring(z)[a] + gap * 0.6)
            row.append(head.at(a, r, z))
        rows.append(row)
    m.grid(slot, rows)
    return rows


def strap(head, m, slot, start):
    """From both sides of the shell, in front of the ears, to under the chin."""
    for side in (1, -1):
        a0 = SEG * 0.27
        pts = [start[int(a0) if side > 0 else SEG - int(a0)]]
        for k in range(1, 9):
            f = k / 9.0
            z = head.eye_z + 2.0 - (head.eye_z + 2.0 - head.chin_z) * f
            a = a0 * (1.0 - 0.45 * f)
            i = int(round(a)) if side > 0 else SEG - int(round(a))
            ring = head.ring(z)
            pts.append(head.at(side * a, ring[i % SEG] + 0.35, z))
        pts.append((side * 1.8, head.chin_y - 1.2, head.chin_z - 0.9))
        pts.append((0.0, head.chin_y - 1.0, head.chin_z - 1.0))
        m.tube(slot, pts, 0.32)


def hard_hat(head, mats):
    base, slope = brim(head)
    m = Mesh()
    rows = dome(head, m, 0, 1.25, 2.6, base, slope)
    low = rows[0]
    edge = []
    for a, p in enumerate(low):
        t = a / SEG * 2 * math.pi
        out = 1.3 + 1.9 * max(math.cos(t), 0.0) ** 2
        edge.append((p[0] + math.sin(t) * out, p[1] + math.cos(t) * out, p[2] - 0.45))
    m.grid(0, [edge, low])
    m.grid(0, [[(p[0], p[1], p[2] - 0.35) for p in low], [(p[0], p[1], p[2] - 0.35) for p in edge], edge])
    # The ridge along the crown, lying on the shell from front to back.
    ridge = [rows[j][0] for j in range(2, len(rows))] + [rows[j][SEG // 2] for j in range(len(rows) - 2, 1, -1)]
    m.tube(0, [(p[0], p[1], p[2] - 0.1) for p in ridge], 0.6, 8)
    strap(head, m, 1, low)
    m.save(mats["who"] + "_Gear1", [mats["shell"], mats["trim"]])
    return base, slope


def cap(head, mats):
    """A work cap: a soft six panel crown, lower at the back than a hard hat, and a long curved peak."""
    front, back = head.eye_z + 5.4, head.eye_z + 0.8
    ring = head.ring(head.eye_z + 4)
    y0, y1 = head.cy - ring[SEG // 2], head.cy + ring[0]
    slope = (front - back) / (y1 - y0)
    m = Mesh()
    rows = dome(head, m, 0, 0.4, 1.3, back - slope * y0, slope)
    low = rows[0]
    # Seams between the panels and the button where they meet.
    for k in range(6):
        a = int(round(SEG * (k + 0.5) / 6.0))
        m.tube(1, [(r[a][0] * 1.004, r[a][1], r[a][2] + 0.05) for r in rows[:-1]] + [rows[-1][a]], 0.09, 4)
    top = rows[-1][0][2]
    m.tube(0, [(0.0, head.cy, top - 0.3), (0.0, head.cy, top + 0.55)], 0.75, 8)
    # The peak: rounded in outline, bent down at the sides, with some thickness.
    half = SEG // 7
    inner = [low[a % SEG] for a in range(-half, half + 1)]
    sheets = []
    for f in (0.0, 0.34, 0.67, 1.0):
        line = []
        for k, p in enumerate(inner):
            u = (k - half) / float(half)
            reach = 8.6 * max(1.0 - u * u, 0.0) ** 0.42
            line.append((p[0] * (1.0 + 0.10 * f), p[1] + reach * f, p[2] + 0.1 - 1.1 * f * f - 1.9 * u * u * f))
        sheets.append(line)
    under = [[(p[0], p[1], p[2] - 0.35) for p in line] for line in sheets]
    m.grid(0, sheets, closed=False)
    m.grid(1, under[::-1], closed=False)
    m.tube(0, sheets[-1], 0.28)
    m.tube(1, [(p[0], p[1], p[2] - 0.05) for p in low] + [low[0]], 0.2)
    m.save(mats["who"] + "_Gear2", [mats["shell"], mats["trim"]])


def motocross(head, mats):
    """A full face helmet: rounded shell, chin bar that juts forward with air slots, a long raised peak and goggles
    in the opening."""
    m = Mesh()
    ez = head.eye_z
    ztop = head.top + 3.0
    side = max(max(head.ring(ez + 2)), max(head.ring(ez + 5))) + 1.6
    deep = max(head.ring(ez + 3)[0], head.ring(ez + 3)[SEG // 2]) + 2.0
    zs = [ez - 12.5 + 1.5 * k for k in range(7)]  # up to ez - 3.5
    zs += [ez - 3.5 + 1.5 * k for k in range(1, 6)]  # the opening, up to ez + 4
    zs += [ez + 4.0 + (ztop - ez - 4.0) * math.sin(k / 10.0 * math.pi / 2) for k in range(1, 11)]

    def radius(a, z):
        t = a / SEG * 2 * math.pi
        r = 1.0 / math.sqrt((math.cos(t) / deep) ** 2 + (math.sin(t) / side) ** 2)
        front = max(math.cos(t), 0.0)
        if z > ez + 4:
            f = min((z - ez - 4) / (ztop - ez - 4), 1.0)
            r *= max(1.0 - f * f, 0.0) ** 0.5
            if z < head.top:
                r = max(r, head.ring(z)[a % SEG] + 1.0)
        elif z < ez - 3.5:
            f = min((ez - 3.5 - z) / 9.0, 1.0)
            r = r * (1.0 - 0.36 * f ** 1.5 * (1 - front) - 0.08 * f * f) + 4.2 * front ** 6 * math.sin(min(f * 1.3, 1.0) * math.pi * 0.8)
        return r

    rows = [[head.at(a, radius(a, z), z) for a in range(SEG)] for z in zs]
    pos, tri = m.part(0)
    base = len(pos)
    for row in rows:
        pos.extend(row)
    wide = 11
    for j in range(len(zs) - 1):
        for i in range(SEG):
            column = min(i, SEG - 1 - i)  # 0 at the middle of the face
            if (6 <= j < 11 and column < wide) or (zs[j] < ez - 8.0 and column > 15):
                continue
            a, b = base + j * SEG + i, base + j * SEG + (i + 1) % SEG
            tri.extend(((a, a + SEG, b), (b, a + SEG, b + SEG)))
    for j in (6, 11):
        m.tube(1, [rows[j][a % SEG] for a in range(-wide, wide + 1)], 0.55)
    for a in (-wide, wide):
        m.tube(1, [rows[j][a % SEG] for j in range(6, 12)], 0.55)
    for z, w in ((ez - 6.0, 4), (ez - 7.5, 3), (ez - 9.0, 2)):  # air slots in the chin bar
        m.tube(1, [head.at(a, radius(a % SEG, z) + 0.15, z) for a in range(-w, w + 1)], 0.28, 5)
    # Goggles: frame, lens and the elastic round the shell.
    gw = wide - 2
    def goggle(a, z):
        u = a / float(gw)
        return head.at(a, radius(a % SEG, ez + 1.0) - 0.15 - 0.5 * u * u, z)
    upper = [goggle(a, ez + 2.9 - 1.0 * (a / float(gw)) ** 4) for a in range(-gw, gw + 1)]
    lower = [goggle(a, ez - 2.2 + 1.0 * (a / float(gw)) ** 4 + 1.3 * max(0.0, 1 - abs(a) / 2.0)) for a in range(-gw, gw + 1)]
    m.grid(2, [upper, lower], closed=False)
    m.tube(1, upper + lower[::-1] + [upper[0]], 0.42)
    for dz in (-0.45, 0.0, 0.45):
        m.tube(1, [head.at(a, radius(a % SEG, ez + 0.4) + 0.2, ez + 0.4 + dz) for a in range(wide, SEG - wide + 1)], 0.3, 5)
    # The peak stands clear of the shell above the goggles and points forward and up.
    sheets = []
    for d, z, w in ((0.0, ez + 6.4, 9), (3.2, ez + 8.0, 8), (6.4, ez + 9.0, 7), (9.0, ez + 9.6, 5)):
        sheets.append([head.at(k * w / 8.0, radius(int(round(k * w / 8.0)) % SEG, ez + 6.4) + d * (1 - 0.3 * (k / 8.0) ** 2), z - 0.5 * (k / 8.0) ** 2)
                       for k in range(-8, 9)])
    under = [[(p[0], p[1], p[2] - 0.45) for p in line] for line in sheets]
    m.grid(0, sheets, closed=False)
    m.grid(1, under[::-1], closed=False)
    m.tube(1, sheets[-1], 0.3)
    for i in (0, -1):
        m.tube(0, [line[i] for line in sheets], 0.35)
    m.save(mats["who"] + "_Gear3", [mats["shell"], mats["trim"], mats["lens"]])

def glasses(head, mats):
    m = Mesh()
    ez, ex = head.eye_z, head.eye_x
    front = max(p[1] for p in head.pts if abs(abs(p[0]) - ex) < 2.0 and ez - 2.5 < p[2] < ez + 2.5)
    gy = max(front, head.eye_front) + 0.75
    for side in (1, -1):
        outline = []
        for k in range(25):
            t = k / 24.0 * 2 * math.pi
            c, s = math.cos(t), math.sin(t)
            x = ex + 2.75 * math.copysign(abs(c) ** 0.6, c)
            z = ez - 0.25 + 1.8 * math.copysign(abs(s) ** 0.7, s)
            outline.append((side * x, gy - 0.085 * (x - ex + 1.0) ** 2, z))
        m.tube(1, outline, 0.17)
        centre = (side * ex, gy, ez - 0.25)
        m.grid(2, [outline, [centre] * len(outline)])
        hinge = (side * (ex + 2.75), gy - 1.2, ez + 0.5)
        ear = head.ring(ez)
        a = int(SEG * 0.27)
        r = ear[a if side > 0 else SEG - a]
        m.tube(1, [hinge, (side * (r + 0.2), head.cy + 3.0, ez + 0.6), (side * (r + 0.1), head.cy - 1.0, ez + 0.4),
                   (side * (r - 0.4), head.cy - 2.6, ez - 1.6)], 0.17)
    m.tube(1, [(-(ex - 2.7), gy - 0.25, ez + 0.6), (0.0, gy + 0.05, ez + 1.0), (ex - 2.7, gy - 0.25, ez + 0.6)], 0.17)
    m.save(mats["who"] + "_Glasses", [mats["trim"], mats["trim"], mats["lens"]])


def make(who, skin, eyes):
    head = Head(skin, eyes)
    mats = {"who": who,
            "shell": material("M_Gear_Shell", (0.8, 0.5, 0.02), 0.32),
            "trim": material("M_Gear_Trim", (0.012, 0.012, 0.013), 0.55),
            "lens": material("M_Gear_Lens", (0.55, 0.62, 0.66), 0.04, 0.16)}
    base, slope = hard_hat(head, mats)
    cap(head, mats)
    motocross(head, mats)
    glasses(head, mats)
    return head, base, slope
