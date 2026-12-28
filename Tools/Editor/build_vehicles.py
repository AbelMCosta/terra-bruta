# Creates the twelve materials of Source/TerraBruta/Vehicles/MATERIALS.md under /Game/Terra/Vehicles.
# Needs /Game/Terra/Tex (tex_import.py). Idempotent. Run (needs a renderer, one at a time, Tools/gpu_lock.ps1):
# UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this> -unattended -nosplash -RenderOffscreen -AllowCommandletRendering
import os
import runpy

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
lib = runpy.run_path(os.path.join(HERE, "build_props.py"), run_name="tb_lib")
MEL, MP, Graph, material, out, finish = (lib[k] for k in ("MEL", "MP", "Graph", "material", "out", "finish"))
DEST = "/Game/Terra/Vehicles"
PAL = runpy.run_path(os.path.join(HERE, "palette.py"))

# ------------------------------------------------------------------ shared code
# UV0 is in metres. R edge wear, G dirtiness, B occlusion, A random per part.
HEAD = lib["LIB"] + r"""
float2 uv = UVs + float2(VA * 3.17, VA * 7.93);
float nearW = 1 - smoothstep(600, 1000, Depth);
float4 n60 = L.S(TNoise, uv / 0.62);                 // ~15 cm features
float4 n8 = L.S(TNoise, uv / 0.085 + 0.37);          // ~2 cm
float4 n3 = L.S(TNoise, uv / 0.4 + 0.71);            // .a: 3 mm grain
float up = saturate(WN.z);
float3 col = 0.1;
float2 nxy = 0;
float rough = 0.5, metal = 0, ao = VB;
"""

# dried earth thrown up from below, fine dust, water
TAIL = r"""
float mud = saturate((Dirt * 1.6 - 1 + VG * 1.2 + (n60.r - 0.5) * 0.9 + (n8.g - 0.5) * 0.15) * 3);
// run-off streaks down the sides (component space, so they do not swim)
float streak = L.S(TNoise, float2((LP.x + LP.y) / 90.0, LP.z / 700.0)).a;
mud = max(mud, smoothstep(0.62, 0.8, streak) * saturate(Dirt * 1.4 - 0.25) * saturate(VG * 2.5) * (1 - up) * 0.8);
float dust = saturate(VG * 0.3 + up * (0.12 + Dirt * 0.45)) * smoothstep(0.25, 0.75, n60.g + (n8.r - 0.5) * 0.5);
float3 earth = VEH_DIRT;
float3 sc = L.S(SColor, uv / 0.33).rgb;
float slum = L.Luma(sc) / max(L.Luma(L.Mean(SColor).rgb), 0.01);
col = lerp(col, earth * 1.5, dust * 0.65 * DustK);
rough = lerp(rough, 0.85, dust * DustK);
float3 mc = earth * lerp(0.6, 1.4, n60.g) * lerp(1.0, slum, 0.8) * (1 - 0.45 * Wet);
float2 mn = L.Nrm(SNormal, uv / 0.33).xy * 1.3;
col = lerp(col, mc, mud);
rough = lerp(rough, lerp(0.95, 0.35, Wet), mud);
metal *= (1 - mud) * (1 - dust * 0.6 * DustK);
nxy = lerp(nxy, mn, mud);
// water: darker porous dirt, glossy surfaces with beads
[branch] if (Wet > 0.01)
{
    float4 d = L.S(TNoise, uv / 0.19 + 0.13);
    float bead = smoothstep(0.34, 0.18, d.b) * step(1 - Wet * 0.6, d.g) * (1 - mud) * nearW;
    nxy += (d.rg - 0.5) * bead * 2.5;
    rough = lerp(rough, min(rough, 0.22), Wet * (1 - mud));
    rough = lerp(rough, 0.05, bead);
}
col *= lerp(0.6, 1.0, ao) * (1 + (VA - 0.5) * 0.08);
rough = saturate(rough + (VA - 0.5) * 0.1);
ONrm = normalize(float3(nxy, 1));
ORough = max(rough, 0.04);
OMetal = saturate(metal);
OAO = saturate(ao);
OMud = mud;
return col;
"""

