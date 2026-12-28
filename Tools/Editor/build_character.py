# Creates the eight materials of Source/TerraBruta/Character/MATERIALS.md under /Game/Terra/Character, in the
# game's stylised look: clean colour, soft variation, readable wear. Idempotent. Run like build_props.py
# (needs a renderer, one at a time, Tools/gpu_lock.ps1).
import os
import runpy

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
lib = runpy.run_path(os.path.join(HERE, "build_props.py"), run_name="tb_lib")
MEL, MP, Graph, material, out, finish = (lib[k] for k in ("MEL", "MP", "Graph", "material", "out", "finish"))
DEST = "/Game/Terra/Character"
SM = unreal.MaterialShadingModel

# UV0 in metres; VR dirt exposure, VG faces up, VB cavity (1 open), VA wear or redness.
# F(k): noise with about k features per metre. N(k): slope of the same noise.
HEAD = lib["LIB"] + r"""
#define F(k) L.S(TNoise, UVs * ((k) / 6.0))
#define N(k) (float2(L.S(TNoise, UVs * ((k) / 6.0) + float2(0.004, 0)).r, L.S(TNoise, UVs * ((k) / 6.0) + float2(0, 0.004)).r) - L.S(TNoise, UVs * ((k) / 6.0)).r)
float closeW = 1 - smoothstep(120, 260, Depth), midW = 1 - smoothstep(500, 900, Depth);
float3 col = Color;
float2 nxy = 0;
float rough = 0.6, metal = 0, spec = 0.4;
float porosity = 1;
float3 extra = 0;
float cust = 0;
"""

# mud, dry dust, water, occlusion: common to every section except eye and lens
TAIL = r"""
float grain = F(45).g * 0.65 + F(140).r * 0.35;
float mud = saturate((Dirt * VR * (1.4 - VB) * 1.5 - grain + 0.12) * 4) * saturate(Dirt * 10) * saturate(VR * 20);
float dust = Dirt * VG * 0.35;
col = lerp(col, float3(0.25, 0.19, 0.12), dust);
col = lerp(col, float3(0.085, 0.052, 0.028) * lerp(0.75, 1.3, F(90).g), mud);
rough = lerp(rough, 0.95, mud);
metal *= 1 - mud;
extra *= 1 - mud;
cust *= 1 - mud;
nxy = lerp(nxy, N(70) * 6.0, mud);
col *= 1 - 0.45 * Wetness * porosity;
rough = lerp(rough, 0.12, saturate(Wetness * (0.6 + 0.4 * VG)));
col *= lerp(0.6, 1.0, VB);
ONrm = normalize(float3(nxy, 1));
ORough = saturate(rough);
OMetal = saturate(metal);
OSpec = spec;
OAO = lerp(0.35, 1.0, VB);
OExtra = extra;
OCust = cust;
return col;
"""

SKIN = r"""
// Stylised: smooth, warm gradients. No blotches, freckles or pore grain that reads as stains.
float red = VA;
// very light tones are held back, or the sun bleaches them
col *= lerp(float3(1, 1, 1), float3(0.82, 0.76, 0.74), smoothstep(0.28, 0.62, dot(col, float3(0.3, 0.6, 0.1))));
col = lerp(col, col * float3(1.06, 0.93, 0.91), saturate(red * 0.5));
col = lerp(col, col * float3(1.02, 0.95, 0.94), (1 - VB) * 0.3);
col *= 1 + (F(5).r - 0.5) * 0.03;
rough = lerp(0.60, 0.50, red);
spec = 0.3; porosity = 0.3;
float stubble = saturate(-UV1.x);
col = lerp(col, StubbleColor, stubble * lerp(0.62, smoothstep(0.25, 0.75, F(420).a) * 1.2, closeW));
rough = lerp(rough, 0.7, stubble);
nxy = N(260) * 0.35 * closeW;
// lips, the line between them and nails
float seam = step(1.5, UV1.x);   // "line" is reserved in HLSL
float lip = saturate(UV1.x) * (1 - seam), nail = saturate(UV1.y);
col = lerp(col, LipColor, lip);
col = lerp(col, LipColor * 0.58, seam);
rough = lerp(rough, 0.48, lip);
col = lerp(col, float3(0.45, 0.22, 0.20), nail * 0.3);
rough = lerp(rough, 0.2, nail);
nxy *= (1 - nail) * (1 - lip);
col = lerp(col, col * 0.4, nail * smoothstep(0.2, 0.4, Dirt) * smoothstep(0.6, 0.8, F(200).r));
extra = col * float3(0.30, 0.19, 0.13);      // light bleeding through, gently: thin parts must not glow
cust = 0.3;
"""

