# Work clothes as real geometry with the body's own skin weights: {M,F}_Worker0..2 (slim, average, heavy) from the FullBody exports.
# Mesh space: cm, faces +Y, X sideways, Z up.
import math, unreal

DIR = "/Game/Terra/Character/Human"
GS_A = unreal.GeometryScript_AssetUtils
GS_Q = unreal.GeometryScript_MeshQueries
GS_W = unreal.GeometryScript_BoneWeights
GS_L = unreal.GeometryScript_List
MP = unreal.MaterialProperty
lib = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
SLOTS = ["shirt", "sleeve", "arms", "trousers", "shin", "legs", "boots", "sole", "hands", "belt", "vest"]


def sub(a, b): return (a[0] - b[0], a[1] - b[1], a[2] - b[2])
def add(a, b): return (a[0] + b[0], a[1] + b[1], a[2] + b[2])
def mul(a, s): return (a[0] * s, a[1] * s, a[2] * s)
def dot(a, b): return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
def cross(a, b): return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
def norm(a):
    l = math.sqrt(dot(a, a)) or 1.0
    return (a[0] / l, a[1] / l, a[2] / l)
def smooth(a, b, x):
    t = min(max((x - a) / (b - a), 0.0), 1.0)
    return t * t * (3 - 2 * t)


def noise(p, f):
    x, y, z = p[0] * f, p[1] * f, p[2] * f
    ix, iy, iz = math.floor(x), math.floor(y), math.floor(z)
    fx, fy, fz = x - ix, y - iy, z - iz
    def h(i, j, k):
        n = (i * 374761393 + j * 668265263 + k * 1440662683) & 0xffffffff
        n = ((n ^ (n >> 13)) * 1274126177) & 0xffffffff
        return (n & 0xffff) / 32767.5 - 1.0
    fx, fy, fz = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy), fz * fz * (3 - 2 * fz)
    r = 0.0
    for k, wz in ((0, 1 - fz), (1, fz)):
        for j, wy in ((0, 1 - fy), (1, fy)):
            r += wz * wy * (h(ix, iy + j, iz + k) * (1 - fx) + h(ix + 1, iy + j, iz + k) * fx)
    return r


def read(mesh, level=1):
    dm = unreal.DynamicMesh()
    lod = unreal.GeometryScriptMeshReadLOD()
    lod.set_editor_property("lod_index", level)
    GS_A.copy_mesh_from_skeletal_mesh(mesh, dm, unreal.GeometryScriptCopyMeshFromAssetOptions(), lod)
    pos = GS_L.convert_vector_list_to_array(GS_Q.get_all_vertex_positions(dm, False)[1])
    tris = GS_L.convert_triangle_list_to_array(GS_Q.get_all_triangle_indices(dm, False)[1])
    bones = GS_W.get_all_bones_info(dm)[1]
    names = {b.get_editor_property("index"): str(b.get_editor_property("name")) for b in bones}
    joints = {}
    for b in bones:
        t = b.get_editor_property("world_transform").translation
        joints[str(b.get_editor_property("name"))] = (t.x, t.y, t.z)
    weld, first, remap = {}, [], []
    for i, v in enumerate(pos):
        key = (round(v.x, 2), round(v.y, 2), round(v.z, 2))
        if key not in weld:
            weld[key] = len(first)
            first.append(i)
        remap.append(weld[key])
    P = [(pos[i].x, pos[i].y, pos[i].z) for i in first]
    W = []
    for i in first:
        res = GS_W.get_vertex_bone_weights(dm, i)
        W.append({w.get_editor_property("bone_index"): w.get_editor_property("weight") for w in res[1]})
    T = []
    for t in tris:
        a, b, c = remap[t.x], remap[t.y], remap[t.z]
        if a != b and b != c and a != c:
            T.append((a, b, c))
    return dm, P, W, T, names, joints


def normals(P, T):
    N = [(0.0, 0.0, 0.0)] * len(P)
    for a, b, c in T:
        n = cross(sub(P[b], P[a]), sub(P[c], P[a]))
        N[a] = add(N[a], n); N[b] = add(N[b], n); N[c] = add(N[c], n)
    return [norm(n) for n in N]


class Body:
    def __init__(self, who):
        self.full = unreal.load_asset("%s/%s_FullBody" % (DIR, who))
        self.dm, self.P, self.W, self.T, self.names, self.J = read(self.full)
        P = self.P
        self.N = normals(P, self.T)
        # Point the normals outwards whatever the winding: test on the front of the chest.
        chest = self.J["spine_04"]
        out = sum(dot(self.N[i], (0, 1, 0)) for i, p in enumerate(P) if abs(p[0]) < 4 and abs(p[2] - chest[2]) < 3 and p[1] > chest[1] + 8)
        self.flip = out < 0
        if self.flip:
            self.N = [mul(n, -1) for n in self.N]
        dom = [self.names.get(max(w, key=w.get), "") if w else "" for w in self.W]
        self.arm = [any(k in d for k in ("lowerarm", "upperarm", "hand", "thumb", "index", "middle", "ring", "pinky", "wrist")) and "toe" not in d and "foot" not in d for d in dom]
        self.leg = [any(k in d for k in ("foot", "ball", "toe")) for d in dom]
        for i in range(len(P)):  # toes are called index, middle... too
            if P[i][2] < 30:
                self.arm[i] = False
        self.nb = [set() for _ in P]
        for a, b, c in self.T:
            self.nb[a].update((b, c)); self.nb[b].update((a, c)); self.nb[c].update((a, b))
        J = self.J
        self.neck = J["neck_01"][2]
        self.waist = J["pelvis"][2] + 8.0
        self.boot = J["foot_l"][2] + 11.0
        self.knee = J["calf_l"][2]
        self.height = max(p[2] for p in P)
        self.crotch = min(p[2] for i, p in enumerate(P) if abs(p[0]) < 0.8 and p[2] > self.knee and not self.arm[i])
        ring_ = [p for i, p in enumerate(P) if p[0] * J["foot_l"][0] > 0 and abs(p[2] - self.boot + 2.0) < 2.0]
        self.shaft = max(max(p[0] for p in ring_) - min(p[0] for p in ring_), max(p[1] for p in ring_) - min(p[1] for p in ring_)) * 0.5 + 0.8
        self.cache = {}

    def smoothed(self, n):
        if n not in self.cache:
            S = self.smoothed(n - 2) if n > 2 else self.P
            for _ in range(min(n, 2)):
                S = [mul(add(S[i], mul((sum(S[j][0] for j in nb), sum(S[j][1] for j in nb), sum(S[j][2] for j in nb)), 1.0 / len(nb))), 0.5) if nb else S[i]
                     for i, nb in enumerate(self.nb)]
            self.cache[n] = S
        return self.cache[n]

    def side(self, p):
        return "l" if p[0] * self.J["hand_l"][0] > 0 else "r"

    def wrist(self, p):  # > 0 beyond the wrist, along the forearm
        s = self.side(p)
        h, e = self.J["hand_" + s], self.J["lowerarm_" + s]
        return dot(sub(p, h), norm(sub(h, e)))

    def collar(self, p):
        front = smooth(-2.0, 7.0, p[1] - self.J["neck_01"][1])
        return self.neck + 2.0 - 3.2 * front * (1 - smooth(2.0, 7.0, abs(p[0])))


def blend(a, b, t):
    w = {k: v * (1 - t) for k, v in a.items()}
    for k, v in b.items():
        w[k] = w.get(k, 0.0) + v * t
    return w


def mixed(A, w):
    x = y = z = 0.0
    for i, v in w.items():
        x += A[i][0] * v; y += A[i][1] * v; z += A[i][2] * v
    return (x, y, z)


def clip(body, keep, fields):
    """Triangles of the body where keep(vertex) and every field >= 0, cut cleanly along the zero lines.
    A vertex is a blend {body vertex: share}; returns those and the triangles on them."""
    verts, index, tris = [], {}, []
    def vert(w):
        key = tuple(sorted((i, round(v, 3)) for i, v in w.items() if v > 0.0005))
        if key not in index:
            index[key] = len(verts)
            verts.append(w)
        return index[key]
    for tri in body.T:
        if sum(1 for i in tri if keep(i)) < 2:
            continue
        poly = [{i: 1.0} for i in tri]
        for f in fields:
            vals = [f(mixed(body.P, v)) for v in poly]
            if all(x >= 0 for x in vals):
                continue
            new = []
            for k, v in enumerate(poly):
                w, fv, fw = poly[(k + 1) % len(poly)], vals[k], vals[(k + 1) % len(poly)]
                if fv >= 0:
                    new.append(v)
                if (fv >= 0) != (fw >= 0):
                    new.append(blend(v, w, fv / (fv - fw)))
            poly = new
            if len(poly) < 3:
                break
        if len(poly) >= 3:
            ids = [vert(v) for v in poly]
            for k in range(1, len(ids) - 1):
                if len({ids[0], ids[k], ids[k + 1]}) == 3:
                    tris.append((ids[0], ids[k], ids[k + 1]))
    return verts, tris


def facing(body, pos, tri, inside):
    """Winds a triangle so that it faces away from the point inside."""
    a, b, c = (pos[i] for i in tri)
    n = cross(sub(b, a), sub(c, a))
    if body.flip:
        n = mul(n, -1)
    mid = mul(add(add(a, b), c), 1.0 / 3)
    return tri if dot(n, sub(mid, inside)) >= 0 else (tri[0], tri[2], tri[1])