PAINT = r"""
float big = L.S(TNoise, uv / 2.9).r;
float fade = smoothstep(0.5, 0.72, n60.b * 0.4 + big * 0.8) * (0.35 + 0.65 * up);
col = lerp(Paint, lerp(Paint, L.Luma(Paint).xxx, 0.2) * 1.18 + 0.012, fade);
col *= 0.95 + 0.1 * big;
rough = 0.3 + fade * 0.2;
nxy = L.Nrm(PNormal, uv / 1.4).xy * 0.25;                       // soft dents only
// chips in blotches on edges and corners: primer rim, then bare steel with light rust
float wear = VR + (n60.r - 0.5) * 0.9 + (n8.g - 0.5) * 0.25;
float primer = smoothstep(0.62, 0.66, wear);
float bare = smoothstep(0.72, 0.76, wear);
col = lerp(col, col * 1.35 + 0.02, smoothstep(0.5, 0.95, VR) * (1 - primer));   // light caught on the edges
float3 rc = L.S(RColor, uv / 0.55).rgb;
float rusty = saturate((rc.r - rc.b) / max(rc.r, 0.01) * 1.4 - 0.2 + (n60.b - 0.5) * 0.8);
float3 steel = lerp(float3(0.30, 0.29, 0.275), float3(0.14, 0.055, 0.022), rusty);
col = lerp(col, float3(0.17, 0.17, 0.165), primer);
col = lerp(col, steel, bare);
metal = bare * (1 - rusty);
rough = lerp(rough, 0.6, primer);
rough = lerp(rough, lerp(0.34, 0.75, rusty), bare);
nxy += float2(ddx(primer), ddy(primer)) * -0.6;
float cc = (1 - primer) * (1 - fade * 0.8);
OCoat = cc * saturate(1 - 1.5 * max(Dirt * 0.7, VG * 0.6));
"""

FRAME = r"""
col = 0.035 * lerp(0.85, 1.2, n60.g) * (1 + VR * 1.6);
rough = 0.55 + (n8.r - 0.5) * 0.18;
nxy = L.Nrm(PNormal, uv / 0.7).xy * 0.6 + (float2(n3.a, n8.a) - 0.5) * 0.12 * nearW;
float spot = smoothstep(0.72, 0.84, n8.g * 0.35 + n60.r * 0.7 + VR * 0.25 - 0.1);
float3 rc = L.S(RColor, uv / 0.55).rgb;
col = lerp(col, float3(0.085, 0.042, 0.022) * lerp(0.7, 1.1, rc.r), spot * 0.75);
rough = lerp(rough, 0.8, spot);
float edge = smoothstep(0.55, 0.8, VR + (n8.r - 0.5) * 0.6);
col = lerp(col, 0.16, edge * 0.7); metal = edge * 0.6; rough = lerp(rough, 0.38, edge);
float oil = smoothstep(0.55, 0.2, VB + (n60.r - 0.5) * 0.6);
col *= 1 - 0.6 * oil; rough = lerp(rough, 0.18, oil);
"""

