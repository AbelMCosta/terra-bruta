# Creates the prop materials of Source/TerraBruta/Physics/MATERIALS.md under /Game/Terra/Props.
# Needs /Game/Terra/Tex (tex_import.py). Idempotent: existing materials are emptied and rebuilt.
# Run (materials only compile with a renderer, so no -nullrhi):
# UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this> -unattended -nosplash -RenderOffscreen -AllowCommandletRendering
import os
import random
import struct
import tempfile
import zlib

import unreal

PROPS = "/Game/Terra/Props"
TEX = "/Game/Terra/Tex"
MEL = unreal.MaterialEditingLibrary
MP = unreal.MaterialProperty


def fail(msg):
    unreal.log_error("TERRA_ASSETS props: " + msg)
    raise RuntimeError(msg)


# ------------------------------------------------------------------ tiling noise texture
# R, G: value-noise fbm (4 cells and up), B: Worley F1 (16 cells), A: fine grain.
def _value(size, cells, rnd):
    g = [[rnd.random() for _ in range(cells)] for _ in range(cells)]
    axis = []
    for x in range(size):
        p = x * cells / size
        i = int(p)
        t = p - i
        axis.append((i % cells, (i + 1) % cells, t * t * (3 - 2 * t)))
    out = []
    for y0, y1, ty in axis:
        row = [a + (b - a) * ty for a, b in zip(g[y0], g[y1])]
        out.extend([row[x0] + (row[x1] - row[x0]) * tx for x0, x1, tx in axis])
    return out


def _fbm(size, base, octaves, rnd):
    total = [0.0] * (size * size)
    amp, norm = 1.0, 0.0
    for o in range(octaves):
        layer = _value(size, base << o, rnd)
        total = [t + amp * v for t, v in zip(total, layer)]
        norm += amp
        amp *= 0.55
    # stretch: an fbm clusters around 0.5, thresholds need the whole range
    return [min(1.0, max(0.0, (t / norm - 0.5) * 1.8 + 0.5)) for t in total]


def _worley(size, cells, rnd):
    pts = [[(i + rnd.random(), j + rnd.random()) for i in range(cells)] for j in range(cells)]
    out = []
    for y in range(size):
        py = y * cells / size
        cy = int(py)
        for x in range(size):
            px = x * cells / size
            cx = int(px)
            best = 9.0
            for dy in (-1, 0, 1):
                for dx in (-1, 0, 1):
                    i, j = cx + dx, cy + dy
                    qx, qy = pts[j % cells][i % cells]
                    qx += i - i % cells
                    qy += j - j % cells
                    d = (qx - px) ** 2 + (qy - py) ** 2
                    if d < best:
                        best = d
            out.append(min(1.0, best ** 0.5))
    return out


def noise_texture(folder=PROPS):
    name = "T_Noise"
    full = folder + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(full):
        return unreal.load_asset(full)
    size = 512
    rnd = random.Random(1987)
    ch = [_fbm(size, 4, 6, rnd), _fbm(size, 4, 6, rnd), _worley(size, 16, rnd), _fbm(size, 128, 2, rnd)]
    data = bytearray()
    for y in range(size):
        data.append(0)
        for x in range(size):
            i = y * size + x
            data.extend(int(c[i] * 255 + 0.5) for c in ch)

    def chunk(tag, body):
        return struct.pack(">I", len(body)) + tag + body + struct.pack(">I", zlib.crc32(tag + body) & 0xffffffff)

    path = os.path.join(tempfile.gettempdir(), "terra", "pack", name + ".png")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(bytes(data), 6)) + chunk(b"IEND", b""))
    task = unreal.AssetImportTask()
    for key, value in (("filename", path), ("destination_path", folder), ("destination_name", name),
                       ("automated", True), ("replace_existing", True), ("save", False)):
        task.set_editor_property(key, value)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    tex = unreal.load_asset(full)
    if not tex:
        fail("noise import failed")
    tex.set_editor_property("srgb", False)
    tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
    unreal.EditorAssetLibrary.save_loaded_asset(tex, False)
    return tex


# ------------------------------------------------------------------ graph helpers
class Graph:
    """Nodes of one material (or material function). Inputs are (node, output) pairs."""

    def __init__(self, owner, function=False):
        self.owner, self.function, self.cache, self.y = owner, function, {}, 0

    def node(self, cls_name, **props):
        cls = getattr(unreal, "MaterialExpression" + cls_name)
        self.y += 60
        if self.function:
            n = MEL.create_material_expression_in_function(self.owner, cls, -600, self.y)
        else:
            n = MEL.create_material_expression(self.owner, cls, -600, self.y)
        if not n:
            fail("cannot create " + cls_name)
        for k, v in props.items():
            n.set_editor_property(k, v)
        return n

    def once(self, key, make):
        if key not in self.cache:
            self.cache[key] = make()
        return self.cache[key]

    def link(self, src, dst, pin):
        node, out = src if isinstance(src, tuple) else (src, "")
        if not MEL.connect_material_expressions(node, out, dst, pin):
            fail("cannot connect %s.%s -> %s.%s" % (node.get_name(), out, dst.get_name(), pin))

    # common sources
    def scalar(self, name, value, lo=0.0, hi=1.0):
        return self.once("p" + name, lambda: self.node(
            "ScalarParameter", parameter_name=name, default_value=value, slider_min=lo, slider_max=hi))

    def vector(self, name, rgb):
        return self.once("p" + name, lambda: self.node(
            "VectorParameter", parameter_name=name, default_value=unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0)))

    def tex(self, asset):
        def make():
            path = asset if asset.startswith("/") else "%s/T_%s" % (TEX, asset)
            t = unreal.load_asset(path)
            if not t:
                fail("missing texture %s (run tex_import.py first)" % path)
            s = unreal.MaterialSamplerType
            kind = {unreal.TextureCompressionSettings.TC_NORMALMAP: s.SAMPLERTYPE_NORMAL,
                    unreal.TextureCompressionSettings.TC_MASKS: s.SAMPLERTYPE_MASKS,
                    unreal.TextureCompressionSettings.TC_ALPHA: s.SAMPLERTYPE_ALPHA}.get(
                        t.get_editor_property("compression_settings"), s.SAMPLERTYPE_COLOR)
            return self.node("TextureObject", texture=t, sampler_type=kind)
        return self.once("t" + asset, make)

    def uv(self):
        return self.once("uv", lambda: self.node("TextureCoordinate"))

    def vc(self, channel):
        return (self.once("vc", lambda: self.node("VertexColor")), channel)

    def lp(self):
        return self.once("lp", lambda: self.node("LocalPosition"))

    def vnormal(self):
        return self.once("vn", lambda: self.node("VertexNormalWS"))

    def simple(self, cls_name):
        return self.once(cls_name, lambda: self.node(cls_name))

    def const3(self, r, g, b):
        return self.node("Constant3Vector", constant=unreal.LinearColor(r, g, b, 1.0))

    def _instance_to_world(self, key, cls_name, value):
        def make():
            if cls_name == "TransformPosition":
                t = self.node(cls_name,
                              transform_source_type=unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_INSTANCE,
                              transform_type=unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD)
            else:
                t = self.node(cls_name,
                              transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_INSTANCE,
                              transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
            self.link(self.const3(*value), t, "")
            return t
        return self.once(key, make)

    def origin(self):
        return self._instance_to_world("org", "TransformPosition", (0, 0, 0))

    def axis_x(self):
        return self._instance_to_world("ax", "Transform", (1, 0, 0))

    def axis_z(self):
        return self._instance_to_world("az", "Transform", (0, 0, 1))

    def custom(self, desc, code, inputs, out_type=3, extra=()):
        """Custom HLSL node. inputs: list of (name, source). extra: list of (name, float count)."""
        types = {1: unreal.CustomMaterialOutputType.CMOT_FLOAT1, 2: unreal.CustomMaterialOutputType.CMOT_FLOAT2,
                 3: unreal.CustomMaterialOutputType.CMOT_FLOAT3}
        pins, outs = [], []
        for name, _ in inputs:
            p = unreal.CustomInput()
            p.set_editor_property("input_name", name)
            pins.append(p)
        for name, size in extra:
            o = unreal.CustomOutput()
            o.set_editor_property("output_name", name)
            o.set_editor_property("output_type", types[size])
            outs.append(o)
        n = self.node("Custom", description=desc)
        n.set_editor_property("inputs", pins)
        n.set_editor_property("additional_outputs", outs)
        n.set_editor_property("output_type", types[out_type])
        n.set_editor_property("code", code)
        for name, src in inputs:
            self.link(src, n, name)
        return n


def material(name, masked=False, foliage=False, world_normal=False, folder=PROPS):
    full = folder + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(full):
        mat = unreal.load_asset(full)
        MEL.delete_all_material_expressions(mat)
    else:
        mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            name, folder, unreal.Material, unreal.MaterialFactoryNew())
    if not mat:
        fail("cannot create " + name)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED if masked else unreal.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE if foliage
                            else unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
    mat.set_editor_property("two_sided", foliage)
    mat.set_editor_property("opacity_mask_clip_value", 0.4 if masked else 0.3333)
    mat.set_editor_property("tangent_space_normal", not world_normal)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    mat.set_editor_property("dithered_lod_transition", True)
    return mat