HAIR = r"""
// Stylised: solid combed locks with soft stripes and a warm sheen. UV2.x: 2..3 lock, 4 and more brows and lashes.
float lock = step(1.5, UV2.x) * step(UV2.x, 3.5);
float fine = step(3.5, UV2.x);
float rnd = saturate(UV2.x - 2);
float streak = L.S(TNoise, float2(UVs.x * 38.0, UVs.y * 2.0)).g;
col *= lerp(1.0, lerp(0.82, 1.22, streak), midW * (1 - fine));
col *= lerp(1.0, lerp(0.85, 1.12, saturate(UVs.y / 0.10)) * (0.9 + 0.2 * rnd), lock);
col *= 1 - 0.25 * fine;
nxy = float2((L.S(TNoise, float2(UVs.x * 120.0 + 0.008, UVs.y * 5.0)).r - L.S(TNoise, float2(UVs.x * 120.0, UVs.y * 5.0)).r) * 3.0 * closeW * (1 - fine), 0);
rough = 0.5 + (streak - 0.5) * 0.2;
spec = 0.3; porosity = 0.6;
"""

FABRIC = r"""
col = UV3.x < 0.5 ? Color : (UV3.x < 1.5 ? Color1 : Color2);
float blue = step(col.r * 1.3, col.b);
col *= 1 + (F(3).r - 0.5) * 0.16;
// twill: diagonal for denim, straight weave otherwise
float2 q = lerp(UVs, float2(UVs.x + UVs.y, UVs.x - UVs.y) * 0.707, blue) * 450.0 * 6.2832;
float weaveW = closeW * 0.8 + 0.2 * midW * (1 - closeW);
float w = sin(q.x) * sin(q.y * (1 - 0.6 * blue));
col *= 1 + w * 0.12 * closeW;
col = lerp(col, col * 1.7 + 0.015, blue * smoothstep(0.55, 0.75, F(700).a) * 0.5 * weaveW);
nxy = float2(cos(q.x) * sin(q.y), sin(q.x) * cos(q.y)) * 0.35 * closeW + N(25) * 2.5 * midW;
float wear = VA * smoothstep(0.25, 0.7, F(35).g + VA * 0.4);
col = lerp(col, lerp(col, dot(col, float3(0.3, 0.6, 0.1)).xxx, 0.35) * 1.25 + 0.01, wear);
col = lerp(col, col * 2.0 + 0.03, smoothstep(0.6, 0.8, VA) * smoothstep(0.7, 0.85, L.S(TNoise, float2(UVs.x * 40.0, UVs.y * 7.0)).a) * closeW);
col *= 1 - 0.35 * (1 - VB) * smoothstep(0.35, 0.7, F(20).r);
rough = 0.9; spec = 0.25;
extra = col * 1.6 + 0.02;     // fuzz at grazing angles
cust = 0.6;
"""

LEATHER = r"""
col = UV3.x < 0.5 ? Color : (UV3.x < 1.5 ? Color1 : Color2);
porosity = 0.5;
rough = 0.62 + (F(30).g - 0.5) * 0.15;
col *= 1 + (F(9).r - 0.5) * 0.16;
nxy = N(60) * 3.0 * midW + N(400) * 2.0 * closeW;
float wear = saturate(VA * 1.3 * smoothstep(0.3, 0.65, F(28).r + VA * 0.3));
col = lerp(col, col * 1.6 + 0.02, wear);
rough = lerp(rough, 0.8, wear);
float scr = smoothstep(0.78, 0.9, L.S(TNoise, float2(UVs.x * 9.0 + UVs.y * 3.0, UVs.y * 90.0)).a) * closeW * (0.3 + VA);
col = lerp(col, col * 1.8 + 0.03, scr * 0.5);
rough = lerp(rough, 0.4, (1 - VB) * 0.5);
"""

PLASTIC = r"""
porosity = 0;
spec = 0.5;
float fade = smoothstep(0.45, 0.75, F(5).r) * (0.3 + 0.7 * VG);
col = lerp(col, col * 1.18 + 0.012, fade);
float scuff = smoothstep(0.6, 0.75, F(16).g);
rough = lerp(0.25, 0.45, max(scuff, fade * 0.6));
nxy = N(250) * 0.6 * closeW;
col = lerp(col, col * 1.4 + 0.02, smoothstep(0.82, 0.92, L.S(TNoise, float2(UVs.x * 60.0 - UVs.y * 20.0, UVs.y * 4.0)).a) * closeW * 0.6);
col = lerp(col, float3(0.17, 0.11, 0.06), (1 - VB) * 0.35);
col = lerp(col, float3(0.085, 0.052, 0.028), smoothstep(0.55, 0.62, F(14).r * 0.7 + F(45).g * 0.3) * saturate(Dirt * 1.5 - 0.3));
cust = 1 - saturate(scuff * 0.6 + Dirt * 0.6);
"""