STEEL = r"""
float3 sn = L.Nrm(SteelN, uv / 0.6);
float srough = L.S(SteelArm, uv / 0.6).g - L.Mean(SteelArm).g;
float polish = smoothstep(0.25, 0.75, VR + (n60.r - 0.5) * 0.5);
float scratch = L.S(TNoise, float2(uv.x * 1.4, uv.y * 34.0) + 0.17).a;
float3 rc = L.S(RColor, uv / 0.7).rgb;
float red = saturate((rc.r - rc.b) / max(rc.r, 0.01) * 1.5 - 0.25);
float oxid = saturate(smoothstep(0.35, 0.75, (1 - VB) * 0.8 + n60.g * 0.55 + red * 0.3 - 0.1) * (1 - polish * 0.95));
float3 bright = float3(0.46, 0.45, 0.43) * lerp(0.6, 1.15, n60.b * 0.5 + 0.4) * (1 + (scratch - 0.5) * 0.2 * nearW);
float3 dull = float3(0.19, 0.17, 0.15) * lerp(0.75, 1.2, n8.r);
col = lerp(dull, bright, polish);
col = lerp(col, lerp(float3(0.09, 0.04, 0.018), float3(0.22, 0.10, 0.035), n3.a * red + n8.g * 0.3), oxid);
metal = lerp(1.0, 0.2, oxid);
rough = lerp(lerp(0.48, 0.22, polish) + srough * 0.5 + (scratch - 0.5) * 0.3 * polish, 0.75, oxid);
nxy = sn.xy * 0.6 + float2(0, (L.S(TNoise, float2(uv.x * 1.4, uv.y * 34.0) + float2(0.17, 0.008)).a - scratch) * 1.6 * polish * nearW);
nxy += (float2(n3.a, n8.a) - 0.5) * 0.5 * oxid;
"""

RUBBER = r"""
float3 rb = L.S(RubC, uv / 0.5).rgb;
float lum = L.Luma(rb) / max(L.Luma(L.Mean(RubC).rgb), 0.01);
col = 0.022 * lerp(1.0, lum, 0.8) * lerp(0.8, 1.25, n60.r);
rough = 0.8 + (n8.r - 0.5) * 0.15;
nxy = L.Nrm(RubN, uv / 0.5).xy * 0.7;
float crack = smoothstep(0.72, 0.9, L.S(TNoise, uv / 0.22 + n8.rg * 0.05).b) * smoothstep(0.45, 0.65, n60.g) * nearW;
col *= 1 - 0.3 * crack;
float groove = smoothstep(0.8, 0.35, VB + (n8.g - 0.5) * 0.4);
col = lerp(col, float3(0.20, 0.15, 0.095), groove * saturate(0.3 + Dirt) * 0.8);
col = lerp(col, col * 2.4, VR * 0.5);                                        // scuffed, greyer edges
rough = lerp(rough, 0.25, Wet);
"""

INTERIOR = r"""
col = 0.05 * lerp(0.85, 1.2, n60.g);
rough = 0.6 + (n8.r - 0.5) * 0.15;
nxy = L.Nrm(RubN, uv / 0.16).xy * 0.7 * nearW;
float shine = smoothstep(0.4, 0.9, VR + (n60.r - 0.5) * 0.4);                 // polished by hands and boots
col = lerp(col, col * 1.6, shine); rough = lerp(rough, 0.35, shine);
"""

CHROME = r"""
float s0 = L.S(TNoise, float2(uv.x * 2.0, uv.y * 55.0)).a, s1 = L.S(TNoise, float2(uv.x * 2.0, uv.y * 55.0 + 0.007)).a;
col = float3(0.62, 0.62, 0.64) * (1 + (s0 - 0.5) * 0.18 * nearW);
metal = 1;
float oil = smoothstep(0.45, 0.75, n60.r);
rough = 0.07 + (s0 - 0.5) * 0.06 + oil * 0.05;
col *= lerp(float3(1, 1, 1), float3(0.86, 0.80, 0.68), oil * 0.6);
nxy = float2(0, (s1 - s0) * 0.25 * nearW);
"""