def out(node, pin, prop):
    if not MEL.connect_material_property(node, pin, prop):
        fail("cannot connect output %s to %s" % (pin, prop))


def finish(mat):
    MEL.recompile_material(mat)
    if not unreal.EditorAssetLibrary.save_loaded_asset(mat, False):
        fail("cannot save " + mat.get_name())
    unreal.log("TERRA_ASSETS props: %s built" % mat.get_name())


# ------------------------------------------------------------------ shared HLSL
# A struct is the way to declare functions inside a custom node.
LIB = r"""
struct FLib
{
    float4 S(Texture2D T, float2 uv) { return T.Sample(Material.Wrap_WorldGroupSettings, uv); }
    float4 Mean(Texture2D T) { return T.SampleLevel(Material.Wrap_WorldGroupSettings, float2(0.5, 0.5), 16); }
    float3 Nrm(Texture2D T, float2 uv) { float2 n = S(T, uv).rg * 2 - 1; return float3(n, sqrt(saturate(1 - dot(n, n)))); }
    float Luma(float3 c) { return dot(c, float3(0.2126, 0.7152, 0.0722)); }
    float4 Hash(float2 p)
    {
        float4 q = frac(float4(p.xyxy) * float4(0.1031, 0.1030, 0.0973, 0.1099));
        q += dot(q, q.wzxy + 33.33);
        return frac((q.xxyz + q.yzzw) * q.zywx);
    }
};
FLib L;
"""

# ------------------------------------------------------------------ wind (one function for bark and foliage)
WIND = r"""
float z = max(LP.z, 0) / 1500.0;
float3 dir = float3(0.8, 0.6, 0);
float2 q = Origin.xy / 4000.0 + Time * 0.15;
float2 c = floor(q), f = frac(q);
f = f * f * (3 - 2 * f);
#define TB_H(o) frac(sin(dot(c + o, float2(12.9898, 78.233))) * 43758.5453)
float gust = 0.5 + 0.5 * lerp(lerp(TB_H(float2(0, 0)), TB_H(float2(1, 0)), f.x), lerp(TB_H(float2(0, 1)), TB_H(float2(1, 1)), f.x), f.y);
#undef TB_H
float hash = frac(dot(Origin.xy, float2(0.00137, 0.00271))) * 6.2832;
float3 trunk = dir * z * z * 14.0 * sin(Time * 0.9 + hash) * saturate(Up.z);
float3 branch = float3(0.3, 0.22, 1.0) * R * 7.0 * sin(Time * 2.1 + G * 6.2832 + hash);
float3 flutter = N * (FlutterOn * R * V * 1.6 * sin(Time * 9.0 + G * 40.0 + V * 5.0));
return (trunk + branch + flutter) * gust * Strength;
"""


def wind_function():
    name = "MF_Wind"
    full = PROPS + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(full):
        fn = unreal.load_asset(full)
        MEL.delete_all_material_expressions_in_function(fn)
    else:
        fn = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            name, PROPS, unreal.MaterialFunction, unreal.MaterialFunctionFactoryNew())
    g = Graph(fn, function=True)
    flutter_in = g.node("FunctionInput", input_name="Flutter",
                        input_type=unreal.FunctionInputType.FUNCTION_INPUT_SCALAR,
                        use_preview_value_as_default=True)
    uv_v = g.node("ComponentMask", r=False, g=True, b=False, a=False)
    g.link(g.uv(), uv_v, "")
    code = g.custom("TerraWind", WIND, [
        ("LP", g.lp()), ("Origin", g.origin()), ("Up", g.axis_z()), ("N", g.vnormal()),
        ("Time", g.simple("Time")), ("R", g.vc("R")), ("G", g.vc("G")), ("V", uv_v),
        ("FlutterOn", flutter_in), ("Strength", g.scalar("WindStrength", 1.0, 0.0, 3.0))])
    result = g.node("FunctionOutput", output_name="WPO")
    g.link(code, result, "")
    MEL.update_material_function(fn, None)
    unreal.EditorAssetLibrary.save_loaded_asset(fn, False)
    return fn


def add_wind(g, fn, flutter):
    call = g.node("MaterialFunctionCall")
    call.set_material_function(fn)
    value = g.node("Constant", r=flutter)
    g.link(value, call, "Flutter")
    out(call, "WPO", MP.MP_WORLD_POSITION_OFFSET)


# ------------------------------------------------------------------ bark
# Tubes are built with the tangent along V (the trunk), so a normal sampled at (U, V) is rotated: (n.y, -n.x).
BARK_HEAD = LIB + r"""
float u = UVs.x, v = UVs.y;
float z = LP.z / 100.0;
float nearW = saturate(1 - (Depth - 250) / 900);
float tile = PlateScale * 0.5;
float4 macro = L.S(TNoise, float2(u * 0.5, v * 0.21) + PIR * 7.31);
float4 mid = L.S(TNoise, float2(u * 1.0, v * 0.9) + 0.37);
float grain = L.S(TNoise, float2(u * 3.0, v * tile * 3.0)).a - 0.5;
float2 uvP = float2(u, v * tile);
float3 pc = L.S(PColor, uvP).rgb, pm = L.Mean(PColor).rgb;
float ph = L.S(PHeight, uvP).r - L.Mean(PHeight).r;
float2 parm = L.S(PArm, uvP).rg;
float3 pn = L.Nrm(PNormal, uvP);
float2 pd = L.Nrm(PNormal, uvP * 5.0 + 0.31).xy * 0.5 * nearW;
float lum = clamp(L.Luma(pc) / max(L.Luma(pm), 0.01), 0.2, 2.6);
float crack = smoothstep(0.02, -0.14, ph);
"""

