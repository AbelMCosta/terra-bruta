# Creates the six materials of Source/TerraBruta/Terrain/MATERIALS.md under /Game/Terra/Terrain.
# Soil scans from Assets/Tex become T_<Soil>_<BC|N|ORH> (ORH = occlusion, roughness, height) and three
# texture arrays, so that one pixel only pays for the soils it actually shows. Idempotent.
# Run (materials only compile with a renderer, so no -nullrhi):
# UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this> -unattended -nosplash -RenderOffscreen -AllowCommandletRendering
# Source folder: env TERRA_TEX, default <project of this script>/Assets/Tex.
import os
import runpy
import subprocess
import tempfile

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
lib = runpy.run_path(os.path.join(HERE, "build_props.py"), run_name="tb_lib")
MEL, MP, Graph, material, out, finish = (lib[k] for k in ("MEL", "MP", "Graph", "material", "out", "finish"))

DEST = "/Game/Terra/Terrain"
SRC = os.environ.get("TERRA_TEX") or os.path.normpath(os.path.join(HERE, "..", "..", "Assets", "Tex"))
PACK = os.path.join(tempfile.gettempdir(), "terra", "pack")
# array slice -> (asset name, scan set)
SLICES = [("Topsoil", "topsoil"), ("Sand", "sand"), ("Clay", "clay"), ("Gravel", "gravel"), ("Mud", "mud"),
          ("Bedrock", "cliff"), ("Ore", "ore"), ("Litter", "dirt"), ("Pebbles", "pebbles")]


def fail(msg):
    unreal.log_error("TERRA_ASSETS terrain: " + msg)
    raise RuntimeError(msg)


# ------------------------------------------------------------------ textures
_PS = r"""
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @'
using System; using System.Drawing; using System.Drawing.Imaging; using System.Runtime.InteropServices;
public static class Orh {
  static byte[] Read(string p, int w, int h) {
    using (var s = new Bitmap(p)) using (var b = new Bitmap(w, h, PixelFormat.Format24bppRgb)) {
      using (var g = Graphics.FromImage(b)) g.DrawImage(s, 0, 0, w, h);
      var d = b.LockBits(new Rectangle(0, 0, w, h), ImageLockMode.ReadOnly, PixelFormat.Format24bppRgb);
      var a = new byte[d.Stride * h]; Marshal.Copy(d.Scan0, a, 0, a.Length); b.UnlockBits(d); return a;
    }
  }
  // offsets are in BGR order: 2 = red, 1 = green
  public static void Pack(string ao, int cao, string rough, int crough, string height, string dst) {
    var A = Read(ao, 2048, 2048); var R = Read(rough, 2048, 2048); var H = Read(height, 2048, 2048);
    using (var o = new Bitmap(2048, 2048, PixelFormat.Format24bppRgb)) {
      var d = o.LockBits(new Rectangle(0, 0, 2048, 2048), ImageLockMode.WriteOnly, PixelFormat.Format24bppRgb);
      var x = new byte[d.Stride * 2048];
      // stretch the height to the full range (2nd..98th percentile): the scans use very different ranges
      var hist = new int[256]; for (int i = 2; i < H.Length; i += 3) hist[H[i]]++;
      int lo = 0, hi = 255, n = 0; while (lo < 254 && (n += hist[lo]) < 2048 * 2048 / 50) lo++;
      n = 0; while (hi > lo + 1 && (n += hist[hi]) < 2048 * 2048 / 50) hi--;
      for (int y = 0; y < 2048; y++) for (int i = 0; i < 2048; i++) {
        int k = y * d.Stride + i * 3;
        x[k + 2] = A[k + cao]; x[k + 1] = R[k + crough];
        x[k] = (byte)Math.Max(0, Math.Min(255, (H[k + 2] - lo) * 255 / (hi - lo)));
      }
      Marshal.Copy(x, 0, d.Scan0, x.Length); o.UnlockBits(d); o.Save(dst, ImageFormat.Png);
    }
  }
}
'@
[Orh]::Pack($env:ORH_AO, [int]$env:ORH_CAO, $env:ORH_R, [int]$env:ORH_CR, $env:ORH_H, $env:ORH_DST)
"""


def source(scan, kind):
    return os.path.join(SRC, "%s_%s.jpg" % (scan, kind))


def pack_orh(name, scan):
    dst = os.path.join(PACK, "T_%s_ORH.png" % name)
    arm = source(scan, "arm")
    if os.path.isfile(arm):
        ao, cao, rough, crough = arm, 2, arm, 1
    else:
        ao, cao, rough, crough = source(scan, "ao"), 2, source(scan, "rough"), 2
    height = source(scan, "height")
    newest = max(os.path.getmtime(p) for p in (ao, rough, height))
    if os.path.isfile(dst) and os.path.getmtime(dst) >= newest:
        return dst
    os.makedirs(PACK, exist_ok=True)
    env = dict(os.environ, ORH_AO=ao, ORH_CAO=str(cao), ORH_R=rough, ORH_CR=str(crough), ORH_H=height, ORH_DST=dst)
    r = subprocess.run(["powershell", "-NoProfile", "-NonInteractive", "-Command", "-"],
                       input=_PS + "\n\n", env=env, capture_output=True, text=True)
    if r.returncode or not os.path.isfile(dst):
        fail("ORH packing of %s failed: %s %s" % (name, r.stdout, r.stderr))
    return dst


KINDS = {"BC": (True, unreal.TextureCompressionSettings.TC_DEFAULT),
         "N": (False, unreal.TextureCompressionSettings.TC_NORMALMAP),
         "ORH": (False, unreal.TextureCompressionSettings.TC_MASKS)}


def import_one(path, asset, kind):
    full = "%s/%s" % (DEST, asset)
    stamp = "%d_%d" % (os.path.getsize(path), int(os.path.getmtime(path)))
    if unreal.EditorAssetLibrary.does_asset_exist(full):
        tex = unreal.load_asset(full)
        if unreal.EditorAssetLibrary.get_metadata_tag(tex, "TerraSource") == stamp:
            return tex, False
    task = unreal.AssetImportTask()
    for key, value in (("filename", path), ("destination_path", DEST), ("destination_name", asset),
                       ("automated", True), ("replace_existing", True), ("save", False)):
        task.set_editor_property(key, value)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    tex = unreal.load_asset(full)
    if not isinstance(tex, unreal.Texture2D):
        fail("import failed: " + path)
    srgb, compression = KINDS[kind]
    tex.set_editor_property("srgb", srgb)
    tex.set_editor_property("compression_settings", compression)
    if kind == "N":
        tex.set_editor_property("flip_green_channel", False)
        tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD_NORMAL_MAP)
    unreal.EditorAssetLibrary.set_metadata_tag(tex, "TerraSource", stamp)
    if not unreal.EditorAssetLibrary.save_loaded_asset(tex, False):
        fail("cannot save " + asset)
    return tex, True


def textures():
    """Returns the three Texture2DArray assets {kind: array}."""
    arrays = {}
    for kind in KINDS:
        slices, changed = [], False
        for name, scan in SLICES:
            path = pack_orh(name, scan) if kind == "ORH" else source(scan, "color" if kind == "BC" else "normal")
            if not os.path.isfile(path):
                fail("missing " + path)
            tex, fresh = import_one(path, "T_%s_%s" % (name, kind), kind)
            slices.append(tex)
            changed = changed or fresh
        asset = "TA_Soil_" + kind
        full = DEST + "/" + asset
        if unreal.EditorAssetLibrary.does_asset_exist(full):
            arr = unreal.load_asset(full)
        else:
            arr = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
                asset, DEST, unreal.Texture2DArray, unreal.Texture2DArrayFactory())
            changed = True
        if not arr:
            fail("cannot create " + asset)
        if changed or len(arr.get_editor_property("source_textures")) != len(slices):
            srgb, compression = KINDS[kind]
            arr.set_editor_property("compression_settings", compression)
            arr.set_editor_property("srgb", srgb)
            arr.set_editor_property("source_textures", slices)
            if not unreal.EditorAssetLibrary.save_loaded_asset(arr, False):
                fail("cannot save " + asset)
        arrays[kind] = arr
    return arrays


def array_node(g, arrays, kind):
    s = unreal.MaterialSamplerType
    sampler = {"BC": s.SAMPLERTYPE_COLOR, "N": s.SAMPLERTYPE_NORMAL, "ORH": s.SAMPLERTYPE_MASKS}[kind]
    return g.once("a" + kind, lambda: g.node("TextureObject", texture=arrays[kind], sampler_type=sampler))


# ------------------------------------------------------------------ soils
SOILS = ["Topsoil", "Sand", "Clay", "Gravel", "Mud", "Bedrock", "Coal", "Iron", "Copper", "Gold"]
PAL = runpy.run_path(os.path.join(HERE, "palette.py"))
# the shaders multiply soils by about 0.8, the table is divided by it
COLORS = [tuple(c / 0.8 for c in PAL[n.upper()]) for n in SOILS]

def soil_colors(g):
    return [("C%d" % i, g.vector(n + "Color", COLORS[i])) for i, n in enumerate(SOILS)]


TABLE = "#define PAL_ROAD float3(%f, %f, %f)\n" % tuple(c / 0.8 for c in PAL["ROAD"]) + r"""
const float kSlice[10] = { 0, 1, 2, 3, 4, 5, 6, 6, 6, 5 };
const float kTile[10]  = { 1.3, 0.9, 1.5, 0.75, 1.6, 2.6, 0.8, 1.1, 1.2, 1.9 };     // metres per repeat
const float kDepth[10] = { 5, 2.5, 5, 6, 2.5, 8, 5, 5, 5, 5 };                      // relief in cm
const float kRough[10] = { 0.92, 0.85, 0.80, 0.75, 0.55, 0.80, 0.45, 0.65, 0.60, 0.55 };
const float kContrast[10] = { 0.7, 0.55, 0.65, 0.75, 0.6, 0.75, 1.0, 0.8, 0.8, 0.75 };
const float kHue[10]   = { 0.12, 0.15, 0.08, 0.5, 0.08, 0.15, 0.1, 0.15, 0.15, 0.2 }; // how much of the scan's own colour
const float3 kColor[10] = { C0, C1, C2, C3, C4, C5, C6, C7, C8, C9 };
"""
# bone-dry soil is pale all the way through, not only its crust
# parched soil is as pale inside as on its crust: topsoil and clay turn to dust-coloured earth
TABLE += "#define ROCK_COOL float3(0.330, 0.300, 0.262)\n#define ROCK_WARM float3(0.500, 0.405, 0.292)\n"
TABLE += "#define PARCHED(m) (1 - smoothstep(0.09, 0.17, m))\n#define PALE float3(0.43, 0.345, 0.24)\n"
TABLE += "#define DUG_TONE(m) (lerp(%f, %f, smoothstep(%f, %f, m)) * lerp(1.5, 1.0, smoothstep(0.05, 0.16, m)))\n" % (PAL["DUG_DRY"], PAL["DUG_WET"], PAL["WET_FROM"], PAL["WET_TO"])

# ------------------------------------------------------------------ M_Terrain
# Cost budget: two soils, two projections (top + the dominant side), five shared noise lookups and a
# one-sample path beyond ~35 m.
TERRAIN_LIB = r"""
// A block of bedded rock. edge, bed: metres to its nearest joint and to the nearest bedding plane; dir, up: the way there.
struct FBlock { float edge, bed, id, layer, up; float3 dir; };
struct FSoil
{
    uint RockHash(int a, int b, int c)
    {
        uint h = asuint(a) * 0x85EBCA77u ^ asuint(b) * 0xC2B2AE3Du ^ asuint(c) * 0x9E3779B1u;
        h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15;
        return h;
    }
    float Rock01(int a, int b, int c) { return float(RockHash(a, b, c) >> 12) / 1048576.0; }
    float Border(int k) { return float(k) + 0.8 * (Rock01(k, 3, 5) - 0.5); }
    bool Joined(int k) { return (k & 1) != 0 && Rock01(k, 9, 4) < 0.55; }
    // The same blocks as BlockRelief in TerraRockFace.cpp, which carves the mesh: change both.
    FBlock Block(float3 q)
    {
        float zz = (q.z + 0.17 * q.x - 0.12 * q.y + 0.75 * sin(q.x * 0.23 + q.y * 0.17) + 0.22 * sin(q.y * 0.83 - q.x * 0.6)) / 1.35;
        int k = (int)floor(zz);
        if (zz < Border(k)) --k; else if (zz >= Border(k + 1)) ++k;
        float low = Border(k), high = Border(k + 1);
        [branch] if (Joined(k)) { --k; low = Border(k); } else if (Joined(k + 1)) high = Border(k + 2);
        float s1 = Rock01(k, 7, 1), size = 1.3 + 4.0 * s1 * s1;
        float2 c = float2(q.x + 1.1 * (Rock01(k, 13, 1) - 0.5) * q.z + 0.3 * sin(q.y * 0.9 + 1.0), q.y + 1.1 * (Rock01(k, 14, 1) - 0.5) * q.z + 0.3 * sin(q.x * 0.8)) / size + float2(17.31 * float(k & 63), 5.77 * float(k & 31));
        float2 ic = floor(c), fc = c - ic, r1 = 0, r2 = float2(1, 0);
        float d1 = 9, d2 = 9, id = 0;
        [unroll] for (int oy = -1; oy <= 1; ++oy) [unroll] for (int ox = -1; ox <= 1; ++ox)
        {
            uint h = RockHash((int)ic.x + ox, (int)ic.y + oy, k);
            float2 r = float2(ox, oy) + 0.1 + 0.8 * float2(h & 1023u, (h >> 10) & 1023u) / 1023.0 - fc;
            float d = dot(r, r);
            if (d < d1) { d2 = d1; r2 = r1; d1 = d; r1 = r; id = float(h >> 20) / 4095.0; }
            else if (d < d2) { d2 = d; r2 = r; }
        }
        FBlock o;
        float l = max(0.05, length(r2 - r1));
        o.edge = (d2 - d1) / (2 * l) * size;
        o.bed = min(zz - low, high - zz) * 1.35;
        o.up = high - zz < zz - low ? 1.0 : -1.0;
        o.id = id; o.layer = Rock01(k, 11, 2);
        o.dir = float3((r2 - r1) / l, 0);
        return o;
    }
    float Luma(float3 c) { return dot(c, float3(0.2126, 0.7152, 0.0722)); }
    float4 Noise(Texture2D T, float2 uv, float2 dx, float2 dy) { return T.SampleGrad(Material.Wrap_WorldGroupSettings, uv, dx, dy); }
    float4 Arr(Texture2DArray T, float2 uv, float slice, float2 dx, float2 dy)
    {
        return T.SampleGrad(Material.Wrap_WorldGroupSettings, float3(uv, slice), dx, dy);
    }
    float4 Mean(Texture2DArray T, float slice) { return T.SampleLevel(Material.Wrap_WorldGroupSettings, float3(0.5, 0.5, slice), 16); }
    // projection j: 0 top, 1 side facing x, 2 side facing y
    float2 Proj(float3 p, int j) { return j == 0 ? p.xy : (j == 1 ? float2(p.y, -p.z) : float2(p.x, -p.z)); }
    float2 Rot(float2 v) { return float2(0.7986 * v.x - 0.6018 * v.y, 0.6018 * v.x + 0.7986 * v.y); }
    float2 RotBack(float2 v) { return float2(0.7986 * v.x + 0.6018 * v.y, -0.6018 * v.x + 0.7986 * v.y); }
    // pw: x weight of the top projection, y weight of the side one, z index of the side one
    float4 Sample(Texture2DArray T, float3 p, float3 dpx, float3 dpy, float3 pw, float mixV, float slice, float tile)
    {
        float4 sum = 0;
        [loop] for (int k = 0; k < 2; ++k)
        {
            float w = k ? pw.y : pw.x;
            if (w < 0.02) continue;
            int j = k ? (int)pw.z : 0;
            float2 uv = Proj(p, j) / tile, dx = Proj(dpx, j) / tile, dy = Proj(dpy, j) / tile;
            [branch] if (mixV > 0.5) { uv = Rot(uv) * 0.81 + 0.37; dx = Rot(dx) * 0.81; dy = Rot(dy) * 0.81; }
            sum += Arr(T, uv, slice, dx, dy) * w;
        }
        return sum;
    }
    float3 Slope(Texture2DArray T, float3 p, float3 dpx, float3 dpy, float3 pw, float mixV, float slice, float tile)
    {
        float3 sum = 0;
        [loop] for (int k = 0; k < 2; ++k)
        {
            float w = k ? pw.y : pw.x;
            if (w < 0.02) continue;
            int j = k ? (int)pw.z : 0;
            float2 uv = Proj(p, j) / tile, dx = Proj(dpx, j) / tile, dy = Proj(dpy, j) / tile;
            bool turned = mixV > 0.5;
            if (turned) { uv = Rot(uv) * 0.81 + 0.37; dx = Rot(dx) * 0.81; dy = Rot(dy) * 0.81; }
            float2 n = Arr(T, uv, slice, dx, dy).rg * 2 - 1;
            if (turned) n = RotBack(n);
            n /= sqrt(saturate(1 - dot(n, n)) * 0.75 + 0.25);
            sum += w * (j == 0 ? float3(n.x, n.y, 0) : (j == 1 ? float3(0, n.x, -n.y) : float3(n.x, 0, -n.y)));
        }
        return sum;
    }
};
FSoil S;
// Small slides on a slope of dry sand: noise averaged along the fall line, so that it runs downhill on any shape.
// q: world metres, n: normal of the slope. Returns -1..1.
#define SAND_RUN(out_, q, n, qx, qy) \
{ \
    float2 fall_ = (n).xy / max(length((n).xy), 0.001); float run_ = 0; \
    [loop] for (int t_ = 0; t_ < 6; ++t_) run_ += S.Noise(TNoise, ((q) + fall_ * (t_ * 0.13)) / 0.83, (qx) / 0.83, (qy) / 0.83).r; \
    out_ = clamp((run_ / 6 - 0.5) * 5.0, -1, 1) * smoothstep(0.985, 0.93, (n).z); \
}
"""