def vehicle(name, body, textures, params, dirt_scale="Dirt", dust="1.0", coat=False):
    mat = material(name, folder=DEST)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    if coat:
        mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_CLEAR_COAT)
    g = Graph(mat)
    inputs = [("UVs", g.uv()), ("Depth", g.simple("PixelDepth")), ("WN", g.vnormal()), ("LP", g.lp()),
              ("VR", g.vc("R")), ("VG", g.vc("G")), ("VB", g.vc("B")), ("VA", g.vc("A")),
              ("Dirt", g.scalar("Dirt", 0.0)), ("Wet", g.scalar("Wetness" if False else "Wet", 0.0)),
              ("TNoise", g.tex(DEST + "/T_Noise")), ("SColor", g.tex("topsoil_color")),
              ("SNormal", g.tex("topsoil_normal"))]
    inputs += [(pin, g.tex(asset)) for pin, asset in textures] + [(pin, make(g)) for pin, make in params]
    pre = "#define VEH_DIRT float3(%f, %f, %f)\n" % PAL["VEH_DIRT"] + "float DustK = %s;\n" % dust
    code = HEAD + pre + body + TAIL.replace("Dirt * 1.6", "%s * 1.6" % dirt_scale)
    extra = [("ONrm", 3), ("ORough", 1), ("OMetal", 1), ("OAO", 1), ("OMud", 1)] + ([("OCoat", 1)] if coat else [])
    if coat:
        code = code.replace("OMud = mud;", "OMud = mud;\nOCoat *= (1 - mud) * (1 - dust);")
    n = g.custom(name, code, inputs, 3, extra)
    out(n, "", MP.MP_BASE_COLOR)
    out(n, "ONrm", MP.MP_NORMAL)
    out(n, "ORough", MP.MP_ROUGHNESS)
    out(n, "OMetal", MP.MP_METALLIC)
    out(n, "OAO", MP.MP_AMBIENT_OCCLUSION)
    if coat:
        out(n, "OCoat", MP.MP_CUSTOM_DATA0)
        out(g.node("Constant", r=0.08), "", MP.MP_CUSTOM_DATA1)
    finish(mat)


# ------------------------------------------------------------------ glass, lamps, soil, smoke
GLASS = lib["LIB"] + r"""
float2 uv = UVs;
float4 n = L.S(TNoise, uv / 0.62), nf = L.S(TNoise, uv / 0.11 + 0.3);
float fres = pow(1 - saturate(abs(dot(normalize(WN), normalize(CamV)))), 4);
float dust = saturate((VG * 1.3 + Dirt * 0.9 - 0.35 + (n.r - 0.5) * 0.9 + (nf.a - 0.5) * 0.5) * 1.3);
float2 nxy = (n.rg - 0.5) * 0.02;
float op = 0.18 + fres * 0.5;
float3 col = float3(0.012, 0.028, 0.022);
col = lerp(col, float3(0.16, 0.115, 0.075), dust);
op = lerp(op, 0.85, dust * dust);
float rough = lerp(0.03, 0.7, dust);
[branch] if (Wet > 0.01)
{
    float4 d = L.S(TNoise, uv / 0.21);
    float drop = smoothstep(0.34, 0.14, d.b) * step(1 - Wet * 0.7, d.g);
    nxy += (d.rg - 0.5) * drop * 3.0;
    op = max(op, drop * 0.45);
    rough = lerp(rough, 0.02, drop);
}
ONrm = normalize(float3(nxy, 1));
ORough = rough;
OOpac = saturate(op);
return col;
"""

LAMP = lib["LIB"] + r"""
float2 q = frac(UVs / 0.008) - 0.5;                            // 8 mm prisms
float3 n = normalize(float3(q * 1.1, 1));
float4 nz = L.S(TNoise, UVs / 0.3);
float dirt = saturate((Dirt * 1.6 - 1 + VG * 1.2 + (nz.r - 0.5) * 0.8) * 3);
float3 col = Base * (0.85 + 0.3 * (1 - dot(q, q) * 2));
OEmis = Base * Glow * Power * (1.2 - dot(q, q) * 2.5) * (1 - dirt * 0.85);
ONrm = normalize(lerp(n, float3(nz.rg - 0.5, 1), dirt));
ORough = lerp(0.07, 0.9, dirt) * (1 - Wet * 0.5);
return lerp(col, float3(0.16, 0.11, 0.07) * (1 - 0.45 * Wet), dirt) * lerp(0.6, 1.0, VB);
"""