PINE = r"""
float high = smoothstep(2.6, 5.5, z + (macro.g - 0.5) * 3.0);
float red = saturate((pc.r / max(pc.b, 0.005) - pm.r / max(pm.b, 0.005)) * 0.9);
float flake = saturate(high * 0.8 + red * 0.55 + (mid.r - 0.55) * 0.9 * high);
float3 footCol = lerp(ColA, L.Luma(ColA).xxx * float3(1.05, 1.0, 0.95), 0.4);
float3 base = lerp(footCol, ColB, flake);
base *= lerp(1.0, lum, 0.92);
base *= 1 - 0.55 * crack;
base = lerp(base, L.Luma(base).xxx * 1.5, saturate((mid.g - 0.62) * 3) * 0.45 * (1 - high));
float2 nxy = (pn.xy + pd) * Relief * lerp(1.0, 0.65, high);
float3 nrm = normalize(float3(nxy, pn.z));
float rough = Rough + (parm.g - L.Mean(PArm).g) * 0.5 - high * 0.05;
float ao = lerp(1.0, parm.r, 0.85) * (1 - 0.35 * crack);
"""

BIRCH = r"""
float2 uvB = float2(v * tile * 1.4, u);
float3 bc = L.S(BColor, uvB).rgb, bm = L.Mean(BColor).rgb;
float stria = clamp(L.Luma(bc) / max(L.Luma(bm), 0.01), 0.4, 1.6);
float3 bn = L.Nrm(BNormal, uvB);
float band = L.S(TNoise, float2(u * 0.5, v * 0.75) + 0.11).r;
float3 paper = ColA * lerp(0.78, 1.12, band) * lerp(1.0, stria, 0.28) * (1 + grain * 0.22);
paper = lerp(paper, paper * float3(1.05, 0.9, 0.78), saturate((macro.g - 0.45) * 2.5));
paper = lerp(paper, paper * float3(0.72, 0.74, 0.72), saturate((mid.g - 0.55) * 3));
// lenticels: short dark dashes around the trunk
float wob = (mid.r - 0.5);
float lent = 0;
float2 freq[2] = { float2(8, 26), float2(14, 55) };
for (int k = 0; k < 2; ++k)
{
    float2 p = float2(u, v + wob * 0.012) * freq[k] + k * 0.43;
    float2 id = floor(p), f = frac(p) - 0.5;
    float4 h = L.Hash(id + 17.0 * k);
    float2 d = float2(f.x / (0.22 + 0.28 * h.y), (f.y + (h.z - 0.5) * 0.45) / (0.09 + 0.09 * h.w));
    lent = max(lent, saturate((1 - length(d)) * 3.0) * step(0.5 + 0.12 * k, h.x));
}
// black chevron scars where branches were
float scar = 0;
{
    float2 p = float2(u * 2.0, v * 1.7);
    float2 id = floor(p), f = frac(p) - 0.5;
    float4 h = L.Hash(id + 53.0);
    f += (h.yz - 0.5) * 0.35 + (float2(mid.g, mid.r) - 0.5) * 0.16 + (grain * 0.05);
    float w = 0.16 + 0.22 * h.w;
    float x = f.x / w;
    float y = (f.y - abs(f.x) * 0.55 + 0.05) / (0.03 + 0.09 * saturate(1 - abs(x)));
    scar = saturate((1 - abs(y)) * 2.0) * saturate((1 - abs(x)) * 4.0) * step(0.55, h.x);
}
float black = saturate(max(lent * 0.85, scar));
float3 base = lerp(paper, ColB * (0.6 + 0.8 * lum * 0.5 + 0.4), black);
// dark cracked bark at the foot, climbing in ragged tongues
float foot = smoothstep(0.75, 0.35, z + (macro.r - 0.5) * 0.9 + (mid.r - 0.5) * 0.45 - ph * 0.9);
float3 old = lerp(ColB * 1.3, float3(0.17, 0.15, 0.13), saturate(ph * 4 + 0.35)) * lerp(1.0, lum, 0.8) * (1 - 0.5 * crack);
base = lerp(base, old, foot);
float2 nB = float2(bn.x, -bn.y) * 0.3;                                 // swapped UV: rotation differs
float2 nxyPaper = nB;
float2 nxyOld = float2(pn.y + pd.y, -pn.x - pd.x) * 1.2;
float2 nxyTan = lerp(nxyPaper, nxyOld, saturate(foot + scar * 0.7)) * Relief;
float3 nrm = normalize(float3(nxyTan, 1));
float rough = lerp(Rough - 0.22 + grain * 0.15, Rough + 0.04, saturate(foot + black));
float ao = lerp(1.0, parm.r * (1 - 0.35 * crack), foot) * (1 - 0.2 * scar);
"""

BARK_TAIL = r"""
// far detail
base *= lerp(0.82, 1.16, macro.r) * (1 + (PIR - 0.5) * 0.16) * (1 + grain * 0.3 * nearW);
// moss on the world -X side of the foot
float side = saturate(dot(WN, float3(-1, 0, 0)) * 1.3 + 0.1);
float low = smoothstep(150, 25, LP.z + (macro.g - 0.5) * 130 + (mid.g - 0.5) * 50);
float mossN = L.S(TNoise, float2(u * 2.0, v * 2.6) + 0.63).r;
float moss = smoothstep(0.50, 0.74, mossN * 0.75 + side * low * Moss * 1.5 - 0.3 + crack * 0.25 + grain * 0.55 + (mid.g - 0.5) * 0.35) * saturate(side * low * Moss * 12);
float mg = L.S(TNoise, float2(u * 7.0, v * 9.0)).a;
float3 mossCol = lerp(float3(0.008, 0.018, 0.002), float3(0.055, 0.085, 0.010), saturate(mg * 1.6 - 0.3));
base = lerp(base, mossCol, moss);
nrm = normalize(lerp(nrm, float3((mg - 0.5) * 1.4, grain * 1.4, 1), moss));
rough = lerp(rough, 0.95, moss);
// soil on the root ball
float soil = smoothstep(1.0, -9.0, LP.z + (mid.r - 0.5) * 30);
float2 uvS = float2(u * 2.0, v * 2.2);
float3 sc = L.S(SColor, uvS).rgb;
float slum = L.Luma(sc) / max(L.Luma(L.Mean(SColor).rgb), 0.01);
base = lerp(base, float3(0.09, 0.06, 0.04) * slum, soil);
float3 sn = L.Nrm(SNormal, uvS);
nrm = normalize(lerp(nrm, float3(sn.y, -sn.x, sn.z), soil));
rough = lerp(rough, 0.93, soil);
// wetness: water gathers in cracks and moss first
float wet = saturate(Wet * (1.15 + crack * 0.6 + moss * 0.3));
base *= lerp(1.0, 0.55, wet);
rough = lerp(rough, 0.35, wet * (1 - 0.4 * moss));
ONrm = nrm;
ORough = saturate(rough);
OAO = saturate(ao * VCB);
return base * lerp(1.0, VCB, 0.35);
"""