def loft(body, g, rows, centres, weight, closed=True):
    """Joins rings of points into a skin; weight(point) gives the bone weights."""
    n, base = len(rows[0]), len(g["pos"])
    for row, c in zip(rows, centres):
        for p in row:
            g["pos"].append(p)
            g["nrm"].append(norm(sub(p, c)))
            g["wgt"].append(weight(p))
    for j in range(len(rows) - 1):
        inside = mul(add(centres[j], centres[j + 1]), 0.5)
        for i in range(n if closed else n - 1):
            a, b = base + j * n + i, base + j * n + (i + 1) % n
            for tri in ((a, b, a + n), (b, b + n, a + n)):
                g["tri"].append(facing(body, g["pos"], tri, inside))


def cord(body, g, points, radius, weight, sides=5):
    rows = []
    for k, p in enumerate(points):
        d = norm(sub(points[min(k + 1, len(points) - 1)], points[max(k - 1, 0)]))
        u = norm(cross(d, (0, 0, 1) if abs(d[2]) < 0.9 else (1, 0, 0)))
        v = cross(d, u)
        rows.append([add(p, add(mul(u, radius * math.cos(s * 2 * math.pi / sides)), mul(v, radius * math.sin(s * 2 * math.pi / sides))))
                     for s in range(sides)])
    loft(body, g, rows, points, weight)


def evened(pos, border, times=6):
    """A cut edge is only as straight as the triangles under it: relax it along itself."""
    near = {}
    for a, b in border:
        near.setdefault(a, []).append(b)
        near.setdefault(b, []).append(a)
    for _ in range(times):
        new = {i: mul(add(add(pos[n[0]], pos[n[1]]), mul(pos[i], 2.0)), 0.25) for i, n in near.items() if len(n) == 2}
        for i, p in new.items():
            pos[i] = p


def hem(body, g, radius):
    """A sewn band with thickness along every cut edge."""
    near = {}
    for a, b in g["edge"]:
        near.setdefault(a, []).append(b)
    done = set()
    pos, nrm, wgt = g["pos"], g["nrm"], g["wgt"]
    for start in list(near):
        chain, i = [], start
        while i not in done and i in near:
            done.add(i)
            chain.append(i)
            i = near[i][0]
        if len(chain) < 3:
            continue
        if i == chain[0]:
            chain.append(i)
        points = [add(pos[k], mul(nrm[k], -radius * 0.3)) for k in chain]
        weights = [wgt[k] for k in chain]
        cord(body, g, points, radius, lambda p: weights[min(range(len(points)), key=lambda k: math.dist(p, points[k]))])


def loosen(body, g):
    """Straight, loose work trousers: from the top of the thigh to the hem each leg is an even tube, never the shape
    of the thigh, knee or calf under it, with a few soft folds behind the knee and above the boot."""
    J, crotch = body.J, body.crotch
    hem_z, top_z = body.boot - 6.0, crotch - 6.0
    for s in "lr":
        thigh, knee, foot = J["thigh_" + s], J["calf_" + s], J["foot_" + s]
        side = 1.0 if knee[0] > 0 else -1.0

        def axis(z):
            a, b = (knee, thigh) if z > knee[2] else (foot, knee)
            t = min(max((z - a[2]) / (b[2] - a[2]), 0.0), 1.0)
            return (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, z)

        mine = [i for i, p in enumerate(g["pos"]) if p[0] * side > 0 and p[2] < crotch]
        radii = [math.dist(p, axis(p[2])) for p in body.P if p[0] * side > 0 and abs(p[2] - top_z) < 2.0]
        top_r = sorted(radii)[int(len(radii) * 0.70)] + 0.9
        hem_r = body.shaft + 1.3
        for i in mine:
            p = g["pos"][i]
            a = axis(p[2])
            r = math.dist(p, a)
            t = min(max((p[2] - hem_z) / (top_z - hem_z), 0.0), 1.0)
            want = hem_r + (top_r - hem_r) * t
            want = max(want, r - 0.3)  # never inside the body
            want += 0.42 * math.sin(p[2] * 0.75 + 2.0 * noise(p, 0.1)) * max(0.0, 1 - abs(p[2] - knee[2]) / 11.0)
            want += 0.55 * math.sin(p[2] * 1.3 + p[0] * 0.3) * max(0.0, 1 - abs(p[2] - hem_z - 5) / 7.0)
            want += 0.22 * math.sin(p[2] * 0.95 + p[0] * 0.55) * max(0.0, 1 - abs(p[2] - top_z + 2) / 9.0)
            w = 1 - smooth(crotch - 9, crotch, p[2])
            q = add(a, mul(sub(p, a), 1 + (want / (r or 1.0) - 1) * w))
            if q[0] * side < 0.2:  # the two legs do not cross
                q = (0.2 * side, q[1], q[2])
            g["pos"][i] = q


def gusset(body, g):
    """Room in the crotch: the seat of the trousers hangs a little below the body."""
    c = body.crotch
    for i, p in enumerate(g["pos"]):
        k = max(0.0, 1 - abs(p[0]) / 11.0) * smooth(c - 12, c - 1, p[2]) * (1 - smooth(c + 3, c + 15, p[2]))
        if k > 0:
            g["pos"][i] = (p[0], p[1], p[2] - 2.0 * k)

def stitch(upper, lower):
    """The two halves of a trouser leg meet without a visible seam: same places and same normals along the cut."""
    ends = sorted({i for e in lower["edge"] for i in e})
    for i in sorted({i for e in upper["edge"] for i in e}):
        j = min(ends, key=lambda j: math.dist(upper["pos"][i], lower["pos"][j]))
        if math.dist(upper["pos"][i], lower["pos"][j]) < 1.6:
            at = mul(add(upper["pos"][i], lower["pos"][j]), 0.5)
            to = norm(add(upper["nrm"][i], lower["nrm"][j]))
            upper["pos"][i] = lower["pos"][j] = at
            upper["nrm"][i] = lower["nrm"][j] = to


def renormal(body, g):
    """Normals of the cloth where it now lies (the turned-in rim keeps its own)."""
    n = g["outer"]
    fresh = [(0.0, 0.0, 0.0)] * n
    for a, b, c in g["tri"]:
        if a < n and b < n and c < n:
            face = cross(sub(g["pos"][b], g["pos"][a]), sub(g["pos"][c], g["pos"][a]))
            if body.flip:
                face = mul(face, -1)
            for i in (a, b, c):
                fresh[i] = add(fresh[i], face)
    for i in range(n):
        if dot(fresh[i], fresh[i]) > 1e-9:
            g["nrm"][i] = norm(fresh[i])


def hang(body, g, slope, side=100.0):
    """The front of the vest is stiff: it spans the chest from one side to the other and falls straight from it.
    Beyond side (cm from the middle) are the sleeves, which stay as they are."""
    top = body.J["spine_04"][2] + 14
    front = [i for i, p in enumerate(g["pos"]) if p[1] > body.J["spine_03"][1] and g["nrm"][i][1] > 0.1 and body.waist < p[2] < top]
    peak = {}
    for i in front:
        x, y, z = g["pos"][i]
        k = int(math.floor(x / 2.0))
        if z > body.waist + 14 and y > peak.get(k, (-1e9, 0.0))[0]:
            peak[k] = (y, z)
    if not peak:
        return
    bust = max(peak.values())[1]
    wide = {k: max(v[0] - 0.035 * (2.0 * (k - j)) ** 2 for j, v in peak.items()) for k in peak}
    for i in front:
        x, y, z = g["pos"][i]
        k = int(math.floor(x / 2.0))
        if k not in wide:
            continue
        want = wide[k] - (slope * (bust - z) if z <= bust else 0.6 * (z - bust))
        if want > y:  # above the chest the cloth lies on the shoulders again
            w = smooth(0.1, 0.45, g["nrm"][i][1]) * (1 - smooth(bust + 1, bust + 8, z)) * (1 - smooth(side - 4, side, abs(x)))
            g["pos"][i] = (x, y + (want - y) * w, z)
    renormal(body, g)


def relax(body, g, share, times, forward=False):
    """Evens out dents and sharp bulges where share(point) > 0; cut edges stay where they are. forward: only fills dents
    in the front, so that nothing worn below comes through."""
    pos, n = g["pos"], g["outer"]
    fixed = {i for e in g["edge"] for i in e}
    near = {}
    for t in g["tri"]:
        if max(t) < n:
            for k in range(3):
                near.setdefault(t[k], set()).update((t[k - 1], t[k - 2]))
    part = [(i, share(pos[i])) for i in near if i not in fixed]
    part = [(i, w) for i, w in part if w > 0]
    for _ in range(times):
        new = [(i, add(pos[i], mul(sub(mul((sum(pos[j][0] for j in near[i]), sum(pos[j][1] for j in near[i]), sum(pos[j][2] for j in near[i])),
                                           1.0 / len(near[i])), pos[i]), 0.6 * w))) for i, w in part]
        for i, q in new:
            pos[i] = (pos[i][0], max(pos[i][1], q[1]), pos[i][2]) if forward else q
    renormal(body, g)