TERRAIN = TERRAIN_LIB + TABLE + r"""
float3 N0 = normalize(VN);
float3 p = WP * 0.01;                                          // metres
float3 dpx = ddx(p), dpy = ddy(p);
float2 gx = dpx.xy, gy = dpy.xy;
float dist = Depth;
float closeW = 1 - smoothstep(CloseDist * 0.8, CloseDist * 3.0, dist);
float midW = 1 - smoothstep(MidDist * 0.5, MidDist * 1.4, dist);
float farK = smoothstep(MidDist * 1.1, MidDist * 1.8, dist);
float wetS = saturate(UV2.y);                                  // water on the surface: 1 under or just out of it, dries in minutes
float moisture = max(VCol.r, wetS * 0.72), compaction = VCol.g, loose = VCol.b, grass = VAlpha;

// ---- projections: top, plus the dominant side where the ground is steep
float3 Ng = normalize(cross(ddy(WP), ddx(WP)));
float3 an = UV2.x > 0.08 ? abs(normalize(Ng * (dot(Ng, N0) < 0 ? -1.0 : 1.0) + N0 * 0.45)) : abs(Ng);   // carved rock has many small faces: calmer, but never stretched
float top = smoothstep(0.60, 0.82, an.z);        // the face itself: a flat face beside a wall must not take the side projection
// The side is picked by the smooth normal on rock: by the face it would flip from one sliver of the mesh to the next.
float2 sideN = UV2.x > 0.08 ? abs(N0.xy) + float2(0.10 * sin(p.z * 3.1 + p.x * 1.3), 0) : an.xy;
float3 pw = float3(top, 1 - top, sideN.x > sideN.y ? 1.0 : 2.0);
// wall coordinates: along the face and up
float2 wp2 = float2(pw.z < 1.5 ? p.y : p.x, p.z);
float2 wx = float2(pw.z < 1.5 ? dpx.y : dpx.x, dpx.z), wy = float2(pw.z < 1.5 ? dpy.y : dpy.x, dpy.z);
float2 pk = p.xy + p.z * float2(0.83, 0.57), kx = gx + dpx.z * float2(0.83, 0.57), ky = gy + dpy.z * float2(0.83, 0.57);
float2 pf = pk, fx = kx, fy = ky;                              // finer noise: straight onto rock faces, or it would smear on leaning ones
if (UV2.x > 0.08 && top < 0.5) { pf = wp2 + 3.7; fx = wx; fy = wy; }
#define NZ(scale, off) S.Noise(TNoise, pk * (scale) + (off), kx * (scale), ky * (scale))
#define NW(scale, off) S.Noise(TNoise, wp2 * (scale) + (off), wx * (scale), wy * (scale))

float4 nA = NZ(1.0 / 52.0, 0.57);                              // tens of metres
float2 pr = S.Rot(pf), grx = S.Rot(fx), gry = S.Rot(fy);
float4 nB = S.Noise(TNoise, pr / 9.0 + 0.21, grx / 9.0, gry / 9.0);   // metres
float4 nC = S.Noise(TNoise, pf / 2.3 + 0.71, fx / 2.3, fy / 2.3);                               // decimetres
float4 nD = top > 0.5 ? NZ(1.0 / 0.47, 0.43) : NW(1.0 / 0.47, 0.43);    // centimetres
float ds = DetailScale;
// The rim of a thin layer of loose soil (a track that has scuffed the yard) and of a damp patch is torn, not a line of cells.
float torn = (nC.r - 0.5) * 1.2 + (nD.g - 0.5) * 0.8;
loose *= saturate(1 + torn * 2.4 * (1 - smoothstep(0.02, 0.12, loose)));
float damp_ = (abs(ddx(VCol.r)) + abs(ddy(VCol.r))) / max(length(dpx) + length(dpy), 0.00001);   // change per metre
moisture = saturate(moisture * (1 + 0.35 * torn * smoothstep(0.02, 0.2, damp_)));
float mixV = smoothstep(0.47, 0.53, NZ(1.0 / 16.0, 0.83).g);

// ---- soil weights, borders broken up at decimetre and centimetre scale
float w[10];
float ore = saturate(UV3.x), kind = max(UV3.y, 0) / max(UV3.x, 0.001);
w[1] = UV0.x; w[2] = UV0.y; w[3] = UV1.x; w[4] = UV1.y; w[5] = UV2.x; w[6] = ore * step(1.25, kind);
w[7] = ore * step(kind, 0.25); w[8] = ore * step(0.25, kind) * step(kind, 0.75); w[9] = ore * step(0.75, kind) * step(kind, 1.25);
float sum = 0;
int i;
for (i = 1; i < 10; ++i) sum += w[i];
w[0] = saturate(1 - sum);
float faceW = (1 - top) * smoothstep(0.10, 0.30, UV2.x);             // a rock face is rock from its foot to its rim
for (i = 0; i < 10; ++i) w[i] = i == 5 ? max(w[i], faceW) : w[i] * (1 - faceW);
float2 jag = float2((nC.r - 0.5) * 1.3 + (nD.r - 0.5) * 0.7, (nC.g - 0.5) * 1.3 + (nD.g - 0.5) * 0.7);
jag *= lerp(0.3, 1.0, smoothstep(0.0, 1.0, top)) * (1 - 0.6 * saturate(loose * 3.0));
for (i = 0; i < 10; ++i)
{
    float n = ((i & 1) ? jag.x + jag.y : jag.x - jag.y) * ((i & 2) ? -1.0 : 1.0);
    w[i] = w[i] > 0.004 ? saturate(w[i] + n * saturate(w[i] * (1 - w[i]) * 4)) : 0;
}
int id[2] = { 0, 0 };
float iw[2] = { 0, 0 };
for (int k = 0; k < 2; ++k)
{
    float best = 0; int bi = 0;
    for (i = 0; i < 10; ++i) if (w[i] > best) { best = w[i]; bi = i; }
    id[k] = bi; iw[k] = best; w[bi] = 0;
}
float iws = max(iw[0] + iw[1], 0.001);

// weathered crust against freshly moved ground
float ramp = (abs(ddx(compaction)) + abs(ddy(compaction))) / max(length(dpx) + length(dpy), 0.00001);   // per metre
float cut = smoothstep(0.462, 0.494, compaction) * (1 - smoothstep(0.56, 0.68, compaction)) * (1 - smoothstep(0.2, 0.42, ramp));
float fresh = saturate(max(cut, loose * 6.0));
float aged = smoothstep(0.34, 0.42, compaction) * (1 - smoothstep(0.1, 0.25, ramp));   // not the blend across the edge of a cut
//              // naturally bare, loose ground (dunes, gravel pit) keeps its own colour
float looseW = saturate(loose * 3.0);
float packed = smoothstep(0.58, 0.82, compaction + (nC.r - 0.5) * 0.3 + (nD.g - 0.5) * 0.2);   // roads and yards

// Loose gravel shows river pebbles of every size and colour; rolled on roads it is fine and brown.
bool coarse = compaction + (nC.r - 0.5) * 0.06 < 0.57;
const float3 kPebble = float3(0.315, 0.300, 0.275);
#define SL(d) ((d) == 3 && coarse ? 8.0 : kSlice[d])
#define TL(d) ((d) == 3 && coarse ? 1.35 : kTile[d])
#define KC(d) ((d) == 3 && coarse ? kPebble : kColor[d])

// ---- one scan far larger than the rest: macro structure near, the only texture far away
int d0 = id[0];
float tile0 = TL(d0) / ds;
int j0 = top > 0.5 ? 0 : (int)pw.z;
float3 texL = S.Arr(TBC, S.Rot(S.Proj(p, j0)) * (0.23 / tile0) + 0.61, SL(d0), S.Rot(S.Proj(dpx, j0)) * (0.23 / tile0), S.Rot(S.Proj(dpy, j0)) * (0.23 / tile0)).rgb;
float lumL = S.Luma(texL) / max(S.Luma(S.Mean(TBC, SL(d0)).rgb), 0.01);

float3 albedo = (KC(id[0]) * iw[0] + KC(id[1]) * iw[1]) / iws * lerp(1.0, lumL, d0 == 5 ? 0.3 * (1 - smoothstep(2000, 6000, dist)) : 0.6);
if (d0 == 3 && coarse) albedo *= float3(0.86, 0.78, 0.69);      // the mean of the scan as it looks close by
float3 slope = 0;
float rough = (kRough[id[0]] * iw[0] + kRough[id[1]] * iw[1]) / iws;
float ao = 1, height = 0.5, metal = 0;
float rockW = (d0 >= 5) ? 1.0 : ((d0 == 3) ? 0.6 : 0.0);
float topW = id[0] == 0 ? iw[0] / iws : (id[1] == 0 ? iw[1] / iws : 0);
float gravelW = id[0] == 3 ? iw[0] / iws : (id[1] == 3 ? iw[1] / iws : 0);
albedo = lerp(albedo, PAL_ROAD * lerp(1.0, lumL, 0.35), gravelW * packed * 0.55);
float sandW = (id[0] == 1 || id[0] == 2 ? iw[0] / iws : 0) + (id[1] == 1 || id[1] == 2 ? iw[1] / iws : 0);
albedo = lerp(albedo, kColor[0] * lerp(1.0, lumL, 0.6), (sandW + gravelW) * (1 - smoothstep(0.6, 0.85, compaction)) * (1 - cut) * (1 - looseW) * aged * top * 0.88);

[branch] if (farK < 0.99)
{
    // one step of bump offset on the dominant soil gives the close ground its parallax
    [branch] if (dist < 1200 && top > 0.5)
    {
        float2 uv = p.xy / tile0;
        if (mixV > 0.5) uv = S.Rot(uv) * 0.81 + 0.37;
        float h0 = S.Arr(TORH, uv, SL(d0), gx / tile0, gy / tile0).b;
        float3 Vv = normalize(CamV);
        p.xy += Vv.xy / max(Vv.z, 0.4) * (h0 - 0.55) * kDepth[d0] * 0.012 * HeightStrength * (1 - 0.6 * compaction) * (1 - smoothstep(700, 1200, dist));
    }

    float3 orh[2];
    float hv[2], hmax = 0;
    for (int k = 0; k < 2; ++k)
    {
        orh[k] = float3(1, 0.5, 0.5); hv[k] = 0;
        [branch] if (iw[k] > 0.001)
        {
            int d = id[k];
            orh[k] = S.Sample(TORH, p, dpx, dpy, pw, mixV, SL(d), TL(d) / ds).rgb;
            hv[k] = iw[k] * 1.6 + orh[k].b * 0.9;
            hmax = max(hmax, hv[k]);
        }
    }
    float bw[2], bsum = 0;
    for (int k = 0; k < 2; ++k) { bw[k] = iw[k] > 0.001 ? max(0, hv[k] - (hmax - 0.18)) : 0; bsum += bw[k]; }
    for (int k = 0; k < 2; ++k) bw[k] /= max(bsum, 0.0001);

    topW = (id[0] == 0 ? bw[0] : 0) + (id[1] == 0 ? bw[1] : 0);
    float3 nA3 = 0, nSl = 0;
    float nR = 0, nAO = 0, nH = 0, nM = 0, nRock = 0;
    float crumb = saturate(1 - compaction) * 1.6;
    for (int k = 0; k < 2; ++k)
    {
        [branch] if (bw[k] > 0.004)
        {
            int d = id[k];
            bool river = d == 3 && coarse;
            float sl = SL(d), tile = TL(d) / ds;
            float3 tex = S.Sample(TBC, p, dpx, dpy, pw, mixV, sl, tile).rgb;
            float3 mean = S.Mean(TBC, sl).rgb;
            float lum = max(S.Luma(tex) / max(S.Luma(mean), 0.01), 0.02);
            float3 chroma = lerp(float3(1, 1, 1), tex / max(mean, 0.01) / lum, river ? 0.9 : kHue[d]);
            float contrast = (river ? 1.1 : kContrast[d]) * lerp(1.0, 0.55 + crumb * 0.45, closeW * 0.7 + 0.3);
            float3 c = KC(d) * pow(lum, contrast) * chroma * (d == 3 ? 0.78 : 1.0);
            float3 sg = S.Slope(TN, p, dpx, dpy, pw, mixV, sl, tile);
            c *= lerp(1.0, lumL, 0.3 * (1 - closeW * 0.5));
            float o = orh[k].r, r = kRough[d] + (orh[k].g - S.Mean(TORH, sl).g) * 0.45, m = 0, hh = orh[k].b;
            if (d == 0)          // topsoil: drifts, clumps, leaf litter, humus specks
            {
                c *= lerp(float3(1, 1, 1), float3(0.66, 0.62, 0.6), smoothstep(0.45, 0.7, nA.r));
                c *= lerp(0.72, 1.2, smoothstep(0.3, 0.7, nC.r));
                float litter = smoothstep(0.55, 0.68, nC.g * 0.7 + nB.r * 0.45 - 0.08) * midW * (1 - packed) * (1 - fresh) * top;
                [branch] if (litter > 0.01)
                {
                    float3 lt = S.Sample(TBC, p, dpx, dpy, pw, mixV, 7, 1.7 / ds).rgb;
                    c = lerp(c, lt * 0.9, litter);
                }
                c *= 1 - 0.5 * smoothstep(0.66, 0.86, nD.a) * closeW;
            }
            else if (d == 1)     // sand: lenses; wind ripples only on undisturbed flats, mica glints
            {
                c *= lerp(float3(1.08, 1.06, 1.04), float3(0.92, 0.74, 0.6), smoothstep(0.4, 0.66, nA.g));
                float amp = top * (1 - fresh) * (1 - packed) * (1 - smoothstep(0.55, 0.9, moisture)) * midW * smoothstep(0.35, 0.65, nB.r);
                float ph = dot(p.xy, float2(0.92, 0.39)) / 0.105 + nC.r * 3.2 + nB.g * 5.0;
                sg.xy += float2(0.92, 0.39) * cos(ph * 6.2832) * 0.3 * amp;
                c *= lerp(0.82, 1.15, nC.g) * (1 + (nD.a - 0.5) * 0.5 * closeW);
                r = lerp(r, 0.3, step(0.9, nD.a) * closeW);
            }
            else if (d == 2)     // clay: grey patches, smeared slabs when moist
            {
                float grey = smoothstep(0.52, 0.66, nB.g);
                c = lerp(c, S.Luma(c).xxx * float3(1.12, 1.05, 0.95), grey * 0.6) * lerp(0.82, 1.15, nC.r);
                float damp = smoothstep(0.25, 0.5, moisture), smear = lerp(0.3, 0.55, damp);
                // kneaded lumps and dents over the scan, warped so that they do not repeat
                float2 kneadU = S.Rot(p.xy) / 1.7 + (nB.gb - 0.5) * 0.9;
                float4 nE = S.Noise(TNoise, kneadU, S.Rot(gx) / 1.7, S.Rot(gy) / 1.7);
                c = lerp(c, KC(d) * lerp(c, KC(d), 0.75) / max(KC(d), 0.01) * lerp(1.0, lerp(0.84, 1.14, nE.r), midW) * lerp(0.9, 1.1, nD.g), smear);
                float dent = smoothstep(0.60, 0.78, nE.b) * smoothstep(0.35, 0.6, nB.g);
                sg = lerp(sg, float3((nE.rg - 0.5) * 0.8 + (nD.rg - 0.5) * lerp(0.25, 0.9, closeW) + (nC.rg - 0.5) * 0.5, 0) * top, smear * 0.93);
                sg *= lerp(1.6, 1.0, damp);
                hh = lerp(hh, saturate(0.5 + (nE.r - 0.5) * 0.8 + (nD.g - 0.5) * 0.3 - 0.25 * dent), smear);
                o = lerp(o, 1 - 0.3 * dent, smear);
                c *= 1 - 0.22 * dent * smear;
                r = lerp(r, 0.55, damp);
            }
            else if (d == 3)     // gravel: own tint per stone; rolled into brown fines where packed
            {
                if (river)   // seams of coarse stones and of sand, one above the other, where the ground is steep
                {
                    float seam = S.Noise(TNoise, float2((p.z + (nB.r - 0.5) * 0.25) * 0.62, 0.21), float2(dpx.z * 0.62, 0), float2(dpy.z * 0.62, 0)).r;
                    float bank = smoothstep(0.96, 0.86, N0.z);
                    c = lerp(c, kColor[1] * 0.8 * lerp(0.8, 1.2, nD.g), bank * smoothstep(0.60, 0.66, seam) * 0.6);
                }
                c *= lerp(river ? 0.88 : 0.7, river ? 1.12 : 1.3, nD.g) * lerp(float3(1.1, 1.0, 0.88), float3(0.9, 0.98, 1.08), nD.r);
                float fineM = saturate((0.62 - hh) * 4.0 + (nB.r - 0.5) * 2.2 + (nC.r - 0.5) * 1.6 - 0.2 + packed * 0.35) * (river ? 0.12 : 1.0);
                sg *= river ? 1.5 : 1.0;
                float3 fines = PAL_ROAD * lerp(0.75, 1.25, nC.g) * (1 + (nD.a - 0.5) * 0.6 * closeW);
                c = lerp(c, fines, fineM * lerp(0.82, 0.92, packed));
                sg *= lerp(1.0, 0.3, fineM);
                r = lerp(r, 0.95, fineM);
                o = lerp(o, 1.0, fineM * 0.6);
            }
            else if (d == 4)     // mud: smooth folds, suction holes, cracked skin while drying
            {
                sg.xy += (nC.rg - 0.5) * 0.9 * top;
                float holes = smoothstep(0.30, 0.10, nC.b) * smoothstep(0.45, 0.65, nB.g);
                c *= 1 - 0.45 * holes; hh *= 1 - 0.8 * holes;
                float dry = 1 - smoothstep(0.2, 0.5, moisture);
                float crack = smoothstep(0.62, 0.82, nD.b) * dry * midW;
                c = lerp(c, kColor[d] * 2.0 * lum, dry * 0.5) * (1 - 0.6 * crack);
                sg *= 0.6;
            }
            else if (d == 5)     // bedrock: fractures, quartz veins, lichen on old faces
            {
                float4 fr = top > 0.5 ? NZ(1.0 / 3.1, 0.33) : NW(1.0 / 3.1, 0.17);
                float crack = smoothstep(0.62, 0.86, fr.b) * midW;
                c *= (1 - 0.55 * crack) * lerp(0.75, 1.2, fr.r);
                hh *= 1 - 0.6 * crack; o *= 1 - 0.45 * crack;
                sg *= 1.5;
                sg.xy += (fr.rg - 0.5) * 0.7 * top;
                float vein = smoothstep(0.03, 0.008, abs(nB.r - 0.5)) * smoothstep(0.5, 0.7, nC.g);
                c = lerp(c, float3(0.5, 0.48, 0.44), vein); r = lerp(r, 0.4, vein);
            }
            else if (d == 6)     // coal: blocky cleats, mirror facets next to matte ones, brown margins
            {
                float facet = smoothstep(0.55, 0.7, nC.g);
                r = lerp(0.62, 0.16, facet);
                c *= 1 - 0.5 * smoothstep(0.65, 0.85, nD.b);
                float margin = saturate((1 - iw[k]) * 1.6 + smoothstep(0.62, 0.8, nB.r));
                c = lerp(c, float3(0.09, 0.055, 0.03) * lum, margin * 0.8); r = lerp(r, 0.85, margin);
                sg *= 1.4;
            }
            else if (d == 7)     // iron: rust bands on grey, ochre stains, metallic grains
            {
                float zz = p.z + (nC.r - 0.5) * 0.09 + (nB.g - 0.5) * 0.4 + p.x * 0.11 + p.y * 0.05;
                float band = S.Noise(TNoise, float2(zz * 2.6, 0.11), float2(dpx.z * 2.6, 0), float2(dpy.z * 2.6, 0)).r;
                float greyB = smoothstep(0.55, 0.66, band);
                c = lerp(c * lerp(0.7, 1.3, band), float3(0.15, 0.14, 0.14) * lum, greyB);
                c = lerp(c, float3(0.45, 0.24, 0.04) * lum, smoothstep(0.62, 0.8, nC.g) * (1 - greyB) * 0.8);
                float grain = smoothstep(0.62, 0.74, nD.a) * greyB;
                m = 0.6 * max(grain, greyB * 0.45); r = lerp(r, 0.35, grain);
                c = lerp(c, float3(0.4, 0.38, 0.37), grain * 0.7);
            }
            else if (d == 8)     // copper: malachite in the cracks, blue-green skin, brass flecks
            {
                float crust = smoothstep(0.52, 0.30, hh + (nC.g - 0.5) * 0.8);
                float stain = saturate(smoothstep(0.35, 0.65, nB.r) * 0.6 + crust + smoothstep(0.42, 0.2, nD.b) * smoothstep(0.45, 0.65, nC.r));
                float3 green = lerp(float3(0.025, 0.17, 0.11), float3(0.07, 0.36, 0.29), smoothstep(0.35, 0.65, nD.r)) * lerp(1.0, lum, 0.6);
                c = lerp(float3(0.19, 0.18, 0.165) * lum, green, saturate(stain * 1.1));
                float brass = step(0.82, nD.a) * (1 - stain * 0.6) * closeW;
                c = lerp(c, float3(0.9, 0.6, 0.25), brass); m = brass; r = lerp(r, 0.3, brass);
            }
            else                 // gold: white quartz veins in darker rock, sparse metallic flecks
            {
                float vein = max(smoothstep(0.075, 0.035, abs(nB.r - 0.5)), smoothstep(0.045, 0.015, abs(nC.g - 0.5)));
                c = lerp(float3(0.13, 0.115, 0.095) * lum, kColor[d] * 1.3 * lerp(1.0, lum, 0.35) * lerp(0.85, 1.15, nD.g), vein);
                r = lerp(r, 0.3, vein);
                float fleck = step(0.80, nD.a) * smoothstep(0.3, 0.7, vein + nC.g * 0.3);
                c = lerp(c, float3(1.0, 0.72, 0.28), fleck); m = fleck; r = lerp(r, 0.28, fleck);
            }
            if (d >= 1 && d <= 3)
            {
                float old = (1 - smoothstep(0.6, 0.85, compaction)) * (1 - cut) * (1 - looseW) * aged * top;
                c = lerp(c, kColor[0] * lum * lerp(0.75, 1.15, nC.g), old * 0.88);
            }
            float isRock = (d >= 5) ? 1.0 : ((d == 3) ? 0.6 : 0.0);
            nA3 += c * bw[k];
            nSl += sg * bw[k];
            nR += r * bw[k];
            nAO += o * bw[k];
            nH += hh * bw[k];
            nM += m * bw[k];
            nRock += isRock * bw[k];
        }
    }
    // rock keeps its relief whatever the compaction says, earth is flattened by it
    float press = lerp(1 - 0.75 * compaction, 1.0, saturate(nRock * 1.6 - 0.2));
    nSl *= NormalStrength * press * 1.9 * (1 + loose * 0.4);
    float aoK = AOStrength * min(0.45 + press * 0.55, 1.0) * (1 + 0.15 * loose);
    nAO = max(0.5, saturate(1 - (1 - nAO) * aoK - (1 - smoothstep(0.05, 0.4, nH)) * 0.15 * aoK * (1 - compaction)));
    albedo = lerp(nA3, albedo, farK);
    slope = nSl * (1 - farK);
    rough = lerp(nR, rough, farK);
    ao = lerp(nAO, 1.0, farK);
    height = nH; metal = nM * (1 - farK);
    rockW = lerp(nRock, rockW, farK);
}

// ---- steep faces: earth shows its layers, stones and roots; rock shows strata and blocks
float wall = 1 - top;
[branch] if (wall > 0.02)
{
    [branch] if (rockW <= 0.8)
    {
        float4 st4 = NW(1.0 / 1.7, nC.rg * 0.04);              // stones embedded in the face
        float4 root = NW(float2(1.0 / 0.9, 1.0 / 3.4), float2(nC.r, nB.g) * 0.09);
        float3 soil = (KC(id[0]) * iw[0] * iw[0] + KC(id[1]) * iw[1] * iw[1]) / max(iw[0] * iw[0] + iw[1] * iw[1], 0.001);
        float wave = p.z + 0.05 * sin(dot(p.xy, float2(2.3, 1.7))) + (nC.r - 0.5) * 0.05;
        float lay = S.Noise(TNoise, float2(wave * 0.9, 0.37 + wave * 0.137), float2(dpx.z * 0.9, 0), float2(dpy.z * 0.9, 0)).r;
        float3 ec = soil * lerp(float3(0.78, 0.74, 0.72), float3(1.16, 1.12, 1.05), smoothstep(0.42, 0.56, lay));
        ec *= 1 - 0.28 * smoothstep(0.10, 0.02, abs(frac(wave / 0.34) - 0.5));
        ec *= lerp(0.9, 1.1, nD.r) * lerp(0.93, 1.07, nC.g);
        // grooves the bucket teeth left, broken in places
        float ph = (wp2.x + 0.04 * sin(p.z * 3.0) + (nC.r - 0.5) * 0.22 + (nB.r - 0.5) * 0.3) * (6.2832 / 0.23);
        ec = lerp(ec, soil * lerp(0.9, 1.1, nD.r) * lerp(0.85, 1.12, nC.g), looseW);   // loose soil has no layers
        float cutM = smoothstep(0.40, 0.55, nB.g) * smoothstep(0.30, 0.5, nC.g) * midW * (1 - looseW) * (1 - gravelW);
        // along the way of the bucket the teeth scratch lengthwise, across it they leave upright marks
        float2 way = Tan.xy / max(length(Tan.xy), 0.001);
        float along_ = smoothstep(0.55, 0.85, abs(pw.z < 1.5 ? way.y : way.x));
        float ph2 = (p.z + 0.03 * sin(wp2.x * 1.7) + (nC.r - 0.5) * 0.10) * (6.2832 / 0.21);
        ph = along_ > 0.5 ? ph2 : ph;
        float groove = smoothstep(0.55, 0.95, sin(ph)) * cutM;
        ec *= (1 - 0.34 * groove) * (1 + 0.14 * smoothstep(-0.55, -0.95, sin(ph)) * cutM);
        float stone = smoothstep(0.30, 0.24, st4.b + (nD.r - 0.5) * 0.12) * smoothstep(0.50, 0.60, st4.g);
        float sdome = saturate(1 - st4.b / 0.30);
        ec *= 1 - 0.3 * smoothstep(0.38, 0.30, st4.b) * smoothstep(0.50, 0.60, st4.g) * (1 - stone);
        ec = lerp(ec, soil * lerp(0.45, 0.8, st4.r) * (0.6 + 0.8 * sdome) * (1 + (nD.a - 0.5) * 0.4), stone);
        float rootM = smoothstep(0.028, 0.008, abs(root.r - 0.5)) * smoothstep(0.45, 0.6, root.g) * midW * saturate(topW * 2);
        ec = lerp(ec, float3(0.17, 0.11, 0.055), rootM);
        if (coarse) ec = lerp(ec, albedo * lerp(0.75, 1.2, smoothstep(0.42, 0.56, lay)), 0.75 * gravelW);   // a gravel face is made of its stones
        albedo = lerp(albedo, ec, saturate(wall * 1.6 - 0.2));
        float2 tilt = (nD.rg - 0.5) * 0.45 + (st4.gr - 0.5) * stone * 1.6;
        if (along_ > 0.5) tilt.y += cos(ph) * 0.6 * cutM; else tilt.x += cos(ph) * 0.6 * cutM;
        float3 along = pw.z < 1.5 ? float3(0, 1, 0) : float3(1, 0, 0);
        slope += (along * tilt.x + float3(0, 0, 1) * (tilt.y - rootM * 0.6)) * wall * (0.35 + 0.65 * midW);
        rough = lerp(rough, 0.95, wall * 0.5);
    }
}
// ---- rock: beds and blocks in three dimensions, so nothing stretches on a face and nothing repeats
[branch] if (rockW > 0.8)
{
    float fp = max(length(dpx), length(dpy)) * 0.8;            // metres per pixel
    float bare = d0 == 5 ? 1.0 : 0.25;                         // ores keep their own look
    float stands = UV3.y < -0.015 && UV3.y > -0.5 ? saturate((-UV3.y - 0.02) / 0.36) : 0.5;
    float lumT = clamp(S.Luma(albedo) / max(S.Luma(KC(d0)), 0.01), 0.45, 1.6);
    // the mountain side: beds of about 4 m, blocks of 4 to 11 m
    FBlock big = S.Block(p / 3.3 + float3(37.0, 11.0, 5.3));
    float2 bigE = float2(big.edge, big.bed) * 3.3;
    float seam = max(smoothstep(0.42 + fp, 0.05, bigE.x) * 0.75, smoothstep(0.32 + fp, 0.03, bigE.y)) * lerp(1.0, 0.35, saturate(fp / 0.5));
    float4 nE = pw.x > 0.5 ? NZ(1.0 / 5.7, 0.13) : NW(1.0 / 5.7, 0.13);
    float bigTone = lerp(0.80, 1.18, big.layer) * lerp(0.90, 1.10, big.id);
    float3 rc = lerp(ROCK_COOL, ROCK_WARM, saturate(big.layer * 0.55 + (nA.g - 0.5) * 1.6 + 0.28 + (nE.r - 0.5) * 0.5)) * bigTone;
    rc *= lerp(0.88, 1.12, nB.r) * lerp(0.9, 1.1, nE.g);
    // beds and blocks of a metre, the ones the mesh is carved from
    float nearB = 1 - smoothstep(0.06, 0.16, fp);
    float3 tiltB = 0;
    float crack = 0;
    [branch] if (nearB > 0.01)
    {
        FBlock blk = S.Block(p);
        float jag_ = (nC.r - 0.5) * 0.07 + (nD.g - 0.5) * 0.035;
        float ej = max(blk.edge + jag_, 0), eb = max(blk.bed + jag_ * 0.7, 0);
        float cj = smoothstep(0.055 + fp, 0.012, ej) * smoothstep(0.45, 0.75, blk.id * 0.8 + nB.g * 0.5), cb = smoothstep(0.06 + fp, 0.015, eb) * smoothstep(0.30, 0.55, nB.b * 0.6 + nE.g * 0.4);
        crack = max(cj, cb * 0.9) * nearB * lerp(1.0, 0.5, smoothstep(0.008, 0.045, fp));
        float worn = saturate(smoothstep(0.03, 0.09, min(ej, eb)) * smoothstep(0.24, 0.10, min(ej, eb)));   // rubbed edges are paler
        rc *= lerp(1.0, lerp(0.84, 1.13, blk.layer) * lerp(0.90, 1.10, blk.id), nearB) * (1 + 0.16 * worn * nearB);
        rc *= lerp(1.0, lerp(0.74, 1.14, smoothstep(0.15, 0.75, stands)), nearB);
        tiltB = blk.dir * (smoothstep(0.16, 0.02, ej) * 0.55) + float3(0, 0, blk.up) * (smoothstep(0.16, 0.02, eb) * 0.6);
        // every block broken at a slightly different angle
        tiltB += float3(frac(blk.id * 7.31) - 0.5, frac(blk.id * 13.7) - 0.5, frac(blk.id * 23.9) - 0.5) * 0.30;
    }
    rc *= lerp(1.0, lumT, 0.75 * bare) * (1 - 0.62 * crack) * (1 - 0.42 * seam);
    // water has run down the faces
    float4 run = NW(float2(1.0 / 2.9, 1.0 / 21.0), nB.rg * 0.10);
    rc *= 1 - 0.20 * smoothstep(0.55, 0.72, run.g) * pw.y * (1 - 0.5 * saturate(fp * 3.0));
    // lichen in pale spots, moss and grass where earth can lie: on top, in the joints of old rock
    float old = smoothstep(0.90, 0.97, compaction);
    float lich = smoothstep(0.60, 0.70, nC.g * 0.55 + nE.b * 0.35 + nD.r * 0.12) * old * midW;
    rc = lerp(rc, float3(0.40, 0.39, 0.27) * lerp(0.8, 1.15, nD.g), lich * 0.45);
    float lie = N0.z + (nC.r - 0.5) * 0.30 + (nB.g - 0.5) * 0.35 + (crack + seam) * 0.12 - max(stands - 0.5, 0) * 0.3;
    float moss = smoothstep(0.62, 0.80, lie) * old * bare;
    albedo = lerp(albedo, rc, bare);
    float3 green = GrassCol / 0.8 * lerp(float3(0.62, 0.70, 0.55), float3(1.12, 1.05, 0.95), smoothstep(0.35, 0.65, nC.g * 0.6 + nE.r * 0.4));
    albedo = lerp(albedo, green, moss * 0.88);
    slope = slope * lerp(1.0, 0.75, bare) + (tiltB * nearB + float3(big.dir.xy * smoothstep(0.7, 0.05, bigE.x), big.up * smoothstep(0.6, 0.05, bigE.y)) * 0.35 * (1 - 0.5 * nearB)) * bare * (1 - 0.8 * moss);
    ao *= (1 - 0.45 * crack) * (1 - 0.25 * seam) * lerp(1.0, lerp(0.72, 1.0, smoothstep(0.1, 0.55, stands)), nearB);
    rough = lerp(rough, 0.95, moss);
}
// ---- dumped soil: lumps with shadowed gaps
[branch] if (looseW > 0.01 && midW > 0.01 && top > 0.3)
{
    float4 lp = top > 0.5 ? NZ(1.0 / 1.9, 0.07) : NW(1.0 / 1.9, 0.07);
    float k = looseW * midW * (1 - rockW * 0.5);
    float gap = smoothstep(0.42, 0.78, lp.b);
    slope.xy += (lp.rg - 0.5) * 1.3 * k + (nD.rg - 0.5) * 0.7 * k;
    albedo *= 1 + (-0.2 * gap + 0.02 + (lp.r - 0.5) * 0.4 + (nD.g - 0.5) * 0.3) * k;   // crumbs and the dark between them
    ao *= 1 - 0.25 * gap * k;
    rough = lerp(rough, 0.96, k);
}
rough -= 0.1 * compaction;

float skirt = step(0.5, -UV3.y);                              // marked in the mesh: a trench wall is no skirt
[branch] if (skirt > 0.01)
{
    float4 sk = NW(1.0 / 0.9, 0.29);
    albedo = lerp(albedo, float3(0.075, 0.052, 0.034) * lerp(0.6, 1.5, sk.r) * lerp(0.8, 1.2, sk.a), skirt);
    slope *= 1 - skirt; rough = lerp(rough, 0.95, skirt); ao = lerp(ao, 0.7, skirt); grass *= 1 - skirt;
}

fresh = lerp(fresh, 1.0, wall * (rockW > 0.8 ? 0.0 : 1.0));      // one even tone down a cut face

// freshly moved ground is darker and reads damp, the weathered surface has a paler crust
// beds of coarse stones, fine gravel and sand in a bank, seen from afar as well
[branch] if (coarse && gravelW > 0.05)
{
    float bank = smoothstep(0.985, 0.90, N0.z) * gravelW * (1 - looseW);
    float zb = p.z + (nB.r - 0.5) * 0.30 + (nA.g - 0.5) * 1.2;
    float b1 = S.Noise(TNoise, float2(zb * 0.62, 0.21 + zb * 0.09), float2(dpx.z * 0.62, 0), float2(dpy.z * 0.62, 0)).r;
    float b2 = S.Noise(TNoise, float2(zb * 0.23, 0.63), float2(dpx.z * 0.23, 0), float2(dpy.z * 0.23, 0)).g;
    float3 beds = lerp(float3(0.80, 0.78, 0.76), float3(1.20, 1.13, 1.02), smoothstep(0.43, 0.53, b1)) * lerp(0.82, 1.12, smoothstep(0.44, 0.54, b2));
    beds = lerp(beds, float3(1.16, 1.00, 0.80), smoothstep(0.58, 0.62, b2));      // a bed of sand
    albedo *= lerp(float3(1, 1, 1), beds, bank);
}
// parched earth is pale through and through
float paleW = PARCHED(moisture) * saturate((id[0] == 0 || id[0] == 2 ? iw[0] / iws : 0) + (id[1] == 0 || id[1] == 2 ? iw[1] / iws : 0));
[branch] if (paleW * fresh > 0.01)
{
    float3 mean0 = (kColor[id[0]] * iw[0] + kColor[id[1]] * iw[1]) / iws;
    float3 pale = PALE * clamp(S.Luma(albedo) / max(S.Luma(mean0), 0.01), 0.35, 1.6) * lerp(float3(1.12, 0.92, 0.78), float3(1, 1, 1), top);
    albedo = lerp(albedo, pale, paleW * fresh * lerp(0.75, 0.8, top));
}
float dug = DUG_TONE(moisture);
albedo *= lerp(float3(1.04, 1.03, 1.01), rockW > 0.8 ? float3(0.82, 0.79, 0.78) : dug.xxx, fresh);
rough -= 0.05 * fresh;
grass *= 1 - fresh;

// ---- marks left by blades, buckets and wheels, along the vertex tangent; faint and broken on roads
float markW = (cut * (1 - looseW) + packed * 0.06 * smoothstep(0.55, 0.75, nB.g)) * (1 - rockW * 0.7) * MarkStrength * top * midW * smoothstep(-0.008, -0.002, UV3.y);   // -0.01: nothing has passed here
[branch] if (markW > 0.01)
{
    float2 T = Tan.xy;
    float tl = length(T);
    T = tl > 0.01 ? T / tl : float2(1, 0);
    float2 B2 = float2(-T.y, T.x);
    float2 q = float2(dot(p.xy, T), dot(p.xy, B2)), qx = float2(dot(gx, T), dot(gx, B2)), qy = float2(dot(gy, T), dot(gy, B2));
    float2 sc = float2(1.0 / 14.0, 1.0 / 2.2);
    q.y += (nC.r - 0.5) * 0.08;
    float a = S.Noise(TNoise, q * sc + 0.3, qx * sc, qy * sc).a;
    float b = S.Noise(TNoise, q * sc + float2(0.3, 0.3 + 0.006), qx * sc, qy * sc).a;
    slope.xy += B2 * (b - a) * 1.5 * markW;
    albedo *= 1 + (a - 0.5) * 0.15 * markW;
    rough -= saturate(a - 0.55) * markW * 0.5 * cut;
}

// ---- edges of cuts
float3 px3 = ddx(WP), py3 = ddy(WP);
float curv = dot(ddx(N0), px3) / max(dot(px3, px3), 0.001) + dot(ddy(N0), py3) / max(dot(py3, py3), 0.001);
float convex = smoothstep(0.02, 0.09, curv), concave = smoothstep(0.02, 0.09, -curv);
albedo *= 1 + convex * 0.22 - concave * 0.3;
ao *= 1 - concave * 0.35;

// ---- parched earth: a pale crust, broken into plates a hand to an arm wide
float earthW = topW + (id[0] == 2 ? iw[0] / iws : 0) + (id[1] == 2 ? iw[1] / iws : 0);
float parched = saturate(earthW) * (1 - smoothstep(0.10, 0.17, moisture)) * (1 - fresh) * smoothstep(0.5, 0.9, top) * (1 - smoothstep(0.75, 0.85, compaction));
[branch] if (parched > 0.01)
{
    float lumP = S.Luma(albedo);
    albedo = lerp(albedo, float3(0.50, 0.405, 0.285) * lerp(0.55, 1.35, saturate(lumP / 0.4)) * lerp(0.86, 1.1, nB.g), parched * 0.85);
    rough = lerp(rough, 0.95, parched);
    float seen = parched * (1 - smoothstep(2200, 4200, dist));
    [branch] if (seen > 0.01)
    {
        float2 q = (p.xy + (nC.rg - 0.5) * 0.10) / 0.34, base = floor(q), fr = q - base, mr = 0, mg = 0;
        float md = 8;
        for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x)
        {
            float2 o = float2(x, y), h = frac(sin(float2(dot(base + o, float2(127.1, 311.7)), dot(base + o, float2(269.5, 183.3)))) * 43758.5453);
            float2 r = o + h * 0.9 - fr; float dd = dot(r, r);
            if (dd < md) { md = dd; mr = r; mg = o; }
        }
        float edge = 8; float2 en = 0;
        for (int y = -2; y <= 2; ++y) for (int x = -2; x <= 2; ++x)
        {
            float2 o = mg + float2(x, y), h = frac(sin(float2(dot(base + o, float2(127.1, 311.7)), dot(base + o, float2(269.5, 183.3)))) * 43758.5453);
            float2 r = o + h * 0.9 - fr, dv = r - mr;
            if (dot(dv, dv) > 0.0001) { float e = dot(0.5 * (mr + r), normalize(dv)); if (e < edge) { edge = e; en = normalize(dv); } }
        }
        edge *= 0.34;                                              // metres to the crack
        float px = max(length(gx), length(gy)), open = 0.004 + 0.011 * smoothstep(0.35, 0.65, nB.r);
        float crack = (1 - smoothstep(open, open + 0.006 + px, edge)) * saturate(open / max(px, 0.0001) * 1.5) * smoothstep(0.28, 0.45, nB.r * 0.6 + nC.b * 0.4) * seen;
        albedo *= 1 - 0.72 * crack;
        ao *= 1 - 0.6 * crack;
        slope.xy += en * smoothstep(0.07, 0.015, edge) * (1 - crack) * 0.35 * seen;   // curled rims
        slope *= 1 - 0.7 * crack;
    }
}

// ---- moisture
float soilM = smoothstep(0.02, 0.9, moisture);
albedo *= 1 - WetDarkening * soilM * lerp(1.0, 0.5, rockW) * (rockW > 0.8 ? 1.0 : 1 - fresh);   // dug soil: DUG_TONE already
float wetR = smoothstep(0.35, 0.95, moisture + (nD.g - 0.5) * 0.15);
rough = lerp(rough, max(WetRough, d0 == 2 ? 0.42 : 0.05), wetR * lerp(1.0, 0.7, rockW) * lerp(0.65, 1.0, 1 - smoothstep(0.3, 0.75, height)));
albedo = lerp(albedo, albedo * albedo / max(S.Luma(albedo), 0.02), wetR * 0.3);
float level = smoothstep(0.82, 1.0, moisture) * 0.75 * smoothstep(0.93, 0.99, N0.z);
float film = smoothstep(0.0, 0.08, level - (height * 0.7 + (nC.r - 0.5) * 0.5));
slope *= 1 - film * 0.96;
rough = lerp(rough, 0.04, film);
albedo *= lerp(1.0, 0.75, film);

// ---- grass cover, matching the tufts in the distance; the border is ragged at two scales
float rawTop = saturate(1 - (UV0.x + UV0.y + UV1.x + UV1.y + UV2.x + UV3.x));
float fade = saturate(rawTop * 1.5 - 0.35 + (nC.r - 0.5) * 1.1 + (nD.g - 0.5) * 0.7 + (nB.b - 0.5) * 0.3);
float cover = saturate(grass * 2.0) * fade * topW;
float gm = smoothstep(-0.14, 0.14, cover * 1.55 - 0.25 - (nC.g * 0.5 + nD.r * 0.45) + (0.5 - height) * 0.3) * step(0.02, grass) * smoothstep(0.1, 0.8, top);
[branch] if (gm > 0.01)
{
    float llum = 1, lit = 0;
    float3 lt = 0;
    [branch] if (midW > 0.01)
    {
        lt = S.Sample(TBC, p, dpx, dpy, pw, mixV, 7, 1.1 / ds).rgb;
        llum = lerp(1.0, S.Luma(lt) / S.Luma(S.Mean(TBC, 7).rgb), midW);
    }
    float gp = S.Noise(TNoise, S.Rot(p.xy) / 23.0, S.Rot(gx) / 23.0, S.Rot(gy) / 23.0).r;
    float gd = S.Noise(TNoise, p.xy / 42.0, gx / 42.0, gy / 42.0).g;
    float3 gc = lerp(GrassCol, DryCol, max(smoothstep(0.55, 0.75, gd), 1 - smoothstep(0.09, 0.22, moisture))) * lerp(0.85, 1.15, gp) / 0.8;
    gc *= lerp(1.0, llum, 0.35 * midW) * lerp(1.0, lerp(0.86, 1.14, nC.g), midW);
    gc = lerp(gc, gc * 0.55, closeW * smoothstep(0.5, 0.75, nD.r) * 0.6);
    float farG = smoothstep(1100, 3600, dist);
    [branch] if (farG > 0.01)
    {
        float4 g2 = S.Noise(TNoise, p.xy / 71.0 + 0.3, gx / 71.0, gy / 71.0);
        float2 rq = S.Rot(p.xy + (g2.rg - 0.5) * 30.0), rx = S.Rot(gx), ry = S.Rot(gy);   // warped: no grid
        float4 g1 = S.Noise(TNoise, rq / 19.0, rx / 19.0, ry / 19.0);
        float4 g3 = dist < 9000 ? S.Noise(TNoise, S.Rot(rq) / 5.3 + 0.6, S.Rot(rx) / 5.3, S.Rot(ry) / 5.3) : float4(0.5, 0.5, 0.5, 0.5);
        float clump = smoothstep(0.38, 0.62, g1.r * 0.5 + g3.g * 0.3 + g2.b * 0.2);
        gc *= lerp(1.0.xxx, lerp(float3(0.66, 0.72, 0.66), float3(1.38, 1.28, 1.0), clump), farG);
        gc *= 1 - 0.22 * farG * smoothstep(0.55, 0.85, g3.b) * (1 - smoothstep(6000, 14000, dist));
        slope.xy += (g3.rg - 0.5) * 0.9 * farG * gm * (1 - smoothstep(5000, 12000, dist));
    }
    albedo = lerp(albedo, gc * (1 - 0.3 * soilM), gm);
    rough = lerp(rough, 0.88, gm);
    ao = lerp(ao, ao * 0.5 + 0.5, gm);
}

float patchN = nB.r * 0.6 + S.Noise(TNoise, p.yx / 4.3 + nB.gb * 0.6, gy / 4.3, gx / 4.3).g * 0.4;
albedo *= lerp(1.0, lerp(0.84, 1.12, smoothstep(0.35, 0.65, patchN)) * lerp(0.92, 1.08, nC.g), packed * top * (1 - rockW * 0.3));

// ---- wheel ruts, dust and rain on packed ground
[branch] if (packed * top > 0.05)
{
    float wet = packed * smoothstep(0.095, 0.2, moisture);
    float trk = 0;
    [branch] if (dist < 7000)
    {
        float2 tq = p.xy / 23.0, tx = gx / 23.0, ty = gy / 23.0;
        float n0 = S.Noise(TNoise, tq, tx, ty).g, e = 1.0 / 256.0;
        float2 gr = float2(S.Noise(TNoise, tq + float2(e, 0), tx, ty).g - n0, S.Noise(TNoise, tq + float2(0, e), tx, ty).g - n0) / (e * 23.0);
        float d = (n0 - 0.5) / max(length(gr), 0.004);          // metres to a meandering line
        float u = abs(d) - 0.95;
        trk = smoothstep(0.30, 0.18, abs(u)) * smoothstep(0.40, 0.55, nB.r + 0.1) * packed * top;
        float tread = sin((p.x + p.y) * 24.0) * sin((p.x - p.y) * 9.0);
        albedo *= 1 - trk * (0.32 - 0.18 * tread * closeW);
        slope.xy -= normalize(gr + 0.00001) * sign(d) * clamp(u / 0.2, -1, 1) * 0.3 * trk * midW;
    }
    albedo = lerp(albedo, albedo * 1.28 + 0.012, smoothstep(0.52, 0.72, patchN) * (1 - trk) * (1 - wet) * packed * top);
    float puddle = wet * smoothstep(0.46, 0.38, patchN * 0.7 + nC.r * 0.3 - trk * 0.2) * smoothstep(0.985, 0.998, N0.z);
    albedo *= lerp(1.0, 0.68, wet) * lerp(1.0, 0.7, puddle);
    rough = lerp(rough, 0.28, wet);
    rough = lerp(rough, 0.03, puddle);
    slope *= 1 - 0.95 * puddle;
}

// ---- macro variation
albedo *= (1 + (nA.b - 0.5) * 0.2) * (1 + (nA.r - 0.5) * 0.2);
albedo *= 0.8;                                                 // real soils are darker than the swatch table

// ---- placed loose soil: the same stuff as the grains and clods that lie on it (M_Clod), at their scale.
// What grains have just turned into is only millimetres thick, so this starts almost at once.
float placed = smoothstep(0.003, 0.035, loose) * (rockW > 0.8 ? 0.0 : 1.0);
[branch] if (placed > 0.001)
{
    float2 uv = top > 0.5 ? p.xy : wp2, ux = top > 0.5 ? gx : wx, uy = top > 0.5 ? gy : wy;
    float3 c = 0; float rs = 0;
    uv += (nC.rg - 0.5) * 0.22 + (nD.gr - 0.5) * 0.06;            // warped: short repeats must not line up into a grid
    for (int k = 0; k < 2; ++k)
    {
        [branch] if (iw[k] > 0.001)
        {
            int d = id[k];
            bool river = d == 3 && coarse;
            float tile = river ? TL(d) : min(0.45, kTile[d]);     // the patch grains show
            float3 tex = S.Arr(TBC, uv / tile, SL(d), ux / tile, uy / tile).rgb;
            float3 mean = S.Mean(TBC, SL(d)).rgb;
            float lum = max(S.Luma(tex) / max(S.Luma(mean), 0.01), 0.02);
            float3 cd = KC(d) * pow(lum, river ? 1.1 : kContrast[d] * 0.85) * lerp(float3(1, 1, 1), tex / max(mean, 0.01) / lum, river ? 0.9 : kHue[d]);
            c += cd * iw[k] / iws;
            rs += iw[k] / iws * (d == 3 ? 1.0 : 0.0);
            rough = k == 0 ? (d == 4 ? kRough[d] : max(kRough[d], d == 3 ? 0.75 : 0.93)) : rough;
        }
    }
    // crumbs of a few centimetres: each its own tone, dark pits between them
    float4 g1 = S.Noise(TNoise, S.Rot(uv) / 0.47 + 0.13, S.Rot(ux) / 0.47, S.Rot(uy) / 0.47);
    float4 g2 = S.Noise(TNoise, uv / 0.23 + 0.57, ux / 0.23, uy / 0.23);
    float fineS = saturate((id[0] == 1 ? iw[0] : 0) + (id[1] == 1 ? iw[1] : 0)) / iws;      // sand has no crumbs
    float pit = smoothstep(0.45, 0.8, g1.b) * (1 - fineS);
    float3 even = c;
    c *= (1 - 0.35 * pit) * lerp(0.78, 1.18, smoothstep(0.32, 0.68, g1.r));
    c *= 1 - 0.3 * smoothstep(0.52, 0.62, g2.g);
    c = lerp(c, c * 1.15, smoothstep(0.76, 0.85, g2.a));
    [branch] if (fineS > 0.01)
    {
        float run; SAND_RUN(run, p.xy, N0, gx, gy)
        even = lerp(even, kColor[1], 0.55) * (1 + 0.13 * run) * lerp(0.95, 1.05, g2.r);
        c = lerp(c, even * 0.92, fineS);
    }
    float soilW = smoothstep(0.02, 0.9, moisture);
    // stones are paler and only darken a little when wet, earth takes the dug tone
    c = lerp(c, PALE * 1.15 * clamp(S.Luma(c) / max(S.Luma(kColor[id[0]]), 0.01), 0.4, 1.5), 0.85 * paleW);
    float3 earth = c * 1.12 * DUG_TONE(moisture);
    float3 stone = c * float3(1.05, 1.0, 0.9) * (1 - 0.45 * soilW);
    c = lerp(earth * lerp(0.78, 0.9, fineS), stone * 0.8, rs) * 0.8 * 0.85;       // M_Clod's scale; lower, as grains shade each other
    albedo = lerp(albedo, c, placed);
    float wr = smoothstep(0.35, 0.95, moisture);
    rough = lerp(rough, max(WetRough, 0.45), wr * 0.75);        // kneaded clay has a satin skin, no glints
    slope.xy = lerp(slope.xy, slope.xy * 0.4 * (1 - fineS) + ((g1.rg - 0.5) * 1.1 + (g2.rg - 0.5) * 0.8) * midW * lerp(1.0, 0.12, fineS), placed * top);
    ao = lerp(ao, 1 - 0.4 * pit, placed);
    metal *= 1 - placed;
    height = lerp(height, 1.0 - pit, placed);
}

// ---- soil that the water has just left: dark, with a skin of water in its hollows; the border is frayed
float sheen = smoothstep(0.42, 0.92, wetS + (nC.r - 0.5) * 0.45 + (nD.g - 0.5) * 0.25) * (1 - 0.75 * gm);
float drains = saturate(UV0.x * 0.55 + UV1.x * 0.7);                                      // sand and gravel lose their film at once
float pool = sheen * (1 - drains) * smoothstep(0.90, 0.985, N0.z) * smoothstep(0.56, 0.40, nC.g * 0.6 + height * 0.4);
albedo *= 1 - sheen * lerp(0.30, 0.18, drains);
rough = lerp(rough, lerp(0.24, 0.5, drains), sheen * 0.9);
rough = lerp(rough, 0.05, pool);
slope *= (1 - 0.35 * sheen) * (1 - 0.92 * pool);

// Wet or shaded earth is dark, never a black hole: the walls of a breach keep their relief.
float lumE = S.Luma(albedo);
float deepK = max(1 - top, wetS * 0.7) * (id[0] == 6 ? 0.0 : 1.0);
albedo *= lerp(1.0, max(1.0, pow(lerp(0.055, 0.12, (1 - top) * wetS) / max(lumE, 0.003), 0.75)), deepK);
ao = lerp(ao, max(ao, 0.8), deepK);

ONrm = normalize(N0 + (slope - N0 * dot(slope, N0)));
ORough = clamp(rough, 0.03, 1);
OAO = clamp(ao, 0.45, 1);
OMetal = saturate(metal);
OSpec = lerp(lerp(lerp(0.25, 0.45, wetR), 0.25, film), 0.15, placed);
OSpec = lerp(OSpec, 0.5, sheen * (1 - 0.6 * drains));
// Far away the bumps are gone but still scatter the light: without this, damp slopes towards the sun turn white.
float faint = smoothstep(900, 2600, dist) * (1 - film);
ORough = lerp(ORough, max(ORough, 0.8), faint);
OSpec *= 1 - 0.55 * faint;
#undef NZ
#undef NW
return saturate(albedo);
"""