def bark(name, birch, wind):
    mat = material(name)
    g = Graph(mat)
    a = (0.62, 0.58, 0.52) if birch else (0.115, 0.066, 0.040)
    b = (0.035, 0.030, 0.027) if birch else (0.30, 0.15, 0.075)
    head = BARK_HEAD
    if not birch:  # pine plates are elongated and run up the trunk: U around, V up, normal rotated for the tube
        head += "pn.xy = float2(pn.y, -pn.x); pd = float2(pd.y, -pd.x);\n"
    inputs = [
        ("UVs", g.uv()), ("LP", g.lp()), ("WN", g.vnormal()), ("Depth", g.simple("PixelDepth")),
        ("PIR", g.simple("PerInstanceRandom")), ("VCB", g.vc("B")),
        ("ColA", g.vector("BaseColorA", a)), ("ColB", g.vector("BaseColorB", b)),
        ("PlateScale", g.scalar("PlateScale", 3.0, 1.0, 8.0)), ("Relief", g.scalar("Relief", 1.0, 0.0, 2.0)),
        ("Rough", g.scalar("Roughness", 0.88, 0.6, 1.0)), ("Moss", g.scalar("Moss", 0.25)),
        ("Wet", g.scalar("Wetness", 0.0)), ("TNoise", g.tex(PROPS + "/T_Noise")),
        ("PColor", g.tex("pine_color")), ("PHeight", g.tex("pine_height")), ("PArm", g.tex("pine_arm")),
        ("PNormal", g.tex("pine_normal")), ("SColor", g.tex("dirt_color")), ("SNormal", g.tex("dirt_normal"))]
    if birch:
        inputs += [("BColor", g.tex("birch_color")), ("BNormal", g.tex("birch_normal"))]
    n = g.custom(name, head + (BIRCH if birch else PINE) + BARK_TAIL, inputs, 3,
                 [("ONrm", 3), ("ORough", 1), ("OAO", 1)])
    out(n, "", MP.MP_BASE_COLOR)
    out(n, "ONrm", MP.MP_NORMAL)
    out(n, "ORough", MP.MP_ROUGHNESS)
    out(n, "OAO", MP.MP_AMBIENT_OCCLUSION)
    out(g.node("Constant", r=0.3), "", MP.MP_SPECULAR)
    add_wind(g, wind, 0.0)
    finish(mat)


# ------------------------------------------------------------------ needles
NEEDLES = LIB + r"""
float x = abs(UVs.x - 0.5) * 2, v = UVs.y;
float nz = L.S(TNoise, UVs * 2.25 + Phase * 3.7).r;
float lim = 0.99 * sqrt(max(sin(3.14159 * clamp(0.06 + v * 0.9, 0, 1)), 0));
float sideId = step(0.5, UVs.x);
// two layers of needles, each needle with its own length and tint
float cov = 0, tint = 0.5, mid = 0, along = 0;
for (int k = 0; k < 2; ++k)
{
    float s = v * (k ? 29.0 : 34.0) - x * (k ? 9.0 : 14.0) + 0.22 * nz + k * 0.47 + sideId * 0.31 * (k + 1);
    float f = frac(s), id = floor(s);
    float4 h = L.Hash(float2(id + 61.0 * k, sideId * 7.0 + floor(Phase * 13.0) + 1.0));
    float len = lim * (0.72 + 0.38 * h.x) + (nz - 0.5) * 0.16;
    float t = x / max(len, 0.01);
    float width = (k ? 0.52 : 0.60) * (1 - 0.55 * t * t);             // needles taper to a point
    float w = max(fwidth(v) * (k ? 29.0 : 34.0) + fwidth(x) * 11.0, 0.02);
    float c = saturate((width * 0.5 - abs(f - 0.21)) / w + 0.5) * step(x, len);
    if (c > cov) { cov = c; tint = h.y; mid = 1 - saturate(abs(f - 0.21) / max(width * 0.5, 0.01)); along = t; }
}
float px = max(fwidth(x), fwidth(v));
float twig = step(x, 0.035 * (1.2 - v) + 0.012) * step(v, 0.97);
float far = max(saturate((Depth - 1800) / 2500), saturate((px - 0.03) * 16));
float solid = step(x, lim * (0.75 + 0.55 * nz));
float mask = lerp(max(cov, twig), solid, far);
float3 col = lerp(ColOld, ColNew, pow(saturate(v), 1.5));
col = lerp(col, ColNew, saturate(along - 0.6) * 0.6);
col *= lerp(0.8, 1.2, Phase) * lerp(0.7, 1.35, tint) * (1 + 0.35 * mid) * (1 + (PIR - 0.5) * 0.2);
float dry = saturate(Dry * 1.4 + step(0.93, tint) * 0.55 - 0.1 * (1 - v));
col = lerp(col, float3(0.20, 0.11, 0.04) * lerp(0.7, 1.3, tint), dry);
col = lerp(col, float3(0.075, 0.045, 0.026) * (0.7 + nz * 0.7), twig * (1 - far));
float occ = VCB * lerp(0.72, 1.0, saturate(x / max(lim, 0.05) + v * 0.4));
float wet = Wet;
col *= occ * lerp(1.0, 0.65, wet);
float3 n = WN * Face;                                                    // keep the crown-leaning normal
float3 jit = float3(tint - 0.5, frac(tint * 7.31) - 0.5, mid - 0.5);
ONrm = normalize(n + jit * 0.55 * (1 - far));
ORough = lerp(Rough, 0.2, wet);
OSss = col * Trans * float3(2.4, 3.0, 1.0);
OMask = mask;
OAO = occ;
return col;
"""