SOIL = lib["LIB"] + r"""
float2 uv = UVs;
float4 a = L.S(TNoise, uv / 0.55), b = L.S(TNoise, uv / 0.16 + 0.4);
float3 sc = L.S(SColor, uv / 0.5).rgb;
float lum = L.Luma(sc) / max(L.Luma(L.Mean(SColor).rgb), 0.01);
float lump = smoothstep(0.75, 0.25, b.b);                      // clods of a few cm
float m = saturate(VAlpha);
float3 col = VCol * lerp(1.0, lum, 0.9) * lerp(0.65, 1.25, a.r) * lerp(0.6, 1.15, lump) * (1 - 0.5 * m);
col *= 1 - 0.45 * Wet;
float3 n = L.Nrm(SNormal, uv / 0.5);
ONrm = normalize(float3(n.xy * 1.6 + (b.rg - 0.5) * 1.4 + (a.gr - 0.5) * 0.8, n.z));
ORough = lerp(0.95, 0.4, max(m, Wet));
OAO = saturate(0.45 + 0.65 * lump);
return col;
"""

SOIL_WPO = r"""
float3 a = LP * 0.23, b = LP * 0.61;
float h = sin(a.x + sin(a.y)) * sin(a.z + sin(a.x + 1.3)) + 0.6 * sin(b.y + sin(b.z)) * sin(b.x + sin(b.y));
return N * h * 1.25;
"""

SMOKE = lib["LIB"] + r"""
float2 c = UVs - 0.5;
float2 w = L.S(TNoise, UVs * 0.7 + float2(Time * 0.07, -Time * 0.11)).rg - 0.5;
float n = L.S(TNoise, UVs * 1.4 + w * 0.5 - float2(0, Time * 0.19)).r;
float r = length(c + w * 0.2) * 2;
float fall = saturate(1 - r) * saturate((0.5 - max(abs(c.x), abs(c.y))) * 8);
OOpac = saturate(VAlpha * fall * fall * lerp(0.2, 2.2, smoothstep(0.3, 0.75, n)));
return VCol * lerp(0.75, 1.2, n);
"""


def glass():
    mat = material("M_VehGlass", folder=DEST)
    mat.set_editor_property("used_with_instanced_static_meshes", False)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    g = Graph(mat)
    n = g.custom("glass", GLASS, [
        ("UVs", g.uv()), ("WN", g.vnormal()), ("CamV", g.simple("CameraVectorWS")), ("VG", g.vc("G")),
        ("Dirt", g.scalar("Dirt", 0.0)), ("Wet", g.scalar("Wet", 0.0)), ("TNoise", g.tex(DEST + "/T_Noise"))],
        3, [("ONrm", 3), ("ORough", 1), ("OOpac", 1)])
    out(n, "", MP.MP_BASE_COLOR)
    out(n, "ONrm", MP.MP_NORMAL)
    out(n, "ORough", MP.MP_ROUGHNESS)
    out(n, "OOpac", MP.MP_OPACITY)
    out(g.node("Constant", r=0.5), "", MP.MP_SPECULAR)
    finish(mat)


def lamp(name, base, power):
    mat = material(name, folder=DEST)
    mat.set_editor_property("used_with_instanced_static_meshes", False)
    g = Graph(mat)
    n = g.custom(name, LAMP, [
        ("UVs", g.uv()), ("VG", g.vc("G")), ("VB", g.vc("B")), ("Base", g.const3(*base)),
        ("Power", g.node("Constant", r=power)), ("Glow", g.scalar("Glow", 0.0)),
        ("Dirt", g.scalar("Dirt", 0.0)), ("Wet", g.scalar("Wet", 0.0)), ("TNoise", g.tex(DEST + "/T_Noise"))],
        3, [("OEmis", 3), ("ONrm", 3), ("ORough", 1)])
    out(n, "", MP.MP_BASE_COLOR)
    out(n, "ONrm", MP.MP_NORMAL)
    out(n, "ORough", MP.MP_ROUGHNESS)
    out(n, "OEmis", MP.MP_EMISSIVE_COLOR)
    finish(mat)