REFLECTIVE = r"""
porosity = 0;
metal = 0.6; rough = 0.35;
rough += (F(900).a - 0.5) * 0.35 * closeW;
nxy = N(30) * 1.5 * midW;
col *= 1 - 0.5 * smoothstep(0.55, 0.75, VA) * smoothstep(0.75, 0.9, F(120).b) * closeW;
extra = col * 0.08 * (1 - saturate(Dirt * VR * 1.5));
"""

EYE = lib["LIB"] + r"""
// One ball per eye, everything painted: white, dark ringed iris, pupil and two catch lights. 1 UV = 25 mm.
float2 c = (UVs - 0.5) * 25.0;                 // millimetres, y down
float r = length(c), a = atan2(c.y, c.x);
float3 col = Color;
col = lerp(col, col * float3(0.82, 0.68, 0.66), smoothstep(7.5, 13.0, r));
col *= lerp(0.62, 1.0, smoothstep(-7.0, -1.5, c.y));                       // shade of the upper lid
float fib = L.S(TNoise, float2(a * 3.0 / 6.2832, r * 0.05)).r;
float3 iris = IrisColor * lerp(0.75, 1.5, fib) * lerp(0.7, 2.1, smoothstep(-3.0, 6.0, c.y)) + IrisColor * 0.15;
iris = lerp(iris, IrisColor * 0.18, smoothstep(5.1, 6.4, r));              // limbal ring
col = lerp(col, iris, 1 - smoothstep(6.3, 6.7, r));
col = lerp(col, float3(0.004, 0.003, 0.003), 1 - smoothstep(2.7, 3.1, r));
float shine = 1 - smoothstep(1.15, 1.55, length(c - float2(2.3, -2.4)));
shine = max(shine, 0.6 * (1 - smoothstep(0.45, 0.75, length(c - float2(-2.4, 2.0)))));
col = lerp(col, 1.0, shine);
OGlow = shine * 0.9 + col * 0.03;
ORough = 0.08;
return col;
"""

LENS = lib["LIB"] + r"""
float fres = pow(1 - saturate(dot(normalize(WN), normalize(CamV))), 2);
float3 irid = lerp(float3(0.9, 0.35, 0.05), float3(0.05, 0.25, 0.9), smoothstep(0.15, 0.7, fres));
float3 col = lerp(Color, irid, 0.25 + 0.6 * fres);
float2 uv = UVs * 10.0;
float4 n = L.S(TNoise, uv);
float spot = smoothstep(0.22, 0.1, n.b) * step(1 - Dirt * 0.8, n.g);
float bead = smoothstep(0.3, 0.14, L.S(TNoise, UVs * 25.0).b) * step(1 - Wetness * 0.7, L.S(TNoise, UVs * 7.0).r);
col = lerp(col, float3(0.085, 0.052, 0.028), spot);
ONrm = normalize(float3((n.rg - 0.5) * bead * 2.0, 1));
ORough = lerp(0.05, 0.9, spot);
OMetal = 0.7 * (1 - spot);
return col;
"""


def base_material(name, shading=None):
    mat = material(name, folder=DEST)
    mat.set_editor_property("used_with_instanced_static_meshes", False)
    if shading is not None:
        mat.set_editor_property("shading_model", shading)
    return mat