# ------------------------------------------------------------------ leaves
LEAVES = LIB + r"""
float2 uv = UVs;
float seed = floor(Phase * 29.0) + 1.0;
float px = max(max(fwidth(uv.x), fwidth(uv.y)), 0.0005);
float cov = 0, depthK = -1, vein = 0, edge = 0;
float4 hb = 0.5;
float petiole = 0;
int2 c0 = int2(floor(uv * 5.0));
for (int j = -1; j <= 1; ++j)
for (int i = -1; i <= 1; ++i)
{
    int2 c = c0 + int2(i, j);
    if (c.x < 0 || c.y < 0 || c.x > 4 || c.y > 4) continue;
    float4 h = L.Hash(float2(c) + seed * 7.13);
    float4 h2 = L.Hash(float2(c.yx) + seed * 3.71 + 19.0);
    float2 ctr = (float2(c) + 0.5) / 5.0 + (h.xy - 0.5) * 0.09;
    if (length(ctr - float2(0.5, 0.45)) > 0.43) continue;
    float ang = atan2(ctr.y - 0.18, ctr.x - 0.5) + (h.z - 0.5) * 1.7;
    float2 dir = float2(cos(ang), sin(ang));
    float sz = 0.82 + 0.36 * h.w;
    float2 d = uv - ctr;
    float a = dot(d, dir), b = dot(d, float2(-dir.y, dir.x));
    float t = a / (0.112 * sz);
    float hw = 0.068 * sz * saturate(1 - t * t) * (1 - 0.28 * t) * (1 + 0.07 * abs(frac(t * 6.0 - abs(b) * 40.0) - 0.5));
    // stalk of this leaf, towards the twig
    float s = clamp(-a - 0.105 * sz, 0, 0.07);
    petiole = max(petiole, saturate((0.0045 - length(float2(a + 0.105 * sz + s, b))) / px + 0.5));
    float k = saturate((hw - abs(b)) / px + 0.5) * step(abs(t), 1);
    if (k > 0.3 && h2.x > depthK)
    {
        depthK = h2.x; cov = k; hb = h2;
        float mr = saturate(1 - abs(b) / (0.0055 * (1.1 - t * 0.8) + px));
        float lat = saturate(1 - abs(frac((a - abs(b) * 0.9) * 26.0) - 0.5) * 6.0) * saturate(1 - abs(b) / max(hw, 0.001));
        vein = max(mr, lat * 0.55);
        edge = saturate(abs(b) / max(hw, 0.001));
    }
}
float stem = saturate((0.011 * (1 - uv.y) + 0.002 - abs(uv.x - 0.5 - 0.025 * sin(uv.y * 11 + seed))) / px + 0.5) * step(uv.y, 0.68);
float2 q = float2(abs(uv.x - 0.5), uv.y);
float br = saturate((0.0035 - abs(q.y - 0.18 - q.x * 0.75)) / px + 0.5) * step(q.x, 0.27);
br = max(br, saturate((0.003 - abs(q.y - 0.40 - q.x * 0.9)) / px + 0.5) * step(q.x, 0.22));
float twig = max(max(stem, br), petiole);
float far = max(saturate((Depth - 3000) / 4000), saturate((px - 0.045) * 14));
float nz = L.S(TNoise, uv * 1.7 + Phase * 5.0).r;
float solid = step(length(uv - float2(0.5, 0.45)), 0.24 + 0.30 * nz) * step(0.42, L.S(TNoise, uv * 3.1 + Phase * 2.0).g);
float mask = lerp(max(cov, twig), solid, far);
float isLeaf = step(0.3, cov);
float3 col = lerp(Col1, Col2, saturate(hb.y * 1.2 - 0.1 + (Phase - 0.5) * 0.7));
col *= lerp(0.72, 1.28, hb.z) * (1 + (PIR - 0.5) * 0.25);
float aut = saturate((Autumn * 1.6 - hb.w * 0.6) * 2.0);
col = lerp(col, float3(0.45, 0.24, 0.02) * lerp(0.6, 1.15, hb.z), aut);
col = lerp(col, float3(0.20, 0.12, 0.03), step(0.95, hb.w) * edge);       // a few damaged leaves
float grain = L.S(TNoise, uv * 2.0).a - 0.5;
col *= 1 + grain * 0.45;
col = lerp(col, col * 1.6 + float3(0.02, 0.025, 0.0), vein * 0.6 * (1 - far));
col *= lerp(1.0, 0.82, edge * edge * (1 - far));
col = lerp(col, col * 1.08 + 0.018, step(Face, 0) * 0.8);                   // paler underside
col = lerp(col, float3(0.085, 0.052, 0.03), saturate(twig - isLeaf) * (1 - far));
col = lerp(col, lerp(Col1, Col2, 0.4 + (Phase - 0.5) * 0.5) * (0.7 + nz * 0.6), far);
float occ = VCB * lerp(0.75, 1.0, saturate(depthK + 0.4));
col *= occ * 0.82 * lerp(1.0, 0.65, Wet);
float3 tilt = float3(hb.x - 0.5, hb.y - 0.5, hb.z - 0.5) * 0.9 + (edge - 0.5) * 0.15;
ONrm = normalize(WN * Face + tilt * (1 - far));
col = lerp(col, dot(col, float3(0.3, 0.6, 0.1)) * float3(1.05, 1.0, 0.7), 0.18) * 0.9;
ORough = lerp(Rough + 0.22 + grain * 0.2 - vein * 0.05, 0.15, Wet);
OSss = col * Trans * float3(2.2, 2.6, 0.7) * (1 - 0.35 * vein);
OMask = mask;
OAO = occ;
return col;
"""


def foliage(name, wind):
    mat = material(name, masked=True, foliage=True, world_normal=True)
    g = Graph(mat)
    inputs = [
        ("UVs", g.uv()), ("WN", g.vnormal()), ("Face", g.simple("TwoSidedSign")), ("Depth", g.simple("PixelDepth")),
        ("PIR", g.simple("PerInstanceRandom")), ("Phase", g.vc("G")), ("VCB", g.vc("B")),
        ("Wet", g.scalar("Wetness", 0.0)), ("TNoise", g.tex(PROPS + "/T_Noise"))]
    if name == "M_Needles":
        code = NEEDLES
        inputs += [("ColNew", g.vector("ColorNew", (0.075, 0.135, 0.045))), ("ColOld", g.vector("ColorOld", (0.022, 0.050, 0.020))),
                   ("Trans", g.scalar("Translucency", 0.35)), ("Rough", g.scalar("Roughness", 0.6, 0.4, 0.9)),
                   ("Dry", g.scalar("Dry", 0.0))]
    else:
        code = LEAVES
        inputs += [("Col1", g.vector("LeafColor", (0.105, 0.185, 0.035))), ("Col2", g.vector("LeafColor2", (0.21, 0.23, 0.045))),
                   ("Trans", g.scalar("Translucency", 0.55)), ("Rough", g.scalar("Roughness", 0.5, 0.3, 0.9)),
                   ("Autumn", g.scalar("Autumn", 0.0))]
    n = g.custom(name, code, inputs, 3, [("ONrm", 3), ("ORough", 1), ("OSss", 3), ("OMask", 1), ("OAO", 1)])
    out(n, "", MP.MP_BASE_COLOR)
    out(n, "ONrm", MP.MP_NORMAL)
    out(n, "ORough", MP.MP_ROUGHNESS)
    out(n, "OSss", MP.MP_SUBSURFACE_COLOR)
    out(n, "OMask", MP.MP_OPACITY_MASK)
    out(n, "OAO", MP.MP_AMBIENT_OCCLUSION)
    out(g.node("Constant", r=0.12), "", MP.MP_SPECULAR)
    add_wind(g, wind, 1.0)
    finish(mat)