def sew(body, upper, lower, share, along, times):
    """Two parts that meet in a cut become one skin there: the ring of the cut is evened out with the cloth on both sides
    of it and shaded as one, so that no step shows. share(point): where, 0 to 1. along(point): the way the limb runs;
    nothing moves that way, or the hem of a short sleeve would fray."""
    stitch(upper, lower)
    cut = {i for e in upper["edge"] for i in e}
    ends = {i for e in lower["edge"] for i in e}
    name = {j: (0, i) for i in cut for j in ends if math.dist(upper["pos"][i], lower["pos"][j]) < 0.02}
    at, near, faces = {}, {}, []
    for side, g in enumerate((upper, lower)):
        for t in g["tri"]:
            if max(t) >= g["outer"]:
                continue
            ids = [name.get(i, (1, i)) if side else (0, i) for i in t]
            for i, v in zip(ids, t):
                at.setdefault(i, g["pos"][v])
            faces.append(ids)
            for k in range(3):
                near.setdefault(ids[k], set()).update((ids[k - 1], ids[k - 2]))
    joined = set(name.values())
    fixed = {(0, i) for i in cut} - joined | {(1, j) for j in ends if j not in name}
    part = [(i, share(p)) for i, p in at.items() if i not in fixed]
    part = [(i, w) for i, w in part if w > 0]
    for _ in range(times):
        new = []
        for i, w in part:
            move = sub(mul(tuple(sum(at[j][k] for j in near[i]) for k in range(3)), 1.0 / len(near[i])), at[i])
            d = along(at[i])
            new.append((i, add(at[i], mul(sub(move, mul(d, dot(move, d))), 0.5 * w))))
        at.update(new)
    fresh = {}
    for ids in faces:
        n = cross(sub(at[ids[1]], at[ids[0]]), sub(at[ids[2]], at[ids[0]]))
        for i in ids:
            fresh[i] = add(fresh.get(i, (0.0, 0.0, 0.0)), mul(n, -1) if body.flip else n)
    for i, _ in part:
        targets = [(lower if i[0] else upper, i[1])] + [(lower, j) for j, v in name.items() if v == i]
        for g, k in targets:
            g["pos"][k], g["nrm"][k] = at[i], norm(fresh[i])
    unreal.log("MHPROBE sewn: %d of %d + %d points of the cut, %d evened" % (len(name), len(cut), len(ends), len(part)))


# Along the boot: how far from the heel, half width, top of the upper.
LAST = [(0.0, 0.50, 7.5), (0.03, 0.82, 10.2), (0.12, 0.95, 11.8), (0.28, 1.0, 12.0), (0.42, 0.95, 11.2), (0.56, 0.98, 9.6),
        (0.70, 1.10, 8.4), (0.84, 1.10, 8.0), (0.93, 0.95, 7.3), (0.98, 0.72, 6.3), (1.0, 0.45, 5.0)]