def soil():
    mat = material("M_VehSoil", folder=DEST)
    mat.set_editor_property("used_with_instanced_static_meshes", False)
    mat.set_editor_property("two_sided", True)
    g = Graph(mat)
    n = g.custom("soil", SOIL, [
        ("UVs", g.uv()), ("VCol", (g.vc("R")[0], "")), ("VAlpha", g.vc("A")), ("Wet", g.scalar("Wet", 0.0)),
        ("TNoise", g.tex(DEST + "/T_Noise")), ("SColor", g.tex("topsoil_color")), ("SNormal", g.tex("topsoil_normal"))],
        3, [("ONrm", 3), ("ORough", 1), ("OAO", 1)])
    out(n, "", MP.MP_BASE_COLOR)
    out(n, "ONrm", MP.MP_NORMAL)
    out(n, "ORough", MP.MP_ROUGHNESS)
    out(n, "OAO", MP.MP_AMBIENT_OCCLUSION)
    wpo = g.custom("lumps", SOIL_WPO, [("LP", g.lp()), ("N", g.vnormal())])
    out(wpo, "", MP.MP_WORLD_POSITION_OFFSET)
    out(g.node("Constant", r=0.25), "", MP.MP_SPECULAR)
    finish(mat)


def smoke():
    mat = material("M_VehSmoke", folder=DEST)
    mat.set_editor_property("used_with_instanced_static_meshes", False)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    g = Graph(mat)
    n = g.custom("smoke", SMOKE, [
        ("UVs", g.uv()), ("VCol", (g.vc("R")[0], "")), ("VAlpha", g.vc("A")), ("Time", g.simple("Time")),
        ("TNoise", g.tex(DEST + "/T_Noise"))], 3, [("OOpac", 1)])
    fade = g.node("DepthFade", fade_distance_default=30.0)
    g.link((n, "OOpac"), fade, "Opacity")
    out(n, "", MP.MP_EMISSIVE_COLOR)
    out(fade, "", MP.MP_OPACITY)
    finish(mat)


def main():
    lib["noise_texture"](DEST)
    rust = ("RColor", "rust_color")
    pn = ("PNormal", "paint_normal")
    vehicle("M_VehPaint", PAINT, [rust, pn], [("Paint", lambda g: g.vector("Paint", PAL["VEH_PAINT"]))], coat=True)
    vehicle("M_VehAccent", PAINT, [rust, pn], [("Paint", lambda g: g.vector("Accent", PAL["VEH_ACCENT"]))], coat=True)
    vehicle("M_VehFrame", FRAME, [rust, pn], [])
    vehicle("M_VehSteel", STEEL, [rust, ("SteelN", "steel_normal"), ("SteelArm", "steel_arm")], [], dust="0.6")
    vehicle("M_VehRubber", RUBBER, [("RubC", "rubber_color"), ("RubN", "rubber_normal")], [])
    vehicle("M_VehInterior", INTERIOR, [("RubN", "rubber_normal")], [], dirt_scale="(Dirt * 0.5)", dust="0.4")
    vehicle("M_VehChrome", CHROME, [], [], dirt_scale="min(Dirt, 0.3)", dust="0.15")
    glass()
    lamp("M_VehLamp", (0.75, 0.70, 0.58), 60.0)
    lamp("M_VehBrakeLamp", (0.28, 0.006, 0.003), 25.0)
    soil()
    smoke()
    unreal.log("TERRA_ASSETS vehicles: done")


if __name__ != "tb_lib":
    main()