# ------------------------------------------------------------------ sawn / splintered wood
WOOD = LIB + r"""
float2 c = UVs - 0.5;
float r = length(c) * 2;
float a = atan2(c.y, c.x);
float4 n1 = L.S(TNoise, UVs * 0.9 + PIR * 3.1 + Seed);
float4 n2 = L.S(TNoise, UVs * 4.0 + 0.2);
float grain = L.S(TNoise, UVs * float2(2.0, 9.0)).a - 0.5;
float rw = r + (n1.r - 0.5) * 0.06 + (n2.g - 0.5) * 0.008;               // the pith is never a perfect circle
float s = pow(max(rw, 0), 1.12) * Rings * 0.62 + n1.g * 0.25;
float f = frac(s), w = max(fwidth(s), 0.04);
float ring = smoothstep(0.55 - w, 0.82, f) * (1 - smoothstep(1 - w, 1.0, f));
float heart = 1 - smoothstep(0.40, 0.50, rw + (n2.r - 0.5) * 0.08);
float3 col = lerp(Sap, Heart, heart) * lerp(1.0, 0.5, ring) * (0.9 + 0.25 * n1.b) * (1 + grain * 0.35);
col *= lerp(0.85, 1.15, L.Hash(float2(floor(s), 3.0)).x);
// medullary rays and fibre ends
float ray = saturate(1 - abs(frac(a * 14.0 + n2.r * 1.5) - 0.5) * 9.0) * saturate(r * 3 - 0.4);
col = lerp(col, col * 1.35, ray * 0.35);
float pore = smoothstep(0.62, 0.85, L.S(TNoise, UVs * 7.0).a);
col *= 1 - 0.25 * pore;
// radial drying cracks
float crack = 0;
for (int k = 0; k < 3; ++k)
{
    float4 h = L.Hash(float2(k + 1.0, floor(Seed * 31.0) + 2.0));
    float a0 = h.x * 6.2832;
    float d = abs(atan2(sin(a - a0), cos(a - a0))) * r + (n2.g - 0.5) * 0.035;
    float wd = 0.022 * saturate((0.45 + 0.45 * h.y - r) * 3) * saturate(r * 6);
    crack = max(crack, saturate((wd - abs(d)) / max(fwidth(r), 0.004)));
}
col *= 1 - 0.82 * crack;
col = lerp(col, L.Luma(col).xxx * 0.8, saturate((n1.g - 0.55) * 2.5) * 0.45);      // weathered patches
// cambium and bark ring
float camb = smoothstep(0.89, 0.915, rw) * (1 - smoothstep(0.93, 0.945, rw));
col = lerp(col, Sap * float3(0.8, 0.55, 0.4), camb);
float barkM = smoothstep(0.93, 0.955, rw);
float3 bk = L.S(BColor, float2(a * 0.95, r * 1.5)).rgb * 0.75;
col = lerp(col, bk, barkM);
// splintered fibres: slopes of the noise height plus the ring grooves
float e = 1.0 / 128.0;
float h0 = L.S(TNoise, UVs * float2(5.0, 2.0)).g;
float2 slope = float2(L.S(TNoise, (UVs + float2(e, 0)) * float2(5.0, 2.0)).g - h0, L.S(TNoise, (UVs + float2(0, e)) * float2(5.0, 2.0)).g - h0);
float2 nxy = -slope * 1.2 + c / max(r, 0.01) * (ring - 0.3) * 0.18 + float2(grain, n2.a - 0.5) * 0.35;
float3 bn = L.Nrm(BNormal, float2(a * 0.95, r * 1.5));
nxy = lerp(nxy, bn.xy * 1.2, barkM);
ONrm = normalize(float3(nxy, 1));
ORough = saturate(Rough + grain * 0.2 - ring * 0.12 + barkM * 0.1);
OAO = saturate(VCB * (1 - 0.6 * crack) * (0.85 + 0.15 * h0));
return col;
"""


def wood():
    mat = material("M_WoodCut")
    g = Graph(mat)
    n = g.custom("M_WoodCut", WOOD, [
        ("UVs", g.uv()), ("PIR", g.simple("PerInstanceRandom")), ("Seed", g.vc("G")), ("VCB", g.vc("B")),
        ("Heart", g.vector("Heart", (0.42, 0.25, 0.12))), ("Sap", g.vector("Sap", (0.66, 0.48, 0.28))),
        ("Rings", g.scalar("Rings", 22.0, 8.0, 40.0)), ("Rough", g.scalar("Roughness", 0.8, 0.5, 1.0)),
        ("TNoise", g.tex(PROPS + "/T_Noise")), ("BColor", g.tex("pine_color")), ("BNormal", g.tex("pine_normal"))],
        3, [("ONrm", 3), ("ORough", 1), ("OAO", 1)])
    out(n, "", MP.MP_BASE_COLOR)
    out(n, "ONrm", MP.MP_NORMAL)
    out(n, "ORough", MP.MP_ROUGHNESS)
    out(n, "OAO", MP.MP_AMBIENT_OCCLUSION)
    out(g.node("Constant", r=0.3), "", MP.MP_SPECULAR)
    finish(mat)