def boots(body):
    """Work boots: 15.5 % of the body height long, a high ankle under the trouser leg, a thick flat sole with a heel
    and laces. The foot of the boot is stiff: it follows the foot bone alone, so the toe never curls up."""
    J, P = body.J, body.P
    boot = {"slot": "boots", "pos": [], "nrm": [], "wgt": [], "tri": [], "edge": []}
    sole = {"slot": "sole", "pos": [], "nrm": [], "wgt": [], "tri": [], "edge": []}
    lace = {"slot": "belt", "pos": [], "nrm": [], "wgt": [], "tri": [], "edge": []}
    n = 28
    index = {name: i for i, name in body.names.items()}
    length = 0.155 * body.height
    half = 0.19 * length
    for s in "lr":
        ankle = J["foot_" + s]
        foot_bone, calf_bone = index["foot_" + s], index["calf_" + s]
        foot = [p for i, p in enumerate(P) if p[0] * ankle[0] > 0 and p[2] < ankle[2] and not body.arm[i]]
        heel = min(p[1] for p in foot) - 0.6
        def centre_x(y):
            slab = [p[0] for p in foot if abs(p[1] - y) < 2.0]
            return (min(slab) + max(slab)) * 0.5
        x_heel, x_toe = centre_x(heel + 3.0), centre_x(max(p[1] for p in foot) - 5.0)

        def weight(p, foot_bone=foot_bone, calf_bone=calf_bone, ankle=ankle):
            w = smooth(ankle[2] + 1.0, ankle[2] + 9.0, p[2])
            return {foot_bone: 1.0 - w, calf_bone: w} if w > 0 else {foot_bone: 1.0}

        def ring(y, cx, hw, z0, z1, flat):
            out = []
            for i in range(n):
                t = i * 2 * math.pi / n
                c, si = math.cos(t), math.sin(t)
                x = cx + hw * math.copysign(abs(c) ** 0.7, c)
                z = (z0 + z1) * 0.5 + (z1 - z0) * 0.5 * math.copysign(abs(si) ** (flat if si < 0 else 0.75), si)
                out.append((x, y, z))
            return out

        sections = [(heel + length * f, x_heel + (x_toe - x_heel) * f, half * w, top) for f, w, top in LAST]
        rows = [ring(y, cx, hw, 1.8, top, 0.25) for y, cx, hw, top in sections]
        centres = [(cx, y, (1.8 + top) * 0.5) for y, cx, hw, top in sections]
        loft(body, boot, rows, centres, weight)
        low, mid = [], []
        for (f, _, _), (y, cx, hw, top) in zip(LAST, sections):
            z0 = -0.6 if f < 0.34 else (0.8 if f < 0.5 else (-0.3 if f < 0.95 else 0.4))
            low.append(ring(y, cx, hw + 0.55, z0, 2.6, 0.1))
            mid.append((cx, y, (z0 + 2.6) * 0.5))
        loft(body, sole, low, mid, weight)
        for rows_, centres_, target in ((rows, centres, boot), (low, mid, sole)):
            for end, away in ((0, -1), (-1, 1)):
                c = add(centres_[end], (0, 0.5 * away, 0))
                loft(body, target, [[c] * n, rows_[end]] if away < 0 else [rows_[end], [c] * n],
                     [add(centres_[end], (0, -away, 0))] * 2, weight)
        shaft, hubs = [], []
        for k in range(7):
            z = ankle[2] - 2.0 + (body.boot + 2.0 - ankle[2]) * k / 6.0
            cx, cy = leg_centre(body, s, z)
            shaft.append([(cx + body.shaft * math.cos(i * 2 * math.pi / n), cy + body.shaft * 1.08 * math.sin(i * 2 * math.pi / n), z) for i in range(n)])
            hubs.append((cx, cy, z))
        loft(body, boot, shaft, hubs, weight)
        cord(body, boot, shaft[-1] + shaft[-1][:2], 0.6, weight)

        def over(f):
            k = min(range(len(LAST)), key=lambda k: abs(LAST[k][0] - f))
            return sections[k]
        for k in range(5):
            f = 0.43 + k * 0.055
            (_, _, hw, top), y = over(f), heel + length * f
            top = 11.4 - (f - 0.43) * 11.0
            cx = x_heel + (x_toe - x_heel) * f
            for tilt in (-0.6, 0.6):
                cord(body, lace, [(cx - hw * 0.45, y - tilt, top - 0.6), (cx, y, top + 0.35), (cx + hw * 0.45, y + tilt, top - 0.6)], 0.22, weight)
        y, cx, hw, top = over(0.84)
        cord(body, lace, ring(y, cx, hw + 0.05, 1.8, top + 0.05, 0.25)[:n // 2 + 1], 0.18, weight)
    return [boot, sole, lace]


def leg_centre(body, s, z):
    a, b = body.J["foot_" + s], body.J["calf_" + s]
    t = min(max((z - a[2]) / (b[2] - a[2]), 0.0), 1.0)
    return a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t

def garment(body, keep, fields, iterations, offset, rim=0.8, slot="shirt"):
    verts, tris = clip(body, keep, fields)
    S = body.smoothed(iterations) if iterations else body.P
    pos, nrm, wgt = [], [], []
    for share in verts:
        p, s, n = mixed(body.P, share), mixed(S, share), norm(mixed(body.N, share))
        o = offset(p, n)
        q = add(s, mul(n, o))
        short = o * 0.75 - dot(sub(q, p), n)  # never inside the body
        if short > 0:
            q = add(q, mul(n, short))
        pos.append(q); nrm.append(n)
        w = {}
        for i, v in share.items():
            for k, x in body.W[i].items():
                w[k] = w.get(k, 0.0) + x * v
        wgt.append(w)
    # Normals of the cloth itself, so that the folds catch the light.
    fresh = [(0.0, 0.0, 0.0)] * len(pos)
    for a, b, c in tris:
        n = cross(sub(pos[b], pos[a]), sub(pos[c], pos[a]))
        if body.flip:
            n = mul(n, -1)
        for i in (a, b, c):
            fresh[i] = add(fresh[i], n)
    nrm = [norm(f) if dot(f, f) > 1e-9 else n for f, n in zip(fresh, nrm)]
    edges = {}
    for t in tris:
        for k in range(3):
            e = (t[k], t[(k + 1) % 3])
            edges[tuple(sorted(e))] = None if tuple(sorted(e)) in edges else e
    border = [v for v in edges.values() if v]
    evened(pos, border)
    outer = len(pos)
    inner = {}
    # A turned-in edge gives the cloth a thickness.
    if rim:
        def under(i):
            if i not in inner:
                inner[i] = len(pos)
                pos.append(sub(pos[i], mul(nrm[i], rim))); nrm.append(nrm[i]); wgt.append(wgt[i])
            return inner[i]
        for a, b in border: # wound against the edge, like its neighbour would be
            ia, ib = under(a), under(b)
            tris += [(b, a, ia), (b, ia, ib)]
    return {"slot": slot, "pos": pos, "nrm": nrm, "wgt": wgt, "tri": tris, "edge": border, "outer": outer, "inner": inner, "rim": rim, "from": [mixed(body.P, s) for s in verts]}


def close_neck(body, g):
    """A shallow lid across the collar: looking down, the wearer sees cloth and not into the trunk. The neck hides it from outside."""
    pos, nrm, wgt, tri = g["pos"], g["nrm"], g["wgt"], g["tri"]
    ring = [(a, b) for a, b in g["edge"] if all(pos[i][2] > body.neck - 12.0 and abs(pos[i][0]) < 16.0 for i in (a, b))]
    ids = sorted({i for e in ring for i in e})
    if not ids:
        return
    mid = [sum(pos[i][k] for i in ids) / len(ids) for k in range(3)]
    share = {}
    for i in ids:
        for k, x in wgt[i].items():
            share[k] = share.get(k, 0.0) + x / len(ids)
    def put(q, w):
        pos.append(q); nrm.append((0.0, 0.0, 1.0)); wgt.append(w)
        return len(pos) - 1
    centre = put((mid[0], mid[1], mid[2] - 1.5), share)
    at = {i: put((pos[i][0], pos[i][1], pos[i][2] - 0.4), wgt[i]) for i in ids}
    tri += [(at[b], at[a], centre) for a, b in ring]  # wound like its neighbours, or it is lit from behind
    unreal.log("MHPROBE neck lid: %d edges" % len(ring))


# The collar is fitted around the necks of all the faces. What the skin material keeps of a head (mats.py, M_Human_Skin),
# moved to the body's neck bone, as the game's skeleton puts it there.
SECTORS = 36


def head_skin(body, who):
    """Per face: its lower skin moved to the body's neck bone, and where that bone is in the head mesh."""
    out = []
    for n in range(1, 6):
        mesh = unreal.load_asset("%s/%s%d_Head" % (DIR, who[0], n))
        assert mesh, "head %s%d" % (who[0], n)
        _, P, _, _, _, J = read(mesh, 0)
        low, move = J["neck_01"][2] + 0.5 - 3.5, sub(body.J["neck_01"], J["neck_01"])
        out.append(([add(p, move) for p in P if p[2] > low], J["neck_01"]))
    return out


def polar(body, p):  # sector round the neck, distance from its axis
    x, y = p[0] - body.J["neck_01"][0], p[1] - body.J["neck_01"][1]
    return int((math.atan2(x, y) / (2 * math.pi)) % 1.0 * SECTORS) % SECTORS, math.hypot(x, y)


def neckline(body, shirt):
    """{sector: (height, distance)} of the shirt's neck opening."""
    line = {}
    for a, b in shirt["edge"]:
        for i in (a, b):
            p = shirt["pos"][i]
            s, r = polar(body, p)
            if r < 14.0 and abs(p[2] - body.collar(p)) < 2.0 and p[2] > line.get(s, (-1e9, 0))[0]:
                line[s] = (p[2], r)
    for s in range(SECTORS):
        if s not in line:
            near = min(line, key=lambda k: min((k - s) % SECTORS, (s - k) % SECTORS))
            line[s] = line[near]
    return line


def widening(body, line, heads):
    """How much wider the opening must be, smooth all round, for the widest of the necks."""
    need = [0.0] * SECTORS
    for points, _ in heads:
        for p in points:
            s, r = polar(body, p)
            z, edge = line[s]
            if z - 1.0 < p[2] < z + 2.5 and r < edge + 2.0:  # further out it is shoulder, which the skin material cuts
                need[s] = max(need[s], min(r + 0.5 - edge, 2.0))
    wide = [max(need[(s + d) % SECTORS] for d in (-2, -1, 0, 1, 2)) for s in range(SECTORS)]
    return [sum(wide[(s + d) % SECTORS] for d in (-2, -1, 0, 1, 2)) / 5.0 for s in range(SECTORS)]


def widen(body, g, line, wide):
    axis = body.J["neck_01"]
    for i, p in enumerate(g["pos"]):
        s, r = polar(body, p)
        z, edge = line[s]
        k = smooth(z - 7.0, z - 2.0, p[2]) * smooth(edge - 5.0, edge - 2.0, r) * (1 - smooth(edge + 3.0, edge + 7.0, r))
        if k > 0 and wide[s] > 0:
            f = (r + wide[s] * k) / r
            g["pos"][i] = (axis[0] + (p[0] - axis[0]) * f, axis[1] + (p[1] - axis[1]) * f, p[2])


def opening(line, wide):  # front, side and back radius of the widened opening: the skin material cuts beyond it
    def at(sectors):
        return sum(line[s % SECTORS][1] + wide[s % SECTORS] for s in sectors) / len(sectors) - 0.15
    q = SECTORS // 4
    return at((-2, -1, 0, 1, 2)), at((q - 1, q, q + 1, 3 * q - 1, 3 * q, 3 * q + 1)), at((2 * q - 2, 2 * q - 1, 2 * q, 2 * q + 1, 2 * q + 2))


def kept(body, p, rim):  # the rule of M_Human_Skin
    x, y = p[0] - body.J["neck_01"][0], p[1] - body.J["neck_01"][1]
    r = math.hypot(x, y)
    c = y / max(r, 0.01)
    limit = rim[1] + ((rim[0] if c > 0 else rim[2]) - rim[1]) * c * c
    front = smooth(0.2, 0.7, c)  # under the chin the skin comes far forward: it is not shoulder
    return r < limit or p[2] > body.J["neck_01"][2] + 0.5 + 4.0 - 4.0 * front


def set_opening(who, heads, rim):
    for n, (_, joint) in enumerate(heads):
        mi = unreal.load_asset("%s/MI_%s%d_Skin" % (DIR, who[0], n + 1))
        for name, v in (("NeckY", joint[1]), ("NeckF", rim[0]), ("NeckS", rim[1]), ("NeckB", rim[2])):
            lib.set_material_instance_scalar_parameter_value(mi, name, v)
        eal.save_loaded_asset(mi, False)
    unreal.log("MHPROBE opening %s: front %.1f side %.1f back %.1f, neck y %.1f" % (who, rim[0], rim[1], rim[2], heads[0][1][1]))


def check_collar(who, size, body, heads, rim, shirt, vest, band):
    """Numbers for every face: how far the neck skin goes down below the neckline, and cloth outside the collar."""
    pos = shirt["pos"]
    line = {}
    for p in pos[:band[0]]:
        s, r = polar(body, p)
        if r < 13.0 and abs(p[2] - body.collar(p)) < 1.0 and p[2] > line.get(s, -1e9):
            line[s] = p[2]
    tips = {}
    for i in range(band[0] + 2, band[1], 3):
        s, r = polar(body, pos[i])
        tips[s] = (pos[i][2], max(r, tips.get(s, (0, 0))[1]))
    def outside(points):
        n = 0
        for p in points:
            s, r = polar(body, p)
            if s in tips and p[2] > tips[s][0] + 0.1 and tips[s][1] < r < tips[s][1] + 4.0:
                n += 1
        return n
    for n, (points, _) in enumerate(heads):
        low = {}
        for p in points:
            s, r = polar(body, p)
            if r < 13.0 and kept(body, p, rim):
                low[s] = min(low.get(s, 1e9), p[2])
        over = [line[s] - low[s] for s in line if s in low]
        unreal.log("MHPROBE collar %s%d build %d: overlap min %.1f cm (%d of %d sectors), vest outside %d, shirt outside %d" % (
            who[0], n + 1, size, min(over), len(over), len(line), outside(vest["pos"]), outside(pos[:band[0]])))

def collar_band(body, shirt):
    """A turned-down collar standing on the neck edge of the shirt, open in front."""
    pos, nrm, wgt, tri = shirt["pos"], shirt["nrm"], shirt["wgt"], shirt["tri"]
    axis = body.J["neck_01"]
    edges = [(a, b) for a, b in shirt["edge"]
             if all(math.hypot(pos[i][0] - axis[0], pos[i][1] - axis[1]) < 14 and abs(pos[i][2] - body.collar(pos[i])) < 3 for i in (a, b))]
    rows = {}
    def column(i):
        if i not in rows:
            p = pos[i]
            out = norm((p[0] - axis[0], p[1] - axis[1], 0.0))
            front = smooth(0.0, 8.0, p[1] - axis[1])
            top = add(p, add(mul(out, -0.2), (0, 0, 1.5)))
            tip = add(p, add(mul(out, 1.3 + 0.7 * front), (0, 0, -0.5 - 1.2 * front)))
            r = []
            for q, n in ((p, out), (top, norm(add(out, (0, 0, 0.8)))), (tip, norm(add(out, (0, 0, 0.5))))):
                r.append(len(pos)); pos.append(q); nrm.append(n); wgt.append(wgt[i])
            rows[i] = r
        return rows[i]
    made = len(tri)
    for a, b in edges:
        if (pos[a][1] + pos[b][1]) * 0.5 > axis[1] + 3 and abs(pos[a][0] + pos[b][0]) < 2.4:
            continue
        ra, rb = column(a), column(b)
        for k in (0, 1):
            tri += [(rb[k], ra[k], ra[k + 1]), (rb[k], ra[k + 1], rb[k + 1])]
    for k in range(made, len(tri)):
        z = pos[tri[k][0]][2]
        tri[k] = facing(body, pos, tri[k], (axis[0], axis[1], z - 1.0))


# Slim, average and heavy, made from one body per body type (the build slider picks one). For each: trunk sideways,
# trunk front to back, arms and legs around their bones. The bones stay, so heads fit all of them.
SHAPES = {"M": [(0.92, 0.90, 0.92), (1.0, 1.0, 1.0), (1.15, 1.28, 1.11)],
          "F": [(0.94, 0.92, 0.93), (1.0, 1.0, 1.0), (1.14, 1.22, 1.10)]}


def reshape(body, who, size):
    J = body.J
    fx, fy, limb = SHAPES[who[0]][size]
    low, high = J["thigh_l"][2], J["upperarm_l"][2]
    back, chest = J["spine_01"][1] - 2.0, J["spine_04"][2]

    def around(p, a, b, f):
        ab = sub(b, a)
        t = min(max(dot(sub(p, a), ab) / (dot(ab, ab) or 1.0), 0.0), 1.0)
        c = add(a, mul(ab, t))
        return add(c, mul(sub(p, c), f))

    for i, p in enumerate(body.P):
        s = body.side(p)
        if body.arm[i]:
            elbow, hand = J["lowerarm_" + s], J["hand_" + s]
            if body.wrist(p) < 0:
                a, b = (J["upperarm_" + s], elbow) if dot(sub(p, elbow), sub(hand, elbow)) < 0 else (elbow, hand)
                body.P[i] = around(p, a, b, 1 + (limb - 1) * smooth(0.0, 8.0, -body.wrist(p)))
            continue
        q = p
        k = smooth(low - 14, low + 2, p[2]) * (1 - smooth(high - 14, high, p[2]))
        if k > 0:
            sx, sy = 1 + (fx - 1) * k, 1 + (fy - 1) * k
            if who[0] == "M" and size < 2:  # a working man: the waist narrower than the chest
                pinch = max(0.0, 1 - abs(p[2] - body.waist) / 16.0)
                swell = max(0.0, 1 - abs(p[2] - chest) / 16.0)
                sx *= 1 - 0.06 * pinch + 0.07 * swell
                sy *= 1 - 0.07 * pinch + 0.03 * swell
            q = (p[0] * sx, back + (p[1] - back) * sy, p[2])
        leg = (1 - smooth(low - 14, low + 2, p[2])) * smooth(J["foot_l"][2] + 6, J["foot_l"][2] + 20, p[2])
        if leg > 0:
            knee = J["calf_" + s]
            a, b = (knee, J["thigh_" + s]) if p[2] > knee[2] else (J["foot_" + s], knee)
            r = around(p, a, b, 1 + (limb - 1) * leg)
            if r[0] * p[0] > 0:
                q = r
        body.P[i] = q
    # Everybody's thighs and seat sit slimmer in work trousers than the bare body is: these parts are never seen bare.
    crotch, waist = body.crotch, body.waist
    seat_line = J["pelvis"][1] - 3.0
    for i, p in enumerate(body.P):
        if body.arm[i]:
            continue
        s = body.side(p)
        hip, knee = J["thigh_" + s], J["calf_" + s]
        thigh = smooth(knee[2] - 2.0, knee[2] + 16.0, p[2]) * (1 - smooth(crotch - 3.0, crotch + 9.0, p[2]))
        q = p
        if thigh > 0:
            r = around(p, knee, hip, 1 - 0.13 * thigh)
            if r[0] * p[0] > 0:
                q = r
        band = smooth(crotch - 12.0, crotch + 2.0, p[2]) * (1 - smooth(waist - 6.0, waist + 2.0, p[2]))
        if band > 0:
            y = q[1]
            if y < seat_line:
                y = seat_line + (y - seat_line) * (1 - 0.24 * band)
            q = (q[0] * (1 - 0.07 * band), y, q[2])
        body.P[i] = q
    def front(z, half):  # how far forward the middle of the trunk reaches at this height
        ring = [p[1] for i, p in enumerate(body.P) if not body.arm[i] and abs(p[0]) < half and abs(p[2] - z) < 1.2]
        return max(ring) if ring else None

    def press(z0, z1, limit, half):
        for i, p in enumerate(body.P):
            if body.arm[i] or not (z0 < p[2] < z1) or abs(p[0]) > half:
                continue
            most = limit(p[2])
            if most is not None and p[1] > most:
                w = smooth(z0, z0 + 4.0, p[2]) * (1 - smooth(z1 - 4.0, z1, p[2])) * (1 - smooth(half - 4.0, half, abs(p[0])))
                body.P[i] = (p[0], p[1] - (p[1] - most) * w, p[2])

    if who[0] == "M":  # a man's chest is flat: it runs straight from the lower ribs to the collarbones
        top = J["upperarm_l"][2]
        lo, hi = top - 28.0, top - 3.0
        ya, yb = front(lo, 3.0), front(hi, 3.0)
        before = list(body.P)
        press(lo, hi + 2.0, lambda z: ya + (yb - ya) * (z - lo) / (hi - lo) + 0.6, 21.0)
        unreal.log("MHPROBE flat %s%d: lower %.1f upper %.1f, %d vertices moved, at most %.1f" % (who, size, ya, yb,
                   sum(1 for p, q in zip(before, body.P) if p != q), max(math.dist(p, q) for p, q in zip(before, body.P))))
    if who[0] == "M":  # no nipples or muscle edges for the cloth to trace
        top, mid = J["upperarm_l"][2], J["spine_03"][1]
        part = [(i, smooth(top - 34.0, top - 26.0, p[2]) * (1 - smooth(top - 8.0, top - 2.0, p[2])) * (1 - smooth(15.0, 20.0, abs(p[0]))) * smooth(mid, mid + 5.0, p[1]))
                for i, p in enumerate(body.P) if not body.arm[i]]
        part = [(i, w) for i, w in part if w > 0 and body.nb[i]]
        for _ in range(30):
            new = []
            for i, w in part:
                nb = body.nb[i]
                mean = tuple(sum(body.P[j][k] for j in nb) / len(nb) for k in range(3))
                new.append((i, add(body.P[i], mul(sub(mean, body.P[i]), 0.6 * w))))
            for i, q in new:
                body.P[i] = q
    if size == 2:  # a belly goes in under the belt, without a second fold below it
        za, zb = crotch + 3.0, waist + 3.0
        ya, yb = front(za, 4.0), front(waist - 2.0, 4.0)
        press(za, zb, lambda z: ya + (yb - ya) * min(max((z - za) / (waist - 2.0 - za), 0.0), 1.0) + 0.3, 24.0)
    # Work trousers: between the legs nothing stands forward of the thighs beside it.
    def thighs(z):
        ring = [p[1] for i, p in enumerate(body.P) if not body.arm[i] and 7.0 < abs(p[0]) < 12.0 and abs(p[2] - z) < 1.5]
        return max(ring) - 0.6 if ring else None
    press(crotch - 6.0, waist - 2.0, thighs, 11.0)
    body.N = [mul(n, -1) if body.flip else n for n in normals(body.P, body.T)]
    body.cache = {}

def build(who, size):
    b = Body(who)
    reshape(b, who, size)
    J, W, N_, WZ, BT, KN = b.J, b.W, b.N, b.waist, b.boot, b.knee
    for name, z in (("hips", WZ - 10), ("waist", WZ), ("belly", WZ + 10), ("chest", J["spine_04"][2])):
        ring = [p for i, p in enumerate(b.P) if not b.arm[i] and abs(p[2] - z) < 1.5]
        unreal.log("MHPROBE %s %s: width %.1f, depth %.1f" % (who, name, max(p[0] for p in ring) - min(p[0] for p in ring),
                                                        max(p[1] for p in ring) - min(p[1] for p in ring)))
    arm = lambda i: b.arm[i]
    elbow = [J["lowerarm_l"], J["lowerarm_r"]]
    near = lambda p, q, r: max(0.0, 1.0 - math.dist(p, q) / r)

    def folds(p, at, radius, amp, freq):
        k = near(p, at, radius)
        return amp * k * math.sin((p[2] + 2.5 * noise(p, 0.18)) * freq + p[0] * 0.35) if k else 0.0

    def shirt_off(p, n):
        o = 1.15 + 0.4 * noise(p, 0.11) + 0.15 * noise(p, 0.33)
        for s_ in "lr":
            o -= 0.65 * near(p, J["upperarm_" + s_], 17.0)  # the shoulders stay the body's own
            o += folds(p, J["upperarm_" + s_], 11.0, 0.35, 2.0) if p[2] < J["upperarm_" + s_][2] - 5 else 0.0  # armpit
        for e in elbow:
            o += folds(p, e, 12.0, 0.45, 1.1) + 0.25 * near(p, e, 12.0)  # wider than the triangles, or they show
        # Blousing above the belt.
        k = smooth(WZ, WZ + 4, p[2]) * (1 - smooth(WZ + 7, WZ + 15, p[2]))
        if abs(p[0]) < 24:
            o += k * (0.9 + 0.55 * noise((p[0] * 2.2, p[1] * 2.2, p[2] * 0.7), 0.12))
        o *= 1.0 - 0.45 * smooth(-5.0, -1.0, b.wrist(p))  # cuff
        return max(o, 0.3)

    def trouser_off(p, n):
        leg = 1 - smooth(WZ - 22, WZ - 8, p[2])
        o = 0.85 + 0.35 * leg + 0.15 * noise(p, 0.13) + 1.15 * smooth(WZ - 18, WZ - 3, p[2])  # the waistband lies outside the tucked shirt
        return max(o, 0.45)

    out = []
    notarm = lambda i: not b.arm[i]
    sho = {s: J["upperarm_" + s] for s in "lr"}
    def armpos(p):  # cm down the upper arm, negative on the trunk
        s = b.side(p)
        if abs(p[0]) <= abs(sho[s][0]) + 1.5:
            return -1.0
        return dot(sub(p, sho[s]), norm(sub(J["lowerarm_" + s], sho[s])))
    cut = 17.0  # where a T-shirt sleeve ends
    shirtfields = [
        lambda p: b.collar(p) - p[2] if abs(p[0]) < 16 else 1.0,
        lambda p: -b.wrist(p) if abs(p[0]) > abs(J["lowerarm_l"][0]) - 2 and p[2] > 60 else 1.0,
        lambda p: p[2] - (WZ - 4) if abs(p[0]) < abs(J["upperarm_l"][0]) + 3 and p[2] < J["spine_03"][2] else 1.0]
    ux, uz = abs(J["upperarm_l"][0]), J["upperarm_l"][2]
    def under_vest(p, n):  # where the vest lies over it the shirt hugs the body, or the two would flicker
        o = shirt_off(p, n)
        k = smooth(WZ + 1, WZ + 5, p[2]) * (1 - smooth(uz - 16, uz - 10, p[2])) * (1 - smooth(ux - 7, ux - 3, abs(p[0])))
        return o - (o - min(o, 0.5)) * k
    shirt = garment(b, lambda i: True, shirtfields + [lambda p: cut - armpos(p)], 8, under_vest, slot="shirt")
    sleeve = garment(b, arm, shirtfields + [lambda p: armpos(p) - cut], 8, shirt_off, slot="sleeve")
    out.append(sleeve)
    out.append(garment(b, arm, [lambda p: armpos(p) - (cut - 0.7), lambda p: 0.5 - b.wrist(p)], 0, lambda p, n: 0.05, rim=0, slot="arms"))
    # The hands at rest hang below the waist: the shirt field above must not take the legs with them.
    heads = head_skin(b, who)
    line = neckline(b, shirt)
    wide = widening(b, line, heads)
    rim = opening(line, wide)
    if size == 0:
        set_opening(who, heads, rim)
    widen(b, shirt, line, wide)
    band = len(shirt["pos"])
    collar_band(b, shirt)
    band = (band, len(shirt["pos"]))
    if who[0] == "M":  # hangs from the widest part of the chest instead of following it in under each side
        hang(b, shirt, 0.15, ux)
    else:  # a work shirt hangs loose; it does not cling
        hang(b, shirt, 0.10, ux)
        relax(b, shirt, lambda p: (1 - smooth(ux - 4, ux, abs(p[0]))) * smooth(J["spine_03"][1], J["spine_03"][1] + 4.0, p[1]) * smooth(WZ + 6, WZ + 12, p[2]) * (1 - smooth(uz - 8, uz - 2, p[2])), 40, True)
    # The hem of the short sleeve runs straight round the arm. Evening the cloth out moved its points by centimetres along the
    # arm too, some past the hem: there each keeps the place along the arm that it was cut at, or the cloth folds over itself.
    def arm_of(p):
        s_ = b.side(p)
        return sho[s_], norm(sub(J["lowerarm_" + s_], sho[s_]))
    def near_hem(q):
        return 1 - smooth(5.0, 9.0, abs(armpos(q) - cut)) if armpos(q) > 0 else 0.0
    for g in (shirt, sleeve):
        for i, q in enumerate(g["from"]):
            k, p = near_hem(q), g["pos"][i]
            if k > 0:
                o, d = arm_of(q)
                g["pos"][i] = add(p, mul(d, k * dot(sub(q, p), d)))
    sew(b, shirt, sleeve, lambda p: 1 - smooth(3.0, 7.0, abs(armpos(p) - cut)) if armpos(p) > 0 else 0.0, lambda p: arm_of(p)[1], 14)
    for g in (shirt, sleeve):
        for i, q in enumerate(g["from"]):  # outside the skin everywhere
            if near_hem(q) > 0:
                o, d = arm_of(q)
                out_p, out_q = (sub(v, add(o, mul(d, dot(sub(v, o), d)))) for v in (g["pos"][i], q))
                r, least = math.sqrt(dot(out_p, out_p)), math.sqrt(dot(out_q, out_q)) + 0.55 * near_hem(q)
                if 0.01 < r < least:
                    g["pos"][i] = add(g["pos"][i], mul(out_p, least / r - 1.0))
        # The turned-in side was made before the hem was straight: it follows, square to the arm.
        for i, k in g["inner"].items():
            q = g["from"][i]
            if abs(armpos(q) - cut) < 0.2:
                d, n = arm_of(q)[1], g["nrm"][i]
                g["pos"][k] = sub(g["pos"][i], mul(norm(sub(n, mul(d, dot(n, d)))), g["rim"]))
    close_neck(b, shirt)
    out.append(shirt)
    cut_at = KN + 7.0  # where shorts end
    upper = garment(b, notarm, [lambda p: WZ - p[2], lambda p: p[2] - cut_at], 12, trouser_off, rim=0, slot="trousers")
    lower = garment(b, notarm, [lambda p: cut_at - p[2], lambda p: p[2] - (BT - 6.0)], 12, trouser_off, rim=0, slot="shin")
    for half_ in (upper, lower):
        loosen(b, half_)
    stitch(upper, lower)
    gusset(b, upper)
    relax(b, upper, lambda p: (1 - smooth(8.0, 13.0, abs(p[0]))) * smooth(b.crotch - 2, b.crotch + 4, p[2]) * (1 - smooth(b.crotch + 10, b.crotch + 17, p[2])), 10)
    for half_ in (upper, lower):
        renormal(b, half_)
    out += [upper, lower]
    out.append(garment(b, notarm, [lambda p: cut_at + 2.0 - p[2], lambda p: p[2] - (BT - 2.5)], 0, lambda p, n: 0.05, rim=0, slot="legs"))
    belt = garment(b, notarm, [lambda p: WZ + 0.6 - p[2], lambda p: p[2] - (WZ - 3.6)], 12,
                   lambda p, n: trouser_off(p, n) + 0.45, rim=0.35, slot="belt")  # thinner than the gap, or the trousers show through its edge
    out.append(belt)
    out += boots(b)
    hands = garment(b, arm, [lambda p: b.wrist(p) + 2.0], 0, lambda p, n: 0.12, rim=0, slot="hands")
    out.append(hands)
    ua = [J["upperarm_l"], J["upperarm_r"]]
    def vneck(p):
        if p[1] < J["neck_01"][1] + 2:
            return 1.0
        return (b.neck - 9 + abs(p[0]) * 1.9) - p[2]
    # The armhole is cut by distance alone: cutting along the arm bones' triangles left a torn edge.
    vest = garment(b, lambda i: not b.arm[i] or b.P[i][2] > J["upperarm_l"][2] - 12, [
        lambda p: (b.collar(p) - 0.8 - 2.2 * (1 - smooth(9.0, 13.0, abs(p[0])))) - p[2],  # ends below the turned-down collar
        lambda p: p[2] - (WZ + 1.0),
        lambda p: min(math.dist((p[0] * 1.0, J["upperarm_l"][1], p[2]), (q[0] + (1.5 if q[0] > 0 else -1.5), q[1], q[2] - 2.0)) for q in ua) - 9.5,
        # The shoulder strap ends well inside the joint; lower down a belly may be wider.
        lambda p: ux + 4.0 - 5.5 * smooth(uz - 18, uz - 7, p[2]) - abs(p[0]) if p[2] > uz - 18 else 1.0,
        vneck], 8,  # smoothed like the shirt, so that it always lies over it
        lambda p, n: shirt_off(p, n) + 1.5 - 0.8 * smooth(uz - 10, uz - 2, p[2]), rim=0.6, slot="vest")
    hang(b, vest, 0.15 if who[0] == "M" else 0.10)
    # No dent where the cloth leaves the chest or spans the belly.
    relax(b, vest, lambda p: smooth(J["spine_03"][1], J["spine_03"][1] + 4.0, p[1]) * smooth(WZ + 6, WZ + 12, p[2]) * (1 - smooth(uz - 8, uz - 2, p[2])), 40, True)
    hem(b, vest, 0.45)
    widen(b, vest, line, wide)
    unreal.log("MHPROBE widened %s%d at most %.1f cm" % (who[0], size, max(wide)))
    check_collar(who, size, b, heads, rim, shirt, vest, band)
    out.append(vest)
    return b, out


# ---- materials ----------------------------------------------------------------------------------------------------
NOISE = """
struct H { static float h(float3 p) { p = frac(p * 0.3183099 + 0.1); p *= 17.0; return frac(p.x * p.y * p.z * (p.x + p.y + p.z)); }
  static float n(float3 x) { float3 i = floor(x), f = frac(x); f = f * f * (3 - 2 * f);
    return lerp(lerp(lerp(h(i), h(i + float3(1,0,0)), f.x), lerp(h(i + float3(0,1,0)), h(i + float3(1,1,0)), f.x), f.y),
                lerp(lerp(h(i + float3(0,0,1)), h(i + float3(1,0,1)), f.x), lerp(h(i + float3(0,1,1)), h(i + float3(1,1,1)), f.x), f.y), f.z); } };
"""


# The relief of each cloth, cm out of the surface, in the pose the body was made in: p is P with x mirrored to the left side.
# Joints come from the game (DressPerson): shoulder, elbow, knee, ankle. Folds are sharp on top and wide between.
RELIEF_HEAD = """
struct K { float3 Sh, El, Kn, Ft; float W;
  static float ridge(float3 q) { float d = 2.0 * H::n(q) - 1.0; return 1.0 - sqrt(d * d + 0.05); } // rounded: a knife edge reads as a cut
  static float wave(float a) { float s = 0.5 + 0.5 * sin(a); return s * s; }
  static float line_(float d, float w) { d /= w; return exp(-d * d); }
  static float box(float2 q, float2 c, float2 half_) { float2 d = half_ - abs(q - c); return smoothstep(0.0, 0.4, min(d.x, d.y)); }
  float arm(float3 P, float3 p) {
    float3 d = normalize(El - Sh), side = cross(d, float3(0, 1, 0));
    float te = dot(p - El, d), u = dot(p - Sh, side), v = p.y - Sh.y, warp = 6.0 * H::n(P * 0.10);
    float r = 0.70 * exp(-te * te / 75.0) * wave(te * 1.05 + warp + v * 0.28);
    r += 0.80 * ridge(float3(te * 0.075, u * 0.24, v * 0.24) + warp * 0.10);
    r += 0.30 * smoothstep(12.0, 20.0, te) * wave(te * 1.35 + warp);
    return r; }
  float h(float3 P) { float3 p = float3(abs(P.x), P.y, P.z); float r = 0.0, warp = 6.0 * H::n(P * 0.10);
%s
    return r; } };
"""
LEG = """
    float t = saturate((p.z - Ft.z) / (Kn.z - Ft.z)), dz = p.z - Kn.z;
    float ax = lerp(Ft.x, Kn.x, t), ay = lerp(Ft.y, Kn.y, t), dy = p.y - ay;
    r += 0.75 * ridge(float3(P.x * 0.19, P.y * 0.19, P.z * 0.045) + warp * 0.08);
    r += 0.65 * exp(-dz * dz / 80.0) * wave(dz * 0.95 + warp + dy * 0.35);
    float bottom = p.z - Ft.z - 10.0;
    r += 0.80 * exp(-bottom * bottom / 60.0) * wave(p.z * 1.05 + warp * 1.2 + p.x * 0.25);
    r -= 0.22 * line_(dy, 0.35) * smoothstep(ax - 1.0, ax + 3.0, p.x);
    r += 0.18 * box(float2(p.x, p.z), float2(ax, Kn.z), float2(6.5, 14.0)) * step(ay, p.y);
"""
RELIEF = {
    "M_Cloth_Sleeve": "r = arm(P, p);",
    "M_Cloth_Shirt": """
    float out_ = smoothstep(Sh.x + 1.0, Sh.x + 6.0, p.x);
    float trunk = 0.45 * ridge(float3(P.x * 0.20, P.y * 0.20, P.z * 0.05) + warp * 0.08) + 0.25 * ridge(P * 0.12);
    r = lerp(trunk, arm(P, p), out_) - 0.25 * line_(p.x - Sh.x - 1.5, 0.35) * step(Sh.z - 16.0, p.z);
    r += 0.12 * step(p.x, 1.6) * step(0.0, p.y);""",
    "M_Cloth_Shin": LEG,
    "M_Cloth_Trousers": LEG + """
    float2 c = float2(p.x, p.z - (W - 21.0)); float far = length(c);
    r += 0.30 * exp(-far * far / 260.0) * smoothstep(2.0, 6.0, far) * wave(atan2(c.y, c.x) * 7.0 + warp);
    r -= 0.25 * line_(p.x, 0.3) * step(W - 20.0, p.z);
    float hip = smoothstep(Kn.x + 3.0, Kn.x + 5.0, p.x);
    r += hip * (0.40 * box(float2(dy, p.z), float2(0.0, W - 43.0), float2(7.0, 9.0)) + 0.30 * box(float2(dy, p.z), float2(0.0, W - 36.0), float2(7.6, 2.6)));
    r += 0.28 * step(p.y, ay) * box(float2(p.x, p.z), float2(8.5, W - 16.0), float2(5.2, 6.5));
    float2 a = float2(9.0, W - 4.0), b = float2(15.0, W - 17.0) - a, q = float2(p.x, p.z) - a;
    r -= 0.35 * step(ay, p.y) * line_(length(q - b * saturate(dot(q, b) / dot(b, b))), 0.35);
    r += 0.10 * smoothstep(W - 5.0, W - 4.6, p.z);""",
    "M_Cloth_Vest": """
    r = 1.10 * ridge(float3(P.x * 0.11, P.y * 0.11, P.z * 0.04) + warp * 0.06) + 0.45 * ridge(P * 0.12);
    float low = p.z - W - 10.0;
    r += 0.40 * exp(-low * low / 60.0) * wave(p.z * 0.75 + warp + p.x * 0.18);
    float s = max(smoothstep(2.6, 2.3, abs(p.z - W - 6.0)), smoothstep(2.6, 2.3, abs(p.z - W - 14.0)));
    r += 0.10 * max(s, smoothstep(1.7, 1.4, abs(p.x - 10.5)) * step(W + 14.0, p.z));
    r += step(0.0, p.y) * (0.22 * smoothstep(0.7, 0.4, p.x) - 0.15 * line_(p.x - 1.4, 0.25));
    r += step(0.0, P.y) * step(0.0, P.x) * (0.25 * box(float2(p.x, p.z), float2(5.2, W + 27.0), float2(3.2, 5.0)) + 0.2 * box(float2(p.x, p.z), float2(5.2, W + 31.0), float2(3.6, 1.5)));""",
    "M_Cloth_Boots": "r = 0.14 * ridge(P * 0.30) + 0.05 * ridge(P * 0.9) + 0.18 * exp(-pow((p.z - Ft.z - 1.0) / 4.0, 2.0)) * wave(p.z * 1.6 + warp);",
    "M_Cloth_Gloves": "r = 0.16 * ridge(P * 0.45) + 0.06 * ridge(P * 1.1);",
    "M_Cloth_Belt": "float m = p.z - (W - 1.5); r = 0.08 * smoothstep(1.7, 1.5, abs(m)) + 0.05 * ridge(P * 0.7) + 0.15 * step(p.x, 2.6) * step(0.0, p.y) * smoothstep(0.9, 1.2, max(p.x * 0.55, abs(m) * 0.8));",
}


def relief(name):
    return RELIEF_HEAD % RELIEF.get(name, "r = 0.04 * ridge(P * 0.8);") + "K k_; k_.Sh = JSh; k_.El = JEl; k_.Kn = JKn; k_.Ft = JFt; k_.W = Waist;\n"


def material(name, color, rough, weave, code="", spec=0.1, bib=False, chest=False):
    path = DIR + "/" + name
    if eal.does_asset_exist(path):
        m = unreal.load_asset(path)
        lib.delete_all_material_expressions(m)
    else:
        m = tools.create_asset(name, DIR, unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("used_with_skeletal_mesh", True)
    m.set_editor_property("two_sided", True)
    def node(cls, **props):
        e = lib.create_material_expression(m, getattr(unreal, "MaterialExpression" + cls), -500, 0)
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e
    def custom(body, inputs, out):
        e = node("Custom", code=body, output_type=out)
        pins = []
        for n_, _ in inputs:
            i = unreal.CustomInput()
            i.set_editor_property("input_name", n_)
            pins.append(i)
        e.set_editor_property("inputs", pins)
        for n_, src in inputs:
            assert lib.connect_material_expressions(src, "", e, n_), n_
        return e
    pos = node("PreSkinnedPosition")
    interp = node("VertexInterpolator")
    lib.connect_material_expressions(pos, "", interp, "")
    tint = node("VectorParameter", parameter_name="Color", default_value=unreal.LinearColor(*color, 1.0))
    mask = node("ComponentMask", r=True, g=True, b=True, a=False)
    lib.connect_material_expressions(tint, "", mask, "")
    waist = node("ScalarParameter", parameter_name="Waist", default_value=100.0)
    inputs = [("P", interp), ("C", mask), ("Waist", waist)]
    for n_, v in (("Dirt", 0.0), ("Wet", 0.0), ("Bib", 0.0)):
        inputs.append((n_, node("ScalarParameter", parameter_name=n_, default_value=v)))
    second = node("VectorParameter", parameter_name="Color2", default_value=unreal.LinearColor(0.05, 0.08, 0.14, 1.0))
    mask2 = node("ComponentMask", r=True, g=True, b=True, a=False)
    lib.connect_material_expressions(second, "", mask2, "")
    inputs.append(("C2", mask2))
    for n_, v in (("JSh", (17.0, -3.0, 141.0)), ("JEl", (36.0, -4.0, 121.0)), ("JKn", (11.0, 0.0, 50.0)), ("JFt", (13.0, -4.0, 8.0))):
        at = node("VectorParameter", parameter_name=n_, default_value=unreal.LinearColor(*v, 0.0))
        only = node("ComponentMask", r=True, g=True, b=True, a=False)
        lib.connect_material_expressions(at, "", only, "")
        inputs.append((n_, only))
    # weave: threads per cm; wear: paler, dustier patches.
    base = NOISE + relief(name) + """
float thread = H::n(P * %f) - 0.5;
float wear = H::n(P * 0.09) * 0.6 + H::n(P * 0.35) * 0.4 - 0.5;
// Overalls: a bib and two straps of the second colour over the shirt.
float bib = step(0, P.y) * step(abs(P.x), 12.0) * step(P.z, Waist + 26.0);
float strap = step(abs(abs(P.x) - 9.5), 2.2) * step(Waist, P.z);
float3 c = lerp(C, C2, Bib * max(bib, strap)) * (1.0 + thread * 0.16 + wear * %f);
c *= lerp(0.62, 1.10, saturate(k_.h(P) * 1.1)); // the bottom of a fold keeps the dust and the shade
float dust = saturate(1.0 - P.z / 45.0) * H::n(P * 0.22);
c = lerp(c, float3(0.16, 0.10, 0.055), dust * 0.45);
c = lerp(c, float3(0.085, 0.052, 0.028), Dirt * saturate(H::n(P * 0.13) * 1.6 + saturate(1.0 - P.z / 90.0) - 0.45));
c *= 1.0 - 0.4 * Wet;
c *= %f; // light enough to show its folds in the shade
%s
return c;
""" % (weave, 0.10 if name == "M_Cloth_Vest" else 0.24, 1.0 if name in ("M_Cloth_Vest", "M_Cloth_Gloves") else 1.2, code)
    assert lib.connect_material_property(custom(base, inputs, unreal.CustomMaterialOutputType.CMOT_FLOAT3), "", MP.MP_BASE_COLOR)
    r = custom(NOISE + "float r = %f + (H::n(P * 0.8) - 0.5) * 0.18;\n%s\nreturn r;" % (rough, ROUGH.get(name, "")), inputs, unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    assert lib.connect_material_property(r, "", MP.MP_ROUGHNESS)
    assert lib.connect_material_property(node("Constant", r=spec), "", MP.MP_SPECULAR)
    # The relief tilts the normal: its slope over the surface, from the change of place from one pixel to the next.
    m.set_editor_property("tangent_space_normal", False)
    here = node("WorldPosition", world_position_shader_offset=unreal.WorldPositionIncludedOffsets.WPT_CAMERA_RELATIVE_NO_OFFSETS)
    bumps = NOISE + relief(name) + """
const float e = 0.12; float h0 = k_.h(P);
float3 g = float3(k_.h(P + float3(e, 0, 0)) - h0, k_.h(P + float3(0, e, 0)) - h0, k_.h(P + float3(0, 0, e)) - h0) / e;
float3 px = ddx(P), py = ddy(P), wx = ddx(Here), wy = ddy(Here);
g *= saturate(1.6 - 1.2 * max(length(px), length(py))); // far away a pixel is wider than a fold
float3 a = cross(wy, N), b = cross(N, wx); float det = dot(wx, a);
float3 slope = sign(det) * (dot(g, px) * a + dot(g, py) * b) / max(abs(det), 1e-8);
float steep = length(slope); slope *= min(1.0, 1.1 / max(steep, 1e-4));
return normalize(N - slope);
"""
    tilt = custom(bumps, inputs + [("Here", here), ("N", node("VertexNormalWS"))], unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    assert lib.connect_material_property(tilt, "", MP.MP_NORMAL)
    if chest:  # (chest: how far behind the mesh middle the front goes, cm) the wearer's own eyes, looking down, see past the chest: its front is pressed back; the shadow keeps it
        own = node("ScalarParameter", parameter_name="OwnView", default_value=0.0)
        ahead = node("VectorParameter", parameter_name="OwnForward", default_value=unreal.LinearColor(0.0, 0.0, 0.0, 0.0))
        flat = node("ComponentMask", r=True, g=True, b=True, a=False)
        lib.connect_material_expressions(ahead, "", flat, "")
        press = custom("return -F * (Own * max(P.y + %.1f, 0.0) * smoothstep(Waist + 4.0, Waist + 44.0, P.z));" % chest,
                       [("P", pos), ("Waist", waist), ("Own", own), ("F", flat)], unreal.CustomMaterialOutputType.CMOT_FLOAT3)
        sw = node("ShadowReplace")
        assert lib.connect_material_expressions(press, "", sw, "Default")
        assert lib.connect_material_expressions(node("Constant3Vector", constant=unreal.LinearColor(0.0, 0.0, 0.0, 0.0)), "", sw, "Shadow")
        assert lib.connect_material_property(sw, "", MP.MP_WORLD_POSITION_OFFSET)
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    lib.recompile_material(m)
    eal.save_loaded_asset(m, False)
    return m


STRIPE = "float s = max(step(abs(P.z - Waist - 6.0), 2.4), step(abs(P.z - Waist - 14.0), 2.4)); s = max(s, step(abs(abs(P.x) - 10.5), 1.5) * step(Waist + 14.0, P.z));"
ROUGH = {"M_Cloth_Vest": STRIPE + " r = lerp(r, 0.28, s);"}
MATS = {
    "shirt": material("M_Cloth_Shirt", (0.035, 0.048, 0.072), 0.85, 3.5, chest=7.5, code=
                      "c *= 1.0 - 0.35 * step(abs(P.x), 0.25) * step(0, P.y); c *= 1.0 - 0.6 * step(length(float2(P.x, fmod(P.z, 9.0) - 4.5)), 0.6) * step(0, P.y);"),
    "sleeve": material("M_Cloth_Sleeve", (0.035, 0.048, 0.072), 0.85, 3.5),
    "arms": unreal.load_asset(DIR + "/M_Human_Body"),
    "legs": unreal.load_asset(DIR + "/M_Human_Body"),
    "shin": material("M_Cloth_Shin", (0.055, 0.050, 0.038), 0.9, 2.6),
    "trousers": material("M_Cloth_Trousers", (0.055, 0.050, 0.038), 0.9, 2.6,
                         "c *= 1.0 - 0.25 * step(abs(P.x), 0.3) * step(Waist - 20.0, P.z);"),
    "vest": material("M_Cloth_Vest", (0.85, 0.20, 0.008), 0.7, 3.0, chest=6.0, code=
                     STRIPE + " c = lerp(c, float3(0.55, 0.57, 0.58), s); c *= 1.0 - 0.7 * step(abs(P.x), 0.35) * step(0, P.y);"),
    "boots": material("M_Cloth_Boots", (0.16, 0.075, 0.022), 0.5, 1.4, "", 0.35),
    "hands": material("M_Cloth_Gloves", (0.32, 0.19, 0.055), 0.75, 1.8, ""),
    "belt": material("M_Cloth_Belt", (0.018, 0.012, 0.008), 0.5, 2.0,
                     "float k = step(abs(P.x), 2.6) * step(0, P.y); c = lerp(c, float3(0.35, 0.30, 0.20), k);", 0.4),
    "sole": material("M_Cloth_Sole", (0.012, 0.010, 0.009), 0.9, 1.0, ""),
}


def save(who, size, b, parts):
    dm = unreal.DynamicMesh()
    GS_W.copy_bones_from_mesh(b.dm, dm)
    GS_W.mesh_create_bone_weights(dm)
    base = 0
    for index, slot in enumerate(SLOTS):
        for g in [g for g in parts if g["slot"] == slot]:
            buf = unreal.GeometryScriptSimpleMeshBuffers()
            buf.set_editor_property("vertices", [unreal.Vector(*p) for p in g["pos"]])
            buf.set_editor_property("normals", [unreal.Vector(*n) for n in g["nrm"]])
            buf.set_editor_property("uv0", [unreal.Vector2D(p[0] * 0.01 + p[1] * 0.007, p[2] * 0.01) for p in g["pos"]])
            buf.set_editor_property("triangles", [unreal.IntVector(*t) for t in g["tri"]])
            unreal.GeometryScript_MeshEdits.append_buffers_to_mesh(dm, buf, index)
            for i, w in enumerate(g["wgt"]):
                top = sorted(w.items(), key=lambda kv: -kv[1])[:8]
                total = sum(v for _, v in top) or 1.0
                weights = []
                for bone, v in top:
                    bw = unreal.GeometryScriptBoneWeight()
                    bw.set_editor_property("bone_index", bone)
                    bw.set_editor_property("weight", v / total)
                    weights.append(bw)
                GS_W.set_vertex_bone_weights(dm, base + i, weights)
            base += len(g["pos"])
    path = "%s/%s_Worker%d" % (DIR, who[0], size)
    if eal.does_asset_exist(path):
        assert eal.delete_asset(path)
    opts = unreal.GeometryScriptCreateNewSkeletalMeshAssetOptions()
    opts.set_editor_property("materials", {unreal.Name(s): MATS[s] for s in SLOTS})
    opts.set_editor_property("enable_recompute_normals", False)
    opts.set_editor_property("enable_recompute_tangents", True)
    opts.set_editor_property("use_mesh_bone_proportions", True)
    res = GS_N.create_new_skeletal_mesh_asset_from_mesh(dm, b.full.skeleton, path, opts)
    asset = unreal.load_asset(path)
    assert asset, res
    eal.save_loaded_asset(asset, False)
    slots = [str(m.material_slot_name) for m in asset.materials]
    unreal.log("MHPROBE %s worker: %d vertices, %d triangles, slots %s, waist %.1f neck %.1f boot %.1f" % (
        who, base, sum(len(g["tri"]) for g in parts), slots, b.waist, b.neck, b.boot))


GS_N = unreal.GeometryScript_NewAssetUtils
PEOPLE = [w for w in ("M1", "F1") if eal.does_asset_exist("%s/%s_FullBody" % (DIR, w))]
for who in PEOPLE:
    for size in range(3):
        body, parts = build(who, size)
        save(who, size, body, parts)

# What the game loads, and everything that pulls in, must stay inside /Game and /Engine: own.py sees to the rest.
# Only the game's assets stay in the folder: the sources need the MetaHuman plugin to load.
for who in PEOPLE:
    for gone in (who + "_FullBody",):
        if eal.does_asset_exist(DIR + "/" + gone):
            unreal.log("MHPROBE removed %s: %s" % (gone, eal.delete_asset(DIR + "/" + gone)))
unreal.log("MHPROBE cloth done")
unreal.SystemLibrary.quit_editor()