def layered(name, body, shading=None, extra_pin=None, cust_pin=None, inputs_extra=(), slots=False):
    mat = base_material(name, shading)
    g = Graph(mat)
    inputs = [("UVs", g.uv()), ("Depth", g.simple("PixelDepth")),
              ("VR", g.vc("R")), ("VG", g.vc("G")), ("VB", g.vc("B")), ("VA", g.vc("A")),
              ("Color", g.vector("Color", (0.3, 0.3, 0.3))), ("Dirt", g.scalar("Dirt", 0.0)),
              ("Wetness", g.scalar("Wetness", 0.0)), ("TNoise", g.tex(DEST + "/T_Noise"))]
    inputs += [(pin, make(g)) for pin, make in inputs_extra]
    if slots:     # sections merged by material: UV3.x picks Color, Color1 or Color2
        inputs += [("UV3", g.node("TextureCoordinate", coordinate_index=3)),
                   ("Color1", g.vector("Color1", (0.1, 0.15, 0.3))), ("Color2", g.vector("Color2", (0.1, 0.1, 0.1)))]
    n = g.custom(name, HEAD + body + TAIL, inputs, 3,
                 [("ONrm", 3), ("ORough", 1), ("OMetal", 1), ("OSpec", 1), ("OAO", 1), ("OExtra", 3), ("OCust", 1)])
    out(n, "", MP.MP_BASE_COLOR)
    out(n, "ONrm", MP.MP_NORMAL)
    out(n, "ORough", MP.MP_ROUGHNESS)
    out(n, "OMetal", MP.MP_METALLIC)
    out(n, "OSpec", MP.MP_SPECULAR)
    out(n, "OAO", MP.MP_AMBIENT_OCCLUSION)
    if extra_pin is not None:
        out(n, "OExtra", extra_pin)
    if cust_pin is not None:
        out(n, "OCust", cust_pin)
    return mat, g


def eye():
    mat = base_material("M_TC_Eye", SM.MSM_CLEAR_COAT)
    g = Graph(mat)
    n = g.custom("eye", EYE, [("UVs", g.uv()), ("Color", g.vector("Color", (0.72, 0.70, 0.68))),
                              ("IrisColor", g.vector("IrisColor", (0.07, 0.2, 0.45))),
                              ("TNoise", g.tex(DEST + "/T_Noise"))], 3, [("ORough", 1), ("OGlow", 3)])
    out(n, "", MP.MP_BASE_COLOR)
    out(n, "ORough", MP.MP_ROUGHNESS)
    out(n, "OGlow", MP.MP_EMISSIVE_COLOR)
    out(g.node("Constant", r=0.5), "", MP.MP_SPECULAR)
    out(g.node("Constant", r=1.0), "", MP.MP_CUSTOM_DATA0)
    out(g.node("Constant", r=0.04), "", MP.MP_CUSTOM_DATA1)
    finish(mat)


def lens():
    mat = base_material("M_TC_Lens")
    g = Graph(mat)
    n = g.custom("lens", LENS, [("UVs", g.uv()), ("WN", g.vnormal()), ("CamV", g.simple("CameraVectorWS")),
                                ("Color", g.vector("Color", (0.02, 0.03, 0.04))), ("Dirt", g.scalar("Dirt", 0.0)),
                                ("Wetness", g.scalar("Wetness", 0.0)), ("TNoise", g.tex(DEST + "/T_Noise"))],
                 3, [("ONrm", 3), ("ORough", 1), ("OMetal", 1)])
    out(n, "", MP.MP_BASE_COLOR)
    out(n, "ONrm", MP.MP_NORMAL)
    out(n, "ORough", MP.MP_ROUGHNESS)
    out(n, "OMetal", MP.MP_METALLIC)
    finish(mat)


def main():
    lib["noise_texture"](DEST)
    uv = lambda i: (lambda g: g.node("TextureCoordinate", coordinate_index=i))
    mat, g = layered("M_TC_Skin", SKIN, SM.MSM_SUBSURFACE, MP.MP_SUBSURFACE_COLOR, MP.MP_OPACITY,
                     [("UV1", uv(1)), ("UV2", uv(2)),
                      ("LipColor", lambda g: g.vector("LipColor", (0.45, 0.18, 0.16))),
                      ("StubbleColor", lambda g: g.vector("StubbleColor", (0.2, 0.12, 0.08)))])
    finish(mat)
    finish(layered("M_TC_Hair", HAIR, inputs_extra=[("UV2", uv(2))])[0])
    finish(layered("M_TC_Fabric", FABRIC, SM.MSM_CLOTH, MP.MP_SUBSURFACE_COLOR, MP.MP_CUSTOM_DATA0, slots=True)[0])
    finish(layered("M_TC_Leather", LEATHER, slots=True)[0])
    mat, g = layered("M_TC_Plastic", PLASTIC, SM.MSM_CLEAR_COAT, cust_pin=MP.MP_CUSTOM_DATA0)
    out(g.node("Constant", r=0.1), "", MP.MP_CUSTOM_DATA1)
    finish(mat)
    finish(layered("M_TC_Reflective", REFLECTIVE, extra_pin=MP.MP_EMISSIVE_COLOR)[0])
    eye()
    lens()
    unreal.log("TERRA_ASSETS character: done")


if __name__ != "tb_lib":
    main()