# ------------------------------------------------------------------ rock
# Triplanar in instance space (metres, scaled by the instance), so nothing swims on a rolling boulder.
ROCK = LIB + r"""
float scale = length(AxisX);
float3 p = LP * scale / 100.0;
float3 up = WN;
float3 n = normalize(VN);
float3 w = pow(abs(n), 6.0);
w /= (w.x + w.y + w.z);
float nearW = saturate(1 - (Depth - 300) / 900);
float ds = DetailScale;
float2 ux = p.zy, uy = p.xz, uz = p.xy;
#define TRI(T, k, o) (L.S(T, ux * (k) + (o)) * w.x + L.S(T, uy * (k) + (o)) * w.y + L.S(T, uz * (k) + (o)) * w.z)
// far: big patches of the two stone colours
float4 big = TRI(TNoise, 0.16 * ds, PIR * 5.3);
float4 med = TRI(TNoise, 0.55 * ds, 0.29);
// middle: scanned stone
float3 tc = TRI(BColor, 0.62 * ds, 0.0).rgb;
float3 tm = L.Mean(BColor).rgb;
float lum = clamp(L.Luma(tc) / L.Luma(tm), 0.25, 1.9);
float3 hue = tc / max(tm, 0.01) / max(lum, 0.2);
float3 arm = TRI(BArm, 0.62 * ds, 0.0).rgb;
float3 armM = L.Mean(BArm).rgb;
float3 base = lerp(ColA, ColB, smoothstep(0.35, 0.68, big.r * 0.75 + med.g * 0.25));
base *= lerp(1.0, lum, 0.6) * lerp(1.0.xxx, hue, 0.12);
// faint parallel bedding, tilted
float bed = dot(p, normalize(float3(0.22, 0.35, 1.0))) * 9.0 * ds + (med.r - 0.5) * 4.0 + (big.g - 0.5) * 5.0;
float bedL = L.S(TNoise, float2(bed * 0.11, 0.21)).r;
base *= lerp(0.80, 1.2, bedL);
// close: 1..3 mm crystals
float4 cry = TRI(TNoise, 3.4 * ds, 0.61);
float cr = L.S(TNoise, ux * 6.1).a * w.x + L.S(TNoise, uy * 6.1).a * w.y + L.S(TNoise, uz * 6.1).a * w.z;
float dark = smoothstep(0.64, 0.80, cr), pale = smoothstep(0.34, 0.20, cr);
base *= 1 + (pale * 0.25 - dark * 0.25) * nearW;
// normals: scanned stone plus sharp fracture detail (whiteout blend)
float3 t[3];
float2 uvs[3] = { ux, uy, uz };
for (int i = 0; i < 3; ++i)
{
    float3 a = L.Nrm(BNormal, uvs[i] * 0.62 * ds);
    float3 b = L.Nrm(CNormal, uvs[i] * 2.3 * ds + 0.17);
    t[i] = float3((a.xy * 1.6 + b.xy * (0.45 + 0.45 * nearW)) * Relief, a.z);
}
float3 tx = float3(t[0].xy + n.zy, abs(t[0].z) * n.x);
float3 ty = float3(t[1].xy + n.xz, abs(t[1].z) * n.y);
float3 tz = float3(t[2].xy + n.xy, abs(t[2].z) * n.z);
float3 nl = normalize(tx.zyx * w.x + ty.xzy * w.y + tz.xyz * w.z);
float rough = Rough + (arm.g - armM.g) * 0.55 - pale * 0.25 * nearW + (bedL - 0.5) * 0.12;
// edges fresh and light, cavities dark
float edge = smoothstep(0.75, 0.98, Exposure + (med.r - 0.5) * 0.35);
float cav = smoothstep(0.55, 0.15, Exposure + (med.g - 0.5) * 0.3);
base = lerp(base, base * 1.6 + 0.03, edge);
base *= 1 - 0.55 * cav;
float ao = lerp(1.0, arm.r, 0.8) * (1 - 0.45 * cav);
// lichen: grey-green crusts with ragged rims on upward faces
float4 lw = TRI(TNoise, 0.85 * ds, 0.47);
float lf = TRI(TNoise, 3.1 * ds, 0.13).r;
float colony = smoothstep(0.62, 0.30, lw.b + (lf - 0.5) * 0.85);
float where = smoothstep(0.66 - Lichen * 0.55, 0.78 - Lichen * 0.4, big.g + (med.r - 0.5) * 0.4) * saturate(up.z * 2.5 - 1.2);
float lich = colony * where * step(0.001, Lichen);
float3 lcol = lerp(float3(0.035, 0.085, 0.008), float3(0.14, 0.22, 0.025), smoothstep(0.3, 0.75, cry.r));
base = lerp(base, lcol * (0.75 + 0.5 * cr), lich);
rough = lerp(rough, 0.95, lich);
// dust and soil: upper cavities and the buried foot
float3 sc = TRI(SColor, 1.3, 0.0).rgb;
float slum = L.Luma(sc) / L.Luma(L.Mean(SColor).rgb);
float top = saturate(up.z * 2.2 - 1.0 + (med.g - 0.5) * 1.4) * saturate(0.35 + cav * 1.2 + (1 - arm.r));
float foot = smoothstep(-0.45, -0.85, LP.z / 100.0 + (med.r - 0.5) * 0.5 + (cry.g - 0.5) * 0.15);
float dust = saturate((top + foot * 1.3) * Dust * 2.2) * smoothstep(0.1, 0.6, slum * 0.45 + cry.g * 0.4);
base = lerp(base, DustCol * lerp(1.0, slum, 0.85), dust);
nl = normalize(lerp(nl, n, dust * 0.5));
rough = lerp(rough, 0.95, dust);
base *= lerp(0.88, 1.12, med.r) * (1 + (PIR - 0.5) * 0.16);
// wet: darker and glossy, the water pooling in cavities first
float wet = saturate(Wet * (1.2 + cav * 0.5));
base *= lerp(1.0, 0.5, wet);
rough = lerp(rough, 0.25, wet);
#undef TRI
base = max(base, 0);
ONrm = nl;
ORough = saturate(rough);
OAO = saturate(ao);
return base;
"""


PAL = __import__("runpy").run_path(__import__("os").path.join(__import__("os").path.dirname(__import__("os").path.abspath(__file__)), "palette.py"))