def terrain_material(arrays, noise):
    mat = material("M_Terrain", world_normal=True, folder=DEST)
    mat.set_editor_property("used_with_instanced_static_meshes", False)
    g = Graph(mat)
    tangent = g.node("Transform",
                     transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_TANGENT,
                     transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    g.link(g.const3(1, 0, 0), tangent, "")
    uvs = [g.node("TextureCoordinate", coordinate_index=i) for i in range(4)]
    inputs = [
        ("WP", g.node("WorldPosition")), ("VN", g.vnormal()), ("Tan", tangent), ("CamV", g.simple("CameraVectorWS")),
        ("Depth", g.simple("PixelDepth")), ("VCol", (g.vc("R")[0], "")), ("VAlpha", g.vc("A")),
        ("UV0", uvs[0]), ("UV1", uvs[1]), ("UV2", uvs[2]), ("UV3", uvs[3]),
        ("TBC", array_node(g, arrays, "BC")), ("TN", array_node(g, arrays, "N")), ("TORH", array_node(g, arrays, "ORH")),
        ("TNoise", g.once("noise", lambda: g.node("TextureObject", texture=noise,
                                                  sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS))),
        ("DetailScale", g.scalar("DetailScale", 1.0, 0.25, 4.0)), ("NormalStrength", g.scalar("NormalStrength", 1.0, 0.0, 2.0)),
        ("HeightStrength", g.scalar("HeightStrength", 1.0, 0.0, 2.0)), ("AOStrength", g.scalar("AOStrength", 1.0, 0.0, 2.0)),
        ("CloseDist", g.scalar("CloseDistance", 300.0, 50.0, 1000.0)), ("MidDist", g.scalar("MiddleDistance", 2000.0, 500.0, 6000.0)),
        ("WetDarkening", g.scalar("WetDarkening", 0.55, 0.0, 0.8)),
        ("WetRough", g.scalar("WetRoughness", 0.18, 0.05, 0.5)),
        ("MarkStrength", g.scalar("MarkStrength", 1.0, 0.0, 2.0)),
        ("GrassCol", g.vector("GrassColor", PAL["GRASS_GROUND"])), ("DryCol", g.vector("DryGrassColor", PAL["GRASS_GROUND_DRY"]))]
    n = g.custom("M_Terrain", TERRAIN, inputs + soil_colors(g), 3,
                 [("ONrm", 3), ("ORough", 1), ("OAO", 1), ("OMetal", 1), ("OSpec", 1)])
    out(n, "", MP.MP_BASE_COLOR)
    out(n, "ONrm", MP.MP_NORMAL)
    out(n, "ORough", MP.MP_ROUGHNESS)
    out(n, "OAO", MP.MP_AMBIENT_OCCLUSION)
    out(n, "OMetal", MP.MP_METALLIC)
    out(n, "OSpec", MP.MP_SPECULAR)
    finish(mat)


# ------------------------------------------------------------------ M_Clod
# How far a piece is wet cohesive soil: topsoil a little, clay fully. Core (UV0.x of the pieces) is the radius of the
# lump in the mesh, 0 for crumbs and patches.
STICKY = """
#define STICKY(soil, m) (smoothstep(0.35, 0.6, m) * (abs((soil) - 2) < 0.5 ? 1.0 : ((soil) < 0.5 ? 0.45 : 0.0)))
#define LUMP(r) float3(0.84, 0.95 + 0.4 * frac((r) * 7.3), 1.2 + 0.6 * frac((r) * 13.7))   // 1 / half axes: squashed, no two alike
"""

CLOD = TERRAIN_LIB + TABLE + STICKY + r"""
int d = (int)(Soil + 0.5);
float radius = max(Radius, 0.001);
float3 p = LP * 0.01 * radius + Rnd * float3(7.3, 3.1, 5.7);
float3 dpx = ddx(p), dpy = ddy(p);
float3 n = normalize(VNL);
float sticky = STICKY(Soil, Moisture);
bool sand = d == 1;
float hard = (d == 0 || d == 2) ? PARCHED(Moisture) : 0;            // baked earth breaks into angular pieces
if (hard > 0.01)
{
    float3 fn = normalize(cross(ddy(LP), ddx(LP)));
    n = normalize(lerp(n, dot(fn, n) < 0 ? -fn : fn, 0.75 * hard));
}
if (sand) n = normalize(lerp(n, float3(0, 0, 1), 0.92));             // patches of sand join into one smooth slope
if (Core.x > 0.01) n = normalize(lerp(n, normalize(LP * LUMP(Rnd) * LUMP(Rnd)), 0.4 * sticky));   // the shape is rounded in clod_shape
float3 pw = pow(abs(n), 6);
pw /= pw.x + pw.y + pw.z;
float2 side = float2(pw.z, pw.x > pw.y ? pw.x : pw.y);
float3 pww = float3(side / (side.x + side.y), pw.x > pw.y ? 1.0 : 2.0);
float sl = kSlice[d];
// a piece shows a patch of the scan no smaller than a few centimetres, otherwise it turns into a flat colour
float tile = clamp(radius * 5.0, 0.14, kTile[d]);
float3 tex = S.Sample(TBC, p, dpx, dpy, pww, 0, sl, tile).rgb;
float3 mean = S.Mean(TBC, sl).rgb;
float lum = max(S.Luma(tex) / max(S.Luma(mean), 0.01), 0.02);
float3 c = kColor[d] * pow(lum, kContrast[d] * 0.85) * lerp(float3(1, 1, 1), tex / max(mean, 0.01) / lum, kHue[d]);
float3 orh = S.Sample(TORH, p, dpx, dpy, pww, 0, sl, tile).rgb;
float3 slope = S.Slope(TN, p, dpx, dpy, pww, 0, sl, tile);
float4 nz = S.Noise(TNoise, p.xy * 1.9 + p.z * 1.3, dpx.xy * 1.9, dpy.xy * 1.9);
float r = kRough[d] + (orh.g - S.Mean(TORH, sl).g) * 0.4;
float ao = lerp(1.0, orh.r, 0.8), metal = 0;
if (hard > 0.01) c = lerp(c, PALE * pow(lum, 0.45), 0.9 * hard);
c *= 1 + (Rnd - 0.5) * 2 * ColorVar * (sand ? 0.12 : 1.0);
float rock = (d >= 5 || d == 3) ? 1.0 : 0.0;
// crumbly, broken skin: lumps and pits at the scale of the piece itself
float3 q = LP * 0.01 + Rnd * 5.0;
float4 l1 = S.Noise(TNoise, q.xy * 0.55 + q.z * 0.31, ddx(q.xy) * 0.55, ddy(q.xy) * 0.55);
float4 l2 = S.Noise(TNoise, q.zy * 0.9 + q.x * 0.47 + 0.3, ddx(q.zy) * 0.9, ddy(q.zy) * 0.9);
float rough_ = (d == 4) ? 0.35 : (sand ? 0.05 : (rock > 0 ? 0.7 : lerp(1.0, 0.35, hard)));
slope = slope * 1.4 + (float3(l1.r, l2.g, l1.g) - 0.5) * 2.6 * rough_ + (float3(l2.r, l1.a, l2.a) - 0.5) * 1.2 * rough_;
float pit = smoothstep(0.45, 0.8, l2.b) * rough_;
c *= (1 - 0.4 * pit) * lerp(1.0, lerp(0.65, 1.3, smoothstep(0.32, 0.68, l1.r)), sand ? 0.08 : lerp(1.0, 0.5, hard));
float4 sp = S.Noise(TNoise, q.xz * 2.3 + q.y * 1.9, ddx(q.xz) * 2.3, ddy(q.xz) * 2.3);
c = lerp(c, c * 1.3, smoothstep(0.76, 0.85, sp.a) * rough_);
c *= 1 + 0.2 * smoothstep(0.56, 0.78, l1.r) * rough_;
c *= sand ? 1.0 : lerp(0.65, 1.08, smoothstep(-70, 70, dot(LP, UpL)));
[branch] if (sand)
{
    float2 q2 = WP.xy * 0.01;
    float run; SAND_RUN(run, q2, WN, ddx(q2), ddy(q2))
    c = lerp(c, kColor[1], 0.88) * 0.90 * (1 + 0.13 * run) * lerp(0.94, 1.06, S.Noise(TNoise, q2 / 0.23 + 0.57, ddx(q2) / 0.23, ddy(q2) / 0.23).r);
}
ao *= 1 - 0.55 * pit;
if (rock == 0 && d != 4) r = max(r, 0.93);
if (rock > 0)
{
    c *= lerp(float3(1.1, 1.0, 0.9), float3(0.9, 0.98, 1.08), frac(Rnd * 7.77));
}
// freshly broken faces
float broken = smoothstep(0.52, 0.62, nz.r + (frac(Rnd * 3.3) - 0.5) * 0.3);
c *= 1 - BreakC * broken * (sand ? 0.0 : lerp(1.0, 0.35, hard));
float moist = saturate(Moisture + broken * BreakC * (sand || hard > 0.5 ? 0.0 : 0.4));
if (d == 2)
{
    float wetClay = smoothstep(0.45, 0.6, Moisture);
    slope *= 1 - 0.8 * wetClay;
    c = lerp(c, kColor[d] * (1 + (Rnd - 0.5) * 0.3) * lerp(1.0, lum, 0.3), wetClay * 0.7);
    r = lerp(r, 0.38, wetClay);
}
if (d == 6) { r = lerp(0.6, 0.15, smoothstep(0.5, 0.65, nz.g)); }
if (d == 7) { float g = smoothstep(0.55, 0.65, nz.g); c = lerp(c, float3(0.2, 0.19, 0.19) * lum, g); metal = 0.6 * g; r = lerp(r, 0.4, g); }
if (d == 8) { float g = smoothstep(0.42, 0.62, nz.g); c = lerp(float3(0.23, 0.22, 0.2) * lum, float3(0.06, 0.34, 0.26) * lum, g); }
if (d == 9)
{
    float v = smoothstep(0.06, 0.02, abs(nz.g - 0.5));
    c = lerp(float3(0.16, 0.14, 0.12) * lum, kColor[d] * 1.3 * lum, saturate(v + step(0.6, Rnd)));
    float f = step(0.83, S.Noise(TNoise, p.yz * 2.6, dpx.yz * 2.6, dpy.yz * 2.6).a) * v;
    c = lerp(c, float3(1.0, 0.72, 0.28), f); metal = f; r = lerp(r, 0.28, f);
}
float soilM = smoothstep(0.02, 0.9, moist);
c *= rock > 0 ? 1 - 0.4 * soilM : 1.12 * DUG_TONE(moist);   // 1.12: pieces shade themselves
// road and field stones: paler than the earth, so they read as raised
if (d == 3)
{
    float kind = frac(Rnd * 5.13);
    c *= 1.7 * (kind < 0.45 ? float3(0.92, 1.0, 1.12) : kind < 0.7 ? float3(1.45, 1.42, 1.38) : kind < 0.85 ? float3(1.15, 0.92, 0.82) : float3(0.62, 0.66, 0.74));
}
float wetR = smoothstep(0.35, 0.95, moist);
r = lerp(r, max(WetRough, 0.05), wetR * (d == 4 ? 1.0 : 0.75));
if (d == 4) r = lerp(r, 0.1, smoothstep(0.55, 0.85, Moisture));
else if (rock == 0)
{
    // wet clods are torn and smeared: dents, streaks and a kneaded skin, a satin sheen without glints
    float4 sm = S.Noise(TNoise, float2(q.x * 0.22 + q.y * 0.1, q.z * 0.6), float2(ddx(q.x) * 0.22, ddx(q.z) * 0.6), float2(ddy(q.x) * 0.22, ddy(q.z) * 0.6));
    slope = lerp(slope, slope * 0.75 + ((float3(sm.r, sm.g, l1.g) - 0.5) * 1.6 + (float3(l2.g, sp.r, l2.r) - 0.5) * 1.3 + (float3(sp.g, nz.r, sp.b) - 0.5) * 0.7) * (d == 2 ? 1.0 : 0.15), sticky);
    r = lerp(r, 0.58 + 0.3 * (sm.b - 0.5) + 0.2 * (l2.b - 0.5), sticky);
}
ao *= sand ? 1.0 : lerp(0.35, 1.0, smoothstep(-95, 15, dot(LP, UpL)));
if (sand) slope *= 0.15;
slope *= 1 - 0.55 * hard;                                           // the faces carry the shape
float3 nn = n + slope.x * float3(1, 0, 0) + slope.y * float3(0, 1, 0) + slope.z * float3(0, 0, 1);
ONrm = normalize(n + (slope - n * dot(slope, n)) * 0.9);
ORough = clamp(r, 0.03, 1);
OAO = saturate(ao);
OMetal = metal;
OSpec = 0.15 + (d < 3 ? 0.17 * sticky : 0.0);
return saturate(c * 0.8 * (d < 5 ? 0.85 : 1.0));
"""


# Broken lumps instead of balls: each piece is pushed in and out along its normals (mesh radius is 100).
CLOD_WPO = "#define PARCHED(m) (1 - smoothstep(0.09, 0.17, m))\n" + STICKY + r"""
float3 a = LP * 0.034 + Rnd * float3(17.0, 29.0, 41.0);
float3 b = LP * 0.083 + Rnd * float3(53.0, 11.0, 7.0);
float n = sin(a.x + 1.7 * sin(a.y)) * sin(a.z + 1.3 * sin(a.x)) + 0.55 * sin(b.y + sin(b.z)) * sin(b.x + sin(b.y));
float amp = (Soil > 4.5 || abs(Soil - 3) < 0.5) ? 0.22 : (abs(Soil - 4) < 0.5 ? 0.12 : 0.42);
if (abs(Soil - 1) < 0.5) amp = 0.02;                                 // sand lies smooth
if (Soil < 2.5 && abs(Soil - 1) > 0.5) amp *= lerp(1.0, 0.18, PARCHED(Moisture));   // baked lumps keep the flat faces of the mesh
float sticky = STICKY(Soil, Moisture);
float3 dir = normalize(LP);
float dent = 0.24 * sin(a.x) * sin(a.y + 0.7 * a.z) + 0.13 * sin(b.x * 0.7) * sin(b.z * 0.7 + b.y * 0.4);
// torn off on two sides: hollow, with an edge
float3 t1 = normalize(sin(Rnd * float3(41.0, 73.0, 97.0) + float3(0.3, 1.9, 4.1))), t2 = normalize(sin(Rnd * float3(67.0, 31.0, 53.0) + float3(2.2, 0.4, 3.3)));
dent -= 0.38 * smoothstep(0.45, 0.8, dot(dir, t1)) + 0.28 * smoothstep(0.5, 0.75, dot(dir, t2));
float ball = Core.x * 100.0 * (1.06 + dent) / length(dir * LUMP(Rnd)) - length(LP);   // towards a dented, flattened lump
float offset = lerp(n * amp * 100.0, Core.x > 0.01 ? 0.65 * ball + n * amp * 22.0 : n * amp * 55.0, sticky);
return normalize(N) * offset * Radius;
"""


def clod_material(arrays, noise):
    mat = material("M_Clod", folder=DEST)
    mat.set_editor_property("tangent_space_normal", False)
    g = Graph(mat)

    def custom_data(i, default):
        return g.node("PerInstanceCustomData", data_index=i, const_default_value=default)

    def to_instance(src):
        t = g.node("Transform",
                   transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD,
                   transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_INSTANCE)
        g.link(src, t, "")
        return t

    up_local = to_instance(g.const3(0, 0, 1))
    inputs = [
        ("LP", g.lp()), ("VNL", to_instance(g.vnormal())), ("UpL", up_local), ("WP", g.node("WorldPosition")), ("WN", g.vnormal()),
        ("Soil", custom_data(0, 0.0)), ("Moisture", custom_data(1, 0.2)), ("Rnd", custom_data(2, 0.5)),
        ("Radius", custom_data(3, 0.08)), ("Core", g.node("TextureCoordinate", coordinate_index=0)),
        ("TBC", array_node(g, arrays, "BC")), ("TN", array_node(g, arrays, "N")), ("TORH", array_node(g, arrays, "ORH")),
        ("TNoise", g.node("TextureObject", texture=noise, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)),
        ("ColorVar", g.scalar("ColorVariation", 0.25)), ("BreakC", g.scalar("BreakContrast", 0.3)),
        ("WetRough", g.scalar("WetRoughness", 0.18, 0.05, 0.5))]
    n = g.custom("M_Clod", CLOD, inputs + soil_colors(g), 3, [("ONrm", 3), ("ORough", 1), ("OAO", 1), ("OMetal", 1), ("OSpec", 1)])
    to_world = g.node("Transform",
                      transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_INSTANCE,
                      transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    g.link((n, "ONrm"), to_world, "")
    radial = g.node("Transform",
                    transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_INSTANCE,
                    transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    g.link(g.lp(), radial, "")
    wpo = g.custom("clod_shape", CLOD_WPO, [("LP", g.lp()), ("N", radial), ("Soil", custom_data(0, 0.0)),
                                           ("Rnd", custom_data(2, 0.5)), ("Radius", custom_data(3, 0.08)),
                                           ("Moisture", custom_data(1, 0.2)), ("Core", g.node("TextureCoordinate", coordinate_index=0))])
    out(wpo, "", MP.MP_WORLD_POSITION_OFFSET)
    out(n, "", MP.MP_BASE_COLOR)
    out(to_world, "", MP.MP_NORMAL)
    out(n, "ORough", MP.MP_ROUGHNESS)
    out(n, "OAO", MP.MP_AMBIENT_OCCLUSION)
    out(n, "OMetal", MP.MP_METALLIC)
    out(n, "OSpec", MP.MP_SPECULAR)
    finish(mat)


# ------------------------------------------------------------------ M_Water
WAVE = r"""
struct FWaves
{
    float2 Turn(float2 q, float c, float s) { return float2(q.x * c - q.y * s, q.x * s + q.y * c); }
    float Amp(float speed, float depth) { return 11.0 * smoothstep(0.45, 2.6, speed) * saturate(depth / 0.22); }   // cm
    // Noise smeared across the stream, -1..1: the crests lie across it. Fixed to the place; it only breathes.
    float H(Texture2D T, float2 q, float2 way, float t)
    {
        float2 across = float2(-way.y, way.x);
        q += way * 7.0 * sin(t * 2.3 + dot(q, float2(0.013, 0.017)));
        float s = 0;
        [loop] for (int j = -2; j <= 2; ++j) s += T.SampleLevel(Material.Wrap_WorldGroupSettings, (q + across * j * 34.0) / 510.0, 2).r;
        return clamp((s / 5 - 0.5) * 4.5, -1, 1);
    }
};
FWaves W;
"""
WATER_WPO = WAVE + r"""
float2 vel = UV0;
float speed = length(vel);
float3 up = 0;
[branch] if (speed > 0.45) up.z = W.Amp(speed, UV1.x) * VAlpha * W.H(TNoise, WP.xy, vel / speed, Time);
return up;
"""
WATER = "#define PAL_MUD float3(%f, %f, %f)\n" % runpy.run_path(os.path.join(HERE, "palette.py"))["BOG"] + lib["LIB"] + WAVE + r"""
float2 vel = UV0;                                   // m/s
float depth = UV1.x, speed = UV1.y;
float silt = VCol.r, white = VCol.g, turb = VCol.b;  // soil in the water, white water, bog
float3 tint = float3(UV2.x, UV2.y, UV3.x);           // colour of that soil
float2 p = WP.xy;                                   // cm
// Water between here and the ground behind, along the view and straight down, m. Per pixel: the shore follows every clod.
float path = max(SceneZ / max(PixelZ, 1) - 1, 0) * distance(WP, Cam) * 0.01;
float under = path * abs(CamV.z);

// Two copies of the pattern drift with the flow and take turns, each place at its own time: nothing pulses, and where
// the water stands the pattern stands.
float4 m0 = L.S(TNoise, float2(p.x * 0.8 - p.y * 0.6, p.x * 0.6 + p.y * 0.8) / 1130.0);
float T = 1.05, turn = Time / T + m0.g * 2.3;
float2 way = vel / max(speed, 0.05);
float run = saturate(speed * 0.5), rapid = smoothstep(0.5, 3.0, speed);
float2 slope = 0;
float streak = 0, lace = 0;
for (int k = 0; k < 2; ++k)
{
    float c = turn + 0.5 * k, ph = frac(c), bk = 1 - abs(ph * 2 - 1);
    float2 q = p - vel * 100.0 * (ph - 0.5) * T + k * 377.0, fresh = floor(c) * float2(173.0, 91.0);
    slope += (L.S(TNoise, W.Turn(q, 0.93, 0.37) / (RippleScale * 4.3)).rg - 0.5) * bk + (L.S(TNoise, W.Turn(q, -0.42, 0.91) / (RippleScale * 1.7)).gr - 0.5) * 0.8 * bk
        + (L.S(TNoise, W.Turn(q, 0.11, 0.99) / (RippleScale * 0.7)).rg - 0.5) * 0.7 * bk * run;
    [branch] if (speed > 0.12)
        for (int j = -2; j <= 2; ++j)                // drawn out along the flow
        {
            float2 s = q + way * j * 17.0 * run;
            streak += L.S(TNoise, (s + fresh) / 163.0).r * bk / 5;
            lace += L.S(TNoise, (s * 1.0 + way * j * 3.0 + fresh) / 71.0 + 0.31).g * bk / 5;
        }
}
slope *= 0.25 + 4.5 * saturate(speed) + 4.5 * rapid;
// A breath of wind on open water: three wave lengths, each turned its own way, in gusts. No two of them ever line up.
float4 gust = L.S(TNoise, W.Turn(p, 0.77, 0.64) / 4700.0 + Time * 0.0017);
[branch] if (rapid < 0.99)
{
    float2 a = W.Turn(p, 0.92, 0.39) / 770.0, b = W.Turn(p, 0.31, -0.95) / 293.0, d = W.Turn(p, -0.68, 0.73) / 113.0;
    float2 w = L.S(TNoise, a + Time * float2(0.010, 0.006)).rg + L.S(TNoise, a * 1.07 - Time * float2(0.007, 0.011) + 0.5).gr - 1.0;
    w += (L.S(TNoise, b + Time * float2(0.021, -0.013) + m0.rg * 0.6).rg - 0.5) * 1.1 + (L.S(TNoise, d - Time * float2(0.03, 0.021) + gust.rg).gr - 0.5) * 0.8;
    slope += w * lerp(0.15, 1.0, smoothstep(0.35, 0.65, gust.r * 0.7 + m0.b * 0.3)) * 0.55 * (1 - rapid);
}
slope *= RippleStrength * lerp(1.0, 0.85, saturate(silt * 2.0));   // opaque water shades like clay: gentler waves
// Standing waves: crests across the stream that stay where they are. The mesh is moved by the same waves.
[branch] if (speed > 0.45)
{
    float amp = W.Amp(speed, depth), h0 = W.H(TNoise, p, way, Time);
    slope += way * clamp((W.H(TNoise, p + way * 14.0, way, Time) - h0) * amp / 14.0, -0.6, 0.6);
}
// rain rings
[branch] if (Rain > 0.001)
{
    float2 cell = floor(p / 40.0), f = frac(p / 40.0) - 0.5;
    float4 h = L.Hash(cell);
    float t = frac(Time * 1.3 + h.x);
    float r = length(f - (h.yz - 0.5) * 0.5);
    float ring = sin((r - t * 0.5) * 60) * saturate(1 - abs(r - t * 0.5) * 14) * (1 - t) * step(h.w, Rain);
    slope += normalize(f + 0.001) * ring * 0.6;
}
// White water: the flow draws it out into streaks, a web of bubbles hangs between the lumps, brown water shows through.
float fringe = (1 - smoothstep(0.02, 0.14, under)) * saturate(speed * 0.8);
float amount = saturate(white * 0.95 + fringe * 0.35 * saturate(white * 6));
float body_ = saturate((streak - 0.5) * 3.2 + 0.5), fine = saturate((lace - 0.5) * 3.0 + 0.5);
float web = saturate(1 - abs(fine - 0.5) * 4.0);
float level_ = body_ * 0.46 + fine * 0.34 + web * 0.20 + (m0.r - 0.5) * 0.2;
float edge_ = lerp(0.80, 0.42, amount);
float foam = saturate(amount * 5) * smoothstep(edge_, edge_ + 0.30, level_);
float churn = smoothstep(0.3, 1.0, amount) * smoothstep(edge_ - 0.35, edge_ + 0.1, level_);          // air under the surface: pale water around the white
// Lumps of foam stand up from the water and shade each other.
float2 ddx_ = ddx(p), ddy_ = ddy(p);
float det = ddx_.x * ddy_.y - ddx_.y * ddy_.x, lump = foam * level_ * 6.0, hx = ddx(lump), hy = ddy(lump);
float2 rise = float2(hx * ddy_.y - hy * ddx_.y, hy * ddx_.x - hx * ddy_.x) / (abs(det) > 0.0001 ? det : 0.0001);
slope += clamp(rise, -0.9, 0.9) * (1 - smoothstep(2.0, 7.0, max(length(ddx_), length(ddy_))));

float shore = smoothstep(0.0, 1.0, saturate((under + (m0.b - 0.5) * 0.012) / 0.045)) * smoothstep(0.0, 0.3, VAlpha);
float muddy = saturate(silt * 1.7 * lerp(0.7, 1.3, m0.r) + turb * 0.25);
float opacity = 1 - exp(-path * (1.0 / max(Clarity, 0.01) + 60.0 * silt * silt + 6.0 * turb));
opacity = max(max(opacity, 0.12), max(foam * 0.94, churn * 0.45)) * shore;
ORough = lerp(lerp(0.12, 0.32, saturate(rapid * 0.4 + muddy)), 0.7, foam);
// A wave turned away from the eye mirrors the sky low down, not the inside of the ground: that gave flat dark patches.
float3 nrm = normalize(float3(-slope, 1)), mir = 2 * dot(nrm, CamV) * nrm - CamV;
// Turbid water shows no picture of the bank either, only the light of the sky.
float low_ = lerp(0.10, 0.42, muddy);
mir.z = mir.z > low_ + 0.2 ? mir.z : low_ + 0.2 * exp(min((mir.z - low_ - 0.2) / 0.2, 0.0));
ONrm = normalize(normalize(mir) + CamV);
OOpac = saturate(opacity);
// Still water: the colour of the bed in the shallows, green-brown and darker with depth, in broad uneven fields.
float3 lake = lerp(tint * 0.8, ClearCol, saturate(1 - exp(-depth * 1.3))) * lerp(0.75, 1.25, gust.g * 0.6 + m0.r * 0.4);
float3 col = lerp(lake, tint * lerp(0.92, 1.10, m0.r), muddy);
col *= lerp(1.0, lerp(0.90, 1.13, body_), saturate(speed * 1.2) * saturate(silt * 3));   // threads of more and less soil show the way of the water
col = lerp(col, col * 1.7 + 0.02, churn);
float3 cream = lerp(float3(0.66, 0.66, 0.63), tint * 6.5, 0.45 * muddy);
col = lerp(col, cream * lerp(0.42, 1.10, saturate((level_ - edge_) * 2.4)), foam);
OSpec = lerp(lerp(0.26, 0.16, muddy), 0.2, foam);
float bog = smoothstep(0.45, 0.8, turb) * (1 - smoothstep(0.5, 1.2, depth)) * (1 - smoothstep(0.08, 0.35, speed)) * (1 - smoothstep(0.15, 0.4, silt));
[branch] if (bog > 0.01)
{
    float4 m1 = L.S(TNoise, p / 700.0), m2 = L.S(TNoise, p / 170.0 + 0.37), m3 = L.S(TNoise, p / 60.0 + 0.11);
    float lvl = m1.r * 0.65 + m2.g * 0.35;
    float puddle = smoothstep(0.52, 0.38, lvl), crust = smoothstep(0.48, 0.68, lvl);   // wide, soft edges
    float crack = smoothstep(0.55, 0.85, m3.b) * crust;
    float3 mc = PAL_MUD * lerp(0.9, 1.15, crust) * lerp(0.75, 1.25, m2.r) * lerp(0.85, 1.15, m3.g) * (1 - 0.35 * crack);
    mc = lerp(mc, PAL_MUD * 0.75, puddle);
    float2 q = p / 170.0 + 0.37;
    float2 g2 = float2(L.S(TNoise, q + float2(0.01, 0)).r - m2.r, L.S(TNoise, q + float2(0, 0.01)).r - m2.r);
    float2 lumps = -g2 * 4.0;
    ONrm = normalize(float3(lerp(lumps, -slope * 0.6, puddle), 1));
    ORough = lerp(ORough, lerp(lerp(0.3, 0.88, crust), 0.04, puddle), bog);             // a rough crust stays dark against the sky
    col = lerp(col, mc, bog);
    OOpac = lerp(OOpac, VAlpha * smoothstep(0.0, 0.07, depth + (m3.r - 0.5) * 0.03), bog);
    OSpec = lerp(OSpec, 0.03, crust * bog);                                            // no glare off the crust at grazing angles
}
return col;
"""


def water_material(noise):
    mat = material("M_Water", folder=DEST)
    mat.set_editor_property("used_with_instanced_static_meshes", False)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    g = Graph(mat)
    n = g.custom("M_Water", WATER, [
        ("UV0", g.node("TextureCoordinate", coordinate_index=0)), ("UV1", g.node("TextureCoordinate", coordinate_index=1)),
        ("UV2", g.node("TextureCoordinate", coordinate_index=2)), ("UV3", g.node("TextureCoordinate", coordinate_index=3)),
        ("SceneZ", g.node("SceneDepth")), ("PixelZ", g.simple("PixelDepth")), ("Cam", g.simple("CameraPositionWS")), ("CamV", g.simple("CameraVectorWS")),
        ("WP", g.node("WorldPosition")), ("Time", g.simple("Time")), ("VCol", (g.vc("R")[0], "")), ("VAlpha", g.vc("A")),
        ("TNoise", g.node("TextureObject", texture=noise, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)),
        ("ClearCol", g.vector("ClearColor", (0.030, 0.042, 0.018))), 
        ("Clarity", g.scalar("Clarity", 1.2, 0.2, 5.0)), ("RippleScale", g.scalar("RippleScale", 60.0, 10.0, 300.0)),
        ("RippleStrength", g.scalar("RippleStrength", 0.25)),
        ("Rain", g.scalar("RainAmount", 0.0))], 3, [("ONrm", 3), ("ORough", 1), ("OOpac", 1), ("OSpec", 1)])
    out(n, "", MP.MP_BASE_COLOR)
    out(n, "ONrm", MP.MP_NORMAL)
    out(n, "ORough", MP.MP_ROUGHNESS)
    out(n, "OOpac", MP.MP_OPACITY)
    out(n, "OSpec", MP.MP_SPECULAR)
    out(g.custom("water_waves", WATER_WPO, [
        ("UV0", g.node("TextureCoordinate", coordinate_index=0)), ("UV1", g.node("TextureCoordinate", coordinate_index=1)),
        ("WP", g.node("WorldPosition")), ("Time", g.simple("Time")), ("VAlpha", g.vc("A")),
        ("TNoise", g.node("TextureObject", texture=noise, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS))]), "", MP.MP_WORLD_POSITION_OFFSET)
    finish(mat)


# ------------------------------------------------------------------ M_Grass
GRASS = lib["LIB"] + r"""
float y = saturate(UVs.y), x = abs(UVs.x - 0.5) * 2;
float patch = L.S(TNoise, WP.xy / 1400.0).r;
float dry = smoothstep(0.55, 0.75, L.S(TNoise, WP.xy / 4200.0).g);
float3 tip = lerp(TipCol, DryTip, max(max(dry, step(0.9, PIR)), 1 - smoothstep(0.09, 0.22, Moist)));
float3 c = lerp(BaseCol, tip, smoothstep(0.02, 1.0, y));
// each tuft its own hue: some yellower, some bluer and deeper
float h = frac(PIR * 17.31) - 0.5;
c *= lerp(0.85, 1.15, patch) * float3(1 + h * 0.5, 1 + h * 0.12, 1 - h * 0.4);
c *= lerp(float3(1, 1, 1), float3(0.7, 0.86, 0.72), smoothstep(0.33, 0.7, Moist));   // sedge on wet ground
OSss = c * float3(1.0, 1.15, 0.5);
OAO = lerp(0.45, 1.0, saturate(y * 1.3));
OR = 0.75;
return c;
"""

GRASS_WPO = r"""
float2 q = WP.xy / 500.0 + float2(0.8, 0.6) * Time * Speed * 0.55;
float2 cl = floor(q), f = frac(q);
f = f * f * (3 - 2 * f);
#define TB_H(o) frac(sin(dot(cl + o, float2(12.9898, 78.233))) * 43758.5453)
float gust = lerp(lerp(TB_H(float2(0, 0)), TB_H(float2(1, 0)), f.x), lerp(TB_H(float2(0, 1)), TB_H(float2(1, 1)), f.x), f.y);
#undef TB_H
float y = saturate(UVs.y);
float flutter = sin(Time * Speed * 5.0 + dot(WP.xy, float2(0.07, 0.11))) * 0.25;
float3 wind = float3(0.8, 0.6, -0.15) * (gust * 1.3 - 0.25 + flutter) * Strength * y * y;
// each tuft has its own distance, so the field thins out instead of ending on a circle
float own = frac(sin(dot(Origin.xy, float2(12.9898, 78.233))) * 43758.5453);
float fade = saturate((distance(Origin, Cam) - lerp(FadeStart, FadeEnd - 900, own)) / 900);
return wind * (1 - fade) + Down * fade;
"""


def grass_material(noise):
    mat = material("M_Grass", foliage=True, folder=DEST)
    g = Graph(mat)
    n = g.custom("M_Grass", GRASS, [
        ("UVs", g.uv()), ("PIR", g.simple("PerInstanceRandom")), ("WP", g.node("WorldPosition")),
        ("Moist", g.node("PerInstanceCustomData", data_index=0, const_default_value=0.28)),
        ("TNoise", g.node("TextureObject", texture=noise, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)),
        ("BaseCol", g.vector("BaseColor", PAL["GRASS_ROOT"])), ("TipCol", g.vector("TipColor", PAL["GRASS_TIP"])),
        ("DryTip", g.vector("DryTipColor", PAL["GRASS_DRY"]))],
        3, [("OSss", 3), ("OAO", 1), ("OR", 1)])
    out(n, "", MP.MP_BASE_COLOR)
    out(n, "OSss", MP.MP_SUBSURFACE_COLOR)
    out(n, "OAO", MP.MP_AMBIENT_OCCLUSION)
    out(n, "OR", MP.MP_ROUGHNESS)
    out(g.node("Constant", r=0.2), "", MP.MP_SPECULAR)
    # collapse towards the instance origin: the offset is the world-space vector from vertex to root
    shrink = g.node("Transform",
                    transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_INSTANCE,
                    transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    neg = g.node("Multiply", const_b=-1.0)
    g.link(g.lp(), neg, "A")
    g.link(neg, shrink, "")
    wpo = g.custom("grass_wind", GRASS_WPO, [
        ("UVs", g.uv()), ("WP", g.node("WorldPosition")), ("Time", g.simple("Time")), ("Origin", g.origin()),
        ("Cam", g.simple("CameraPositionWS")), ("Down", shrink),
        ("Strength", g.scalar("WindStrength", 5.0, 0.0, 20.0)), ("Speed", g.scalar("WindSpeed", 1.0, 0.0, 4.0)),
        ("FadeStart", g.scalar("FadeStart", 1800.0, 0.0, 10000.0)), ("FadeEnd", g.scalar("FadeEnd", 4200.0, 0.0, 10000.0))])
    out(wpo, "", MP.MP_WORLD_POSITION_OFFSET)
    finish(mat)


# ------------------------------------------------------------------ M_Dust
DUST = lib["LIB"] + r"""
float2 c = UVs - 0.5;
float age = UV1.x, seed = UV1.y;
float2 o = float2(seed * 0.371, seed * 0.713);
float2 warp = L.S(TNoise, UVs * 0.55 + o + float2(age * 0.11, -age * 0.08)).rg - 0.5;
float big = L.S(TNoise, UVs * 0.8 + o * 1.7 + warp * 0.35 + float2(0, age * 0.15)).r;
float small_ = L.S(TNoise, UVs * 2.1 + o * 2.3 - warp * 0.5 - float2(age * 0.2, 0)).g;
float billow = saturate((big * 0.7 + small_ * 0.45 - 0.35) * 2.2);
float r = length(c + warp * 0.18) * 2.0;
float fall = saturate(1 - r) * saturate((0.5 - max(abs(c.x), abs(c.y))) * 8);
fall = fall * fall * (3 - 2 * fall);
[branch] if (UV2.x > 0.5)                                       // water: UV2.y 1 = mist, 0 = a burst of drops that flies apart
{
    float n = L.S(TNoise, UVs * 1.3 + o * 3.1).r * 0.4 + L.S(TNoise, UVs * 5.1 + o * 1.3).g * 0.6, gate = 0.52 + 0.12 * age;
    float drops = smoothstep(gate, gate + 0.09, n) * smoothstep(0.0, 0.5, fall);
    OOpac = saturate(VAlpha * Density * lerp(drops, fall * lerp(0.35, 1.25, billow), UV2.y));
    return VCol * lerp(1.0, lerp(0.88, 1.1, billow), UV2.y);
}
OOpac = saturate(VAlpha * Density * fall * lerp(0.25, 1.5, billow));
return VCol * lerp(0.8, 1.2, billow) * lerp(0.9, 1.08, 1 - UVs.y);
"""


def dust_material(noise):
    mat = material("M_Dust", folder=DEST)
    mat.set_editor_property("used_with_instanced_static_meshes", False)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_VOLUMETRIC_NON_DIRECTIONAL)
    mat.set_editor_property("two_sided", True)
    g = Graph(mat)
    n = g.custom("M_Dust", DUST, [
        ("UVs", g.uv()), ("UV1", g.node("TextureCoordinate", coordinate_index=1)), ("UV2", g.node("TextureCoordinate", coordinate_index=2)),
        ("VCol", (g.vc("R")[0], "")), ("VAlpha", g.vc("A")),
        ("TNoise", g.node("TextureObject", texture=noise, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)),
        ("Density", g.scalar("Density", 1.0, 0.0, 2.0))], 3, [("OOpac", 1)])
    fade = g.node("DepthFade")
    g.link((n, "OOpac"), fade, "Opacity")
    # spray is small and starts at the water: UV2.x = 1 takes the short distance
    near = g.node("LinearInterpolate")
    g.link(g.scalar("SoftDistance", 80.0, 10.0, 300.0), near, "A")
    g.link(g.scalar("SprayDistance", 14.0, 1.0, 50.0), near, "B")
    mask = g.node("ComponentMask", r=True, g=False, b=False, a=False)
    g.link(g.node("TextureCoordinate", coordinate_index=2), mask, "")
    g.link(mask, near, "Alpha")
    g.link(near, fade, "FadeDistance")
    out(n, "", MP.MP_BASE_COLOR)
    out(fade, "", MP.MP_OPACITY)
    out(g.node("Constant", r=1.0), "", MP.MP_ROUGHNESS)
    finish(mat)


# ------------------------------------------------------------------ M_Print
PRINT = lib["LIB"] + r"""
float x = UVs.x, along = UVs.y;                      // across 0..1, metres along
float kindP = UV1.x, width = max(UV1.y, 0.02), moist = UV3.x;
float ax = x * width;                                // metres across
float px = max(fwidth(along), fwidth(ax)) + 0.001;
float bar = 0, edge = 0;
float2 grad = 0;                                     // (across, along) slope of the pattern
float4 nz = L.S(TNoise, float2(ax, along) * 2.1);
float4 nf = L.S(TNoise, float2(ax, along) * 9.0);
float a2 = along + (nz.r - 0.5) * 0.012;
if (kindP < 0.5)
{
    if (width < 0.2)                                 // bike: square blocks
    {
        float2 c = float2(x * 3.0, a2 / 0.05);
        c.y += step(1, c.x) * step(c.x, 2) * 0.5;
        float2 f = frac(c) - 0.5;
        float2 sz = float2(0.36, 0.30);
        float2 d = (sz - abs(f)) * float2(width / 3.0, 0.05);
        bar = saturate(min(d.x, d.y) / px + 0.5);
        grad = float2(f.x * step(d.x, 0.006), f.y * step(d.y, 0.006)) * 2.0;
    }
    else                                             // chevrons, the two halves offset by half a pitch
    {
        float half_ = step(0.5, x);
        float cen = abs(x - 0.5) * width;
        float s = (a2 + cen * 0.75) / PitchTyre + half_ * 0.5;
        float f = frac(s);
        float d = (0.175 - abs(f - 0.5)) * PitchTyre;
        bar = saturate(d / px + 0.5) * saturate((cen - 0.008) / px + 0.5);
        float wall = saturate(1 - abs(d) / 0.012);
        grad = float2((half_ * 2 - 1) * 0.75, 1) * sign(f - 0.5) * wall;
    }
}
else if (kindP < 1.5)                                // crawler: straight grouser bars across
{
    float f = frac(a2 / PitchTrack);
    float d = (0.06 - abs(f - 0.5)) * PitchTrack;
    bar = saturate(d / px + 0.5);
    float wall = saturate(1 - abs(d) / 0.01);
    grad = float2(0, sign(f - 0.5) * wall);
    float shoe = saturate((0.008 - abs(frac(a2 / PitchTrack + 0.0) - 0.04) * PitchTrack) / px + 0.5);   // shoe joint
    bar = max(bar, shoe * 0.6);
    bar = max(bar, 0.22);                            // the flat shoe plate presses everything
}
else                                                 // drum: flat with faint cross lines
{
    float f = frac(a2 / 0.07);
    bar = 0.3 + 0.3 * saturate((0.004 - abs(f - 0.5) * 0.07) / px + 0.5);
    grad = float2(0, (nf.a - 0.5) * 0.25);
}
float border = smoothstep(0.0, 0.07, x) * smoothstep(1.0, 0.93, x);
float crumble = smoothstep(0.25, 0.55, nz.g + nf.r * 0.4);
float pattern = saturate(bar * lerp(0.75, 1.0, crumble));
// pattern slopes are along the travel direction: rotate them into the world aligned tangent space
float2 dir = normalize(UV2 + float2(0.0001, 0));
float2 across = float2(-dir.y, dir.x);
float2 g = (across * grad.x + dir * grad.y) * DepthK * 0.9;
g += (float2(nf.r, nf.g) - 0.5) * 0.8;
// ridges of squeezed soil along both borders
float rim = saturate(1 - abs(x - 0.06) / 0.05) - saturate(1 - abs(x - 0.94) / 0.05);
g += across * rim * 0.5 * DepthK;
ONrm = normalize(float3(g, 1));
OR = lerp(0.85, 0.3, smoothstep(0.1, 0.9, moist)) + (nf.g - 0.5) * 0.15;
float edgeFade = smoothstep(0.0, 0.05, x) * smoothstep(1.0, 0.95, x);
OMask = VAlpha * edgeFade * saturate(pattern * 1.1 + 0.25 * border * crumble + 0.3 * abs(rim));
OAO = lerp(1.0, 0.65, pattern);
return VCol * lerp(1.0, 0.65, pattern) * lerp(0.8, 1.2, nf.r) * (1 + abs(rim) * 0.2);
"""


def print_material(noise):
    mat = material("M_Print", masked=True, folder=DEST)
    mat.set_editor_property("used_with_instanced_static_meshes", False)
    mat.set_editor_property("opacity_mask_clip_value", 0.333)
    g = Graph(mat)
    n = g.custom("M_Print", PRINT, [
        ("UVs", g.uv()), ("UV1", g.node("TextureCoordinate", coordinate_index=1)),
        ("UV2", g.node("TextureCoordinate", coordinate_index=2)), ("UV3", g.node("TextureCoordinate", coordinate_index=3)),
        ("VCol", (g.vc("R")[0], "")), ("VAlpha", g.vc("A")),
        ("TNoise", g.node("TextureObject", texture=noise, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)),
        ("PitchTyre", g.scalar("LugPitchTyre", 0.16, 0.05, 0.4)), ("PitchTrack", g.scalar("LugPitchTrack", 0.20, 0.1, 0.4)),
        ("DepthK", g.scalar("Depth", 1.0, 0.0, 2.0))], 3, [("ONrm", 3), ("OR", 1), ("OMask", 1), ("OAO", 1)])
    dither = g.node("MaterialFunctionCall")
    dither.set_material_function(unreal.load_asset(
        "/Engine/Functions/Engine_MaterialFunctions02/Utility/DitherTemporalAA"))
    g.link((n, "OMask"), dither, "Alpha Threshold")
    out(n, "", MP.MP_BASE_COLOR)
    out(n, "ONrm", MP.MP_NORMAL)
    out(n, "OR", MP.MP_ROUGHNESS)
    out(n, "OAO", MP.MP_AMBIENT_OCCLUSION)
    out(dither, "Result", MP.MP_OPACITY_MASK)
    out(g.node("Constant", r=0.3), "", MP.MP_SPECULAR)
    finish(mat)


def main():
    if not os.path.isdir(SRC):
        fail("texture folder not found: " + SRC)
    arrays = textures()
    noise = lib["noise_texture"](DEST)
    terrain_material(arrays, noise)
    clod_material(arrays, noise)
    water_material(noise)
    grass_material(noise)
    dust_material(noise)
    print_material(noise)
    unreal.log("TERRA_ASSETS terrain: done")


if __name__ != "tb_lib":
    main()