def rock():
    mat = material("M_Rock", world_normal=True)
    g = Graph(mat)
    to_instance = g.node("Transform",
                         transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD,
                         transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_INSTANCE)
    g.link(g.vnormal(), to_instance, "")
    n = g.custom("M_Rock", ROCK, [
        ("LP", g.lp()), ("AxisX", g.axis_x()), ("VN", to_instance), ("WN", g.vnormal()), ("Depth", g.simple("PixelDepth")),
        ("PIR", g.simple("PerInstanceRandom")), ("Exposure", g.vc("R")),
        ("ColA", g.vector("RockColorA", tuple(1.2 * c for c in PAL["ROCK_DARK"]))), ("ColB", g.vector("RockColorB", tuple(1.05 * c for c in PAL["ROCK_LIGHT"]))),
        ("DetailScale", g.scalar("DetailScale", 1.0, 0.3, 4.0)), ("Relief", g.scalar("Relief", 1.0, 0.0, 2.0)),
        ("Rough", g.scalar("Roughness", 0.82, 0.4, 1.0)), ("Dust", g.scalar("Dust", 0.35)),
        ("DustCol", g.vector("DustColor", (0.32, 0.25, 0.17))), ("Lichen", g.scalar("Lichen", 0.2)),
        ("Wet", g.scalar("Wetness", 0.0)), ("TNoise", g.tex(PROPS + "/T_Noise")),
        ("BColor", g.tex("boulder_color")), ("BNormal", g.tex("boulder_normal")), ("BArm", g.tex("boulder_arm")),
        ("CNormal", g.tex("cliff_normal")), ("SColor", g.tex("topsoil_color"))],
        3, [("ONrm", 3), ("ORough", 1), ("OAO", 1)])
    to_world = g.node("Transform",
                      transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_INSTANCE,
                      transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    g.link((n, "ONrm"), to_world, "")
    out(n, "", MP.MP_BASE_COLOR)
    out(to_world, "", MP.MP_NORMAL)
    out(n, "ORough", MP.MP_ROUGHNESS)
    out(n, "OAO", MP.MP_AMBIENT_OCCLUSION)
    out(g.node("Constant", r=0.35), "", MP.MP_SPECULAR)
    finish(mat)


# ------------------------------------------------------------------ chain
CHAIN = LIB + r"""
float2 uv = float2(UVs.x, UVs.y * 14.0);
float4 n1 = L.S(TNoise, uv * float2(1.0, 0.35) + PIR * 3.0 + LP.xy * 0.013);
float4 n2 = L.S(TNoise, uv * 2.0 + 0.4);
float3 rc = L.S(RColor, uv).rgb;
float red = saturate((rc.r - rc.b) / max(rc.r, 0.01) * 1.5 - 0.25);
float3 sn = L.Nrm(SNormal, uv);
float srough = L.S(SArm, uv).g - L.Mean(SArm).g;
float polish = smoothstep(3.6, 4.9, abs(LP.x) + (n2.r - 0.5) * 1.2);
float t = 1 - Rust;
float rust = smoothstep(t - 0.12, t + 0.12, n1.r * 0.75 + red * 0.35 + (n2.g - 0.5) * 0.3) * (1 - 0.92 * polish) * step(0.001, Rust);
// steel: dark in the recesses, scratched and bright where it rubs
float scratch = smoothstep(0.60, 0.82, L.S(TNoise, float2(uv.x * 9.0, uv.y * 0.9)).a);
float3 steel = SteelCol * lerp(0.55, 1.15, n2.r) * (1 + srough * 0.8) * (1 + scratch * 0.45 + polish * 0.35);
steel = lerp(steel, steel * float3(0.75, 0.55, 0.4), smoothstep(t - 0.45, t, n1.r) * 0.6 * (1 - polish));
float3 rcol = RustCol * lerp(0.35, 1.9, saturate(n2.r * 0.6 + red * 0.6 - 0.1)) * (0.75 + 0.5 * n2.a);
float3 base = lerp(steel, rcol, rust);
float metal = 1 - rust;
float rough = lerp(Rough + srough * 0.6 - polish * 0.14 - scratch * 0.1 + (n2.g - 0.5) * 0.25, 0.82, rust);
float2 nx = sn.xy * 0.8 + (float2(n2.a, L.S(TNoise, uv * 2.0 + 0.77).a) - 0.5) * 1.6 * rust;
// dried mud
float d = smoothstep(1 - Dirt - 0.10, 1 - Dirt + 0.10, L.S(TNoise, uv * float2(1.0, 0.6) + 0.71 + LP.xy * 0.02).g * 0.8 + n2.a * 0.4 - polish * 0.25) * step(0.001, Dirt);
float3 sc = L.S(SColor, uv * 0.6).rgb;
float slum = L.Luma(sc) / L.Luma(L.Mean(SColor).rgb);
base = lerp(base, float3(0.16, 0.11, 0.07) * slum, d);
metal *= 1 - d;
rough = lerp(rough, 0.95, d);
float3 dn = L.Nrm(SoilN, uv * 0.6);
nx = lerp(nx, dn.xy * 1.3, d);
float3 nrm = normalize(float3(nx, 1));
ONrm = float3(nrm.y, -nrm.x, nrm.z);                                       // tube tangent runs along V
ORough = clamp(rough, 0.12, 1);
OMetal = metal;
OAO = saturate(VCB * (1 - 0.25 * (1 - n2.r) * rust));
return base;
"""


def chain():
    mat = material("M_Chain")
    g = Graph(mat)
    n = g.custom("M_Chain", CHAIN, [
        ("UVs", g.uv()), ("LP", g.lp()), ("PIR", g.simple("PerInstanceRandom")), ("VCB", g.vc("B")),
        ("SteelCol", g.vector("SteelColor", (0.42, 0.41, 0.40))), ("RustCol", g.vector("RustColor", (0.20, 0.075, 0.028))),
        ("Rust", g.scalar("Rust", 0.35)), ("Rough", g.scalar("Roughness", 0.38, 0.2, 0.9)), ("Dirt", g.scalar("Dirt", 0.3)),
        ("TNoise", g.tex(PROPS + "/T_Noise")), ("RColor", g.tex("rust_color")), ("SNormal", g.tex("steel_normal")),
        ("SArm", g.tex("steel_arm")), ("SColor", g.tex("topsoil_color")), ("SoilN", g.tex("topsoil_normal"))],
        3, [("ONrm", 3), ("ORough", 1), ("OMetal", 1), ("OAO", 1)])
    out(n, "", MP.MP_BASE_COLOR)
    out(n, "ONrm", MP.MP_NORMAL)
    out(n, "ORough", MP.MP_ROUGHNESS)
    out(n, "OMetal", MP.MP_METALLIC)
    out(n, "OAO", MP.MP_AMBIENT_OCCLUSION)
    finish(mat)


# ------------------------------------------------------------------ concrete pipes
# UVs in metres; the scan is twice as wide as high. Each section has its own tone and part of the scan.
CONCRETE = LIB + r"""
float2 uv = float2(UVs.y, UVs.x) * float2(0.30, 0.60) + float2(PIR * 7.31, PIR * 3.17);
float3 col = L.S(CColor, uv).rgb;
float4 n1 = L.S(TNoise, UVs * 0.23 + PIR * 5.0);
float4 n2 = L.S(TNoise, UVs * 1.1 + 0.37);
col *= Tint * lerp(0.86, 1.08, PIR) * lerp(0.80, 1.12, n1.r);
// Rain leaves dark streaks down the sides, earth clings to the lower half.
float side = saturate(1 - abs(VN.z));
float streak = smoothstep(0.52, 0.80, L.S(TNoise, float2(UVs.y * 1.7 + PIR, UVs.x * 0.12)).a) * side;
col *= 1 - 0.28 * streak;
float low = saturate((62.0 - LP.z) / 75.0);
float d = smoothstep(0.72, 0.98, low * 0.75 + n1.g * 0.45 + (n2.a - 0.5) * 0.35) * Dirt;
float3 soil = L.S(SColor, UVs * 0.7).rgb;
col = lerp(col, SoilCol * L.Luma(soil) / L.Luma(L.Mean(SColor).rgb), d);
float3 a = L.Nrm(CNormal, uv), b = L.Nrm(SNormal, UVs * 0.7);
float2 nx = lerp(float2(-a.y, a.x) * 1.1, b.xy * 1.2, d);
ONrm = normalize(float3(nx, 1));
ORough = clamp(lerp(L.S(CArm, uv).g * 0.35 + 0.58, 0.95, d) - streak * 0.08, 0.3, 1);
OAO = VCB;
return col;
"""


def concrete():
    mat = material("M_Concrete")
    g = Graph(mat)
    n = g.custom("M_Concrete", CONCRETE, [
        ("UVs", g.uv()), ("LP", g.lp()), ("VN", g.vnormal()), ("PIR", g.simple("PerInstanceRandom")), ("VCB", g.vc("B")),
        ("Tint", g.vector("Tint", (0.80, 0.78, 0.73))), ("SoilCol", g.vector("SoilColor", (0.17, 0.115, 0.07))),
        ("Dirt", g.scalar("Dirt", 0.85)), ("TNoise", g.tex(PROPS + "/T_Noise")),
        ("CColor", g.tex("concrete_color")), ("CNormal", g.tex("concrete_normal")), ("CArm", g.tex("concrete_arm")),
        ("SColor", g.tex("topsoil_color")), ("SNormal", g.tex("topsoil_normal"))],
        3, [("ONrm", 3), ("ORough", 1), ("OAO", 1)])
    out(n, "", MP.MP_BASE_COLOR)
    out(n, "ONrm", MP.MP_NORMAL)
    out(n, "ORough", MP.MP_ROUGHNESS)
    out(n, "OAO", MP.MP_AMBIENT_OCCLUSION)
    out(g.node("Constant", r=0.4), "", MP.MP_SPECULAR)
    finish(mat)


def main():
    if os.environ.get("TERRA_ONLY") == "concrete":
        concrete()
        return
    noise_texture()
    wind = wind_function()
    bark("M_BarkPine", False, wind)
    bark("M_BarkBirch", True, wind)
    foliage("M_Needles", wind)
    foliage("M_Leaves", wind)
    wood()
    rock()
    chain()
    concrete()
    unreal.log("TERRA_ASSETS props: done")


if __name__ != "tb_lib":   # shots.py loads this file for its helpers
    main()
