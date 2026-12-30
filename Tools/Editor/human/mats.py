import os, unreal

DIR = "/Game/Terra/Character/Human"
TEX = os.path.join(os.path.dirname(os.path.abspath(__file__)), "tex")
tools = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
MP = unreal.MaterialProperty
V1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1
V3 = unreal.CustomMaterialOutputType.CMOT_FLOAT3


def make(name, cls=unreal.Material, factory=None):
    path = DIR + "/" + name
    if eal.does_asset_exist(path):
        m = unreal.load_asset(path)
        lib.delete_all_material_expressions(m)
    else:
        m = tools.create_asset(name, DIR, cls, factory or unreal.MaterialFactoryNew())
    m.set_editor_property("used_with_skeletal_mesh", True)
    return m


def node(m, cls, **props):
    e = lib.create_material_expression(m, getattr(unreal, "MaterialExpression" + cls), -500, 0)
    for k, v in props.items():
        e.set_editor_property(k, v)
    return e


def const(m, v):
    if isinstance(v, (int, float)):
        return node(m, "Constant", r=float(v))
    return node(m, "Constant3Vector", constant=unreal.LinearColor(*v, 1.0))


def vec(m, name, v):
    e = node(m, "VectorParameter", parameter_name=name, default_value=unreal.LinearColor(*v, 1.0))
    mask = node(m, "ComponentMask", r=True, g=True, b=True, a=False)
    lib.connect_material_expressions(e, "", mask, "")
    return mask


def scalar(m, name, v):
    return node(m, "ScalarParameter", parameter_name=name, default_value=v)


def custom(m, code, inputs, out=V3):
    e = node(m, "Custom", code=code, output_type=out)
    pins = []
    for name, _ in inputs:
        i = unreal.CustomInput()
        i.set_editor_property("input_name", name)
        pins.append(i)
    e.set_editor_property("inputs", pins)
    for name, src in inputs:
        output = ""
        if isinstance(src, tuple):
            src, output = src
        assert lib.connect_material_expressions(src, output, e, name), name
    return e


def put(src, prop, output=""):
    assert lib.connect_material_property(src, output, prop), str(prop)


def done(m):
    lib.recompile_material(m)
    eal.save_loaded_asset(m, False)


def imported(name, linear=True):
    t = unreal.AssetImportTask()
    t.filename = TEX + "\\" + name + ".png"
    t.destination_path = DIR
    t.automated = True
    t.replace_existing = True
    t.save = False
    tools.import_asset_tasks([t])
    a = unreal.load_asset(DIR + "/" + name)
    a.set_editor_property("srgb", not linear)
    a.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_BC7)
    eal.save_loaded_asset(a, False)
    return a


def copied(source, name):
    dst = DIR + "/" + name
    if not eal.does_asset_exist(dst):
        assert eal.duplicate_asset(source, dst), source
        eal.save_asset(dst, False)
    return unreal.load_asset(dst)


def sample(m, tex, uv=None, kind=None):
    t = node(m, "TextureSample", texture=tex)
    S = unreal.MaterialSamplerType
    C = unreal.TextureCompressionSettings
    comp = tex.get_editor_property("compression_settings")
    srgb = tex.get_editor_property("srgb")
    if kind is None:
        if comp == C.TC_NORMALMAP:
            kind = S.SAMPLERTYPE_NORMAL
        elif comp == C.TC_GRAYSCALE:
            kind = S.SAMPLERTYPE_GRAYSCALE if srgb else S.SAMPLERTYPE_LINEAR_GRAYSCALE
        elif comp == C.TC_MASKS:
            kind = S.SAMPLERTYPE_MASKS
        else:
            kind = S.SAMPLERTYPE_COLOR if srgb else S.SAMPLERTYPE_LINEAR_COLOR
    t.set_editor_property("sampler_type", kind)
    if uv:
        lib.connect_material_expressions(uv, "", t, "UVs")
    return t


mask = imported("T_Skin_Mask")
detail = imported("T_Skin_Detail")
card = imported("T_Hair_Card")
micro = copied("/MetaHumanCharacter/Textures/T_SkinMicroNormal", "T_SkinMicro")
sclera = copied("/MetaHumanCharacter/Lookdev_UHM/Eye/Textures/T_EyeSclera_D", "T_Sclera")
iris = copied("/MetaHumanCharacter/Lookdev_UHM/Eye/Textures/Iris/T_Iris_A_M", "T_Iris")
lashtex = copied("/MetaHumanCharacter/Textures/Eyelashes/T_Eyelashes_S_Fine_Coverage", "T_Lash")

sss_path = DIR + "/SSP_Skin"
if eal.does_asset_exist(sss_path):
    sss = unreal.load_asset(sss_path)
else:
    sss = tools.create_asset("SSP_Skin", DIR, unreal.SubsurfaceProfile, unreal.SubsurfaceProfileFactory())
    eal.save_loaded_asset(sss, False)
# Skin, not wax: a short path and much less red than the default profile.
s = sss.get_editor_property("settings")
s.set_editor_property("mean_free_path_color", unreal.LinearColor(0.50, 0.40, 0.34, 1.0))
s.set_editor_property("mean_free_path_distance", 0.45)
s.set_editor_property("tint", unreal.LinearColor(0.85, 0.85, 0.85, 1.0))
s.set_editor_property("boundary_color_bleed", unreal.LinearColor(0.30, 0.22, 0.18, 1.0))
sss.set_editor_property("settings", s)
eal.save_loaded_asset(sss, False)

TONE = (0.50, 0.27, 0.17)

# ---- face skin: the synthesized textures of each person (instances MI_<who>_Skin) -------------------------------
m = make("M_Human_Skin")
m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_SUBSURFACE_PROFILE)
m.set_editor_property("subsurface_profile", sss)
m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
m.set_editor_property("opacity_mask_clip_value", 0.5)
face = node(m, "TextureSampleParameter2D", parameter_name="Face", texture=unreal.load_asset("/Engine/EngineResources/WhiteSquareTexture"))
bump = node(m, "TextureSampleParameter2D", parameter_name="FaceNormal", texture=unreal.load_asset("/Engine/EngineMaterials/DefaultNormal"),
            sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
M = sample(m, mask)
D = sample(m, detail, node(m, "TextureCoordinate", u_tiling=7.0, v_tiling=7.0))
hp = node(m, "PreSkinnedPosition")
hi = node(m, "VertexInterpolator")
lib.connect_material_expressions(hp, "", hi, "")
inputs = [("Base", (face, "RGB")), ("Beard", (M, "B")), ("Grain", (D, "A")), ("Spots", (D, "R")),
          ("Tone", vec(m, "Tone", (-1.0, -1.0, -1.0))), ("Average", vec(m, "Average", (0.4, 0.25, 0.18))),
          ("Hair", vec(m, "HairColor", (0.05, 0.028, 0.015))), ("Stubble", scalar(m, "Stubble", 0.0)),
          ("Cropped", scalar(m, "Scalp", 0.45)), ("P", hi), ("Centre", vec(m, "HairCentre", (0.0, 0.0, 170.0))),
          ("EyeZ", scalar(m, "HairEyeZ", 168.0)), ("UV", node(m, "TextureCoordinate"))]
color = custom(m, """
struct H { static float h(float3 p) { p = frac(p * 0.3183099 + 0.1); p *= 17.0; return frac(p.x * p.y * p.z * (p.x + p.y + p.z)); }
  static float n(float3 x) { float3 i = floor(x), f = frac(x); f = f * f * (3 - 2 * f);
    return lerp(lerp(lerp(h(i), h(i + float3(1,0,0)), f.x), lerp(h(i + float3(0,1,0)), h(i + float3(1,1,0)), f.x), f.y),
                lerp(lerp(h(i + float3(0,0,1)), h(i + float3(1,0,1)), f.x), lerp(h(i + float3(0,1,1)), h(i + float3(1,1,1)), f.x), f.y), f.z); }
  // Where hair starts: height from the eyes by the angle from straight ahead.
  static float line_(float a) {
    if (a < 35) return lerp(6.8, 6.4, a / 35); if (a < 55) return lerp(6.4, 4.6, (a - 35) / 20); if (a < 70) return lerp(4.6, 1.0, (a - 55) / 15);
    if (a < 82) return lerp(1.0, 2.6, (a - 70) / 12); if (a < 95) return lerp(2.6, 3.0, (a - 82) / 13); if (a < 112) return lerp(3.0, -1.5, (a - 95) / 17);
    if (a < 135) return lerp(-1.5, -5.0, (a - 112) / 23); return lerp(-5.0, -5.8, (a - 135) / 45); } };
// A chosen tone recolours the person's own skin and keeps its detail; negative: as born.
// The detail of the skin around 1: mostly its light and shade, less its own colour, so that no face turns pale or blotchy.
float3 det = Base / max(Average, 0.01);
det = clamp(lerp(dot(det, float3(0.3, 0.59, 0.11)).xxx, det, 0.55), 0.4, 1.6);
float3 c = Tone.r < 0 ? Base : Tone * det * float3(0.83, 0.74, 0.69);
// The lips stay near the colour of the skin around them.
float lips = 1.0 - smoothstep(0.7, 1.2, length((UV - float2(0.5, 0.589)) / float2(0.088, 0.032)));
c = lerp(c, (Tone.r < 0 ? Average : Tone) * float3(0.86, 0.62, 0.62), 0.8 * lips);
float dots = saturate(Grain * 2.2 + (Spots - 0.5));
c = lerp(c, lerp(c, Hair, 0.75), Beard * Stubble * (0.3 + 0.7 * dots));
// A soft shade of roots under the hair.
float away = degrees(abs(atan2(P.x - Centre.x, P.y - Centre.y)));
float above = P.z - EyeZ - H::line_(away) - 0.6;
float stroke = H::n(P * float3(7.0, 4.0, 2.2)) - 0.5;
float shade = smoothstep(-0.35, 1.8, above + stroke * 1.4);
return lerp(c, Hair * (0.7 + 0.6 * H::n(P * 6.0)), shade * Cropped);
""", inputs)
put(color, MP.MP_BASE_COLOR)
put(custom(m, "return 0.52 + (S - 0.5) * 0.12;", [("S", (D, "R"))], V1), MP.MP_ROUGHNESS)
put(const(m, 0.35), MP.MP_SPECULAR)
put(const(m, 0.18), MP.MP_OPACITY)
# Below the collar the head mesh is cut away: the shirt stands there.
# BrimZ, BrimK and MeasuredEyeZ do nothing here: people.py stores each head's measures in them and the game reads them.
# Below the collar top only what fits inside its opening is kept (NeckF, S, B: set per head by cloth.py): the shoulders
# of a preset head are wider than our bodies and would stick out.
put(custom(m, "float2 d = float2(P.x, P.y - NeckY); float r = length(d), k = d.y / max(r, 0.01); return P.z > NeckZ - 3.5 + 0.0 * (BrimZ + BrimK + MeasuredEyeZ) && (P.z > NeckZ + 4.0 - 4.0 * smoothstep(0.2, 0.7, k) || r < lerp(NeckS, k > 0 ? NeckF : NeckB, k * k)) ? 1 : 0;", [("P", hi), ("NeckZ", scalar(m, "NeckZ", 148.0)), ("NeckY", scalar(m, "NeckY", -2.0)), ("NeckF", scalar(m, "NeckF", 9.0)), ("NeckS", scalar(m, "NeckS", 8.0)), ("NeckB", scalar(m, "NeckB", 8.0)),
    ("BrimZ", scalar(m, "BrimZ", 172.0)), ("BrimK", scalar(m, "BrimK", 0.12)), ("MeasuredEyeZ", scalar(m, "MeasuredEyeZ", 166.0))], V1), MP.MP_OPACITY_MASK)
pore = sample(m, micro, node(m, "TextureCoordinate", u_tiling=26.0, v_tiling=26.0))
put(custom(m, "return normalize(float3(N.xy + P.xy * 0.35, N.z));", [("N", (bump, "RGB")), ("P", (pore, "RGB"))]), MP.MP_NORMAL)
done(m)
# ---- body skin and the base layer (T-shirt and shorts), cut in the bind pose ------------------------------------
BASE = """
float3 q = P; q.x = abs(q.x);
float2 d = E - S; float2 r = q.xz - S;
float along = dot(r, normalize(d));
float off = abs(r.x * normalize(d).y - r.y * normalize(d).x);
bool arm = along > 0 && off < 9 && q.x > S.x - 1;
float neck = S.y + 15.0 - 2.5 * smoothstep(-3.0, 6.0, q.y) * (1 - smoothstep(3.0, 8.0, q.x));
neck = q.x < 7.5 ? neck : 1000;
bool shirt = q.z < neck && q.z > H * 0.575 && (!arm || along < 17) && (q.x < S.x + 3 || (q.x < S.x + 9 && q.z > S.y - 7) || (arm && along < 17));
bool shorts = q.z <= H * 0.585 && q.z > H * 0.36 && q.x < 26 && (!arm);
"""
m = make("M_Human_Body")
m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_SUBSURFACE_PROFILE)
m.set_editor_property("subsurface_profile", sss)
pos = node(m, "PreSkinnedPosition")
interp = node(m, "VertexInterpolator")
lib.connect_material_expressions(pos, "", interp, "")
S = node(m, "VectorParameter", parameter_name="Shoulder", default_value=unreal.LinearColor(17, 145, 0, 0))
E = node(m, "VectorParameter", parameter_name="Elbow", default_value=unreal.LinearColor(32, 125, 0, 0))
H = node(m, "ScalarParameter", parameter_name="Height", default_value=100000.0)
S2 = node(m, "ComponentMask", r=True, g=True, b=False, a=False)
E2 = node(m, "ComponentMask", r=True, g=True, b=False, a=False)
lib.connect_material_expressions(S, "", S2, "")
lib.connect_material_expressions(E, "", E2, "")
speck = sample(m, detail, node(m, "TextureCoordinate", u_tiling=9.0, v_tiling=9.0))
inputs = [("P", interp), ("S", S2), ("E", E2), ("H", H), ("Skin", vec(m, "Tone", TONE)), ("Mottle", (speck, "R"))]
put(custom(m, BASE + "return shirt ? float3(0.14,0.19,0.25) : shorts ? float3(0.03,0.04,0.06) : Skin * float3(0.76, 0.68, 0.63) * lerp(0.93, 1.06, Mottle);",
           inputs), MP.MP_BASE_COLOR)
put(custom(m, BASE + "return (shirt || shorts) ? 0.9 : 0.52;", inputs, V1), MP.MP_ROUGHNESS)
put(custom(m, BASE + "return (shirt || shorts) ? 0.0 : 0.18;", inputs, V1), MP.MP_OPACITY)
winputs = [("P", pos), ("S", S2), ("E", E2), ("H", H), ("N", node(m, "VertexNormalWS"))]
# No offset: it would open a crack against the head mesh, which carries the top of the shirt.
done(m)

# ---- eyes -------------------------------------------------------------------------------------------------------
m = make("M_Human_Eye")
uv = node(m, "TextureCoordinate")
ic = custom(m, "return (UV - 0.5) / 0.27 + 0.5;", [("UV", uv)], unreal.CustomMaterialOutputType.CMOT_FLOAT2)
I = sample(m, iris, ic)
W = sample(m, sclera)
eye = custom(m, """
float r = length(UV - 0.5);
float3 white = White * 0.5;
float3 col = Tint * (0.25 + 1.0 * Strand) * lerp(1.2, 0.75, smoothstep(0.05, 0.13, r));
col *= 0.45 * (1.0 - 0.75 * smoothstep(0.108, 0.135, r));
float3 c = lerp(col, white, smoothstep(0.128, 0.142, r));
c = lerp(float3(0.003,0.002,0.002), c, smoothstep(0.040, 0.050, r));
return c * Shade * lerp(0.45, 1.0, smoothstep(0.34, 0.50, UV.y)); // the upper lid shades the eye; darker skin, darker eyes
""", [("UV", uv), ("White", (W, "RGB")), ("Strand", (I, "G")), ("Tint", vec(m, "EyeColor", (0.16, 0.075, 0.025))), ("Shade", scalar(m, "Shade", 1.0))])
put(eye, MP.MP_BASE_COLOR)
put(const(m, 0.06), MP.MP_ROUGHNESS)
put(const(m, 0.6), MP.MP_SPECULAR)
# A little light of their own, so that the eyes stay alive in the shade of the brow.
put(custom(m, "return C * 0.005;", [("C", eye)]), MP.MP_EMISSIVE_COLOR)
done(m)

# ---- lashes -----------------------------------------------------------------------------------------------------
m = make("M_Human_Lash")
m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
m.set_editor_property("two_sided", True)
m.set_editor_property("opacity_mask_clip_value", 0.33)
t = sample(m, lashtex)
pos = node(m, "PreSkinnedPosition")
interp = node(m, "VertexInterpolator")
lib.connect_material_expressions(pos, "", interp, "")
put(const(m, (0.012, 0.007, 0.004)), MP.MP_BASE_COLOR)
put(const(m, 0.65), MP.MP_ROUGHNESS)
# The lower lashes (under the middle of the eye) read as loose lines: much fainter.
put(custom(m, "float low = saturate((EyeZ - 0.15 - P.z) * 4); return C * lerp(1.0 + 0.35 * Woman, 0.22, low);",
           [("C", (t, "R")), ("P", interp), ("EyeZ", scalar(m, "EyeZ", 165.0)), ("Woman", scalar(m, "Woman", 0.0))], V1), MP.MP_OPACITY_MASK)
done(m)

# ---- hair cards -------------------------------------------------------------------------------------------------
m = make("M_Human_Hair")
m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
m.set_editor_property("two_sided", True)
m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
m.set_editor_property("opacity_mask_clip_value", 0.33)
uv = node(m, "TextureCoordinate")
t = sample(m, card, uv)
vc = node(m, "VertexColor")
col = custom(m, "return Hair * (0.55 + 0.75 * Strand) * (0.45 + 1.1 * Card) * lerp(0.6, 1.25, Along);",
             [("Hair", vec(m, "HairColor", (0.05, 0.028, 0.015))), ("Strand", (t, "G")), ("Card", (vc, "R")), ("Along", (vc, "G"))])
put(col, MP.MP_BASE_COLOR)
# Light passes through hair: the inside of long hair is not black.
put(custom(m, "return C * 0.35;", [("C", col)]), MP.MP_SUBSURFACE_COLOR)
put(const(m, 0.55), MP.MP_ROUGHNESS)
put(const(m, 0.10), MP.MP_SPECULAR)
dither = node(m, "Custom", code="return C - 0.33 > (InterleavedGradientNoise(Parameters.SvPosition.xy, View.StateFrameIndexMod8) - 0.5) * 0.45 ? 1 : 0;", output_type=V1)
i = unreal.CustomInput()
i.set_editor_property("input_name", "C")
dither.set_editor_property("inputs", [i])
cover = custom(m, "return Fine < 0.5 ? 1.0 : A * lerp(1.0, 0.7, saturate((Along - 0.8) * 5)) * 1.25 * lerp(0.7, 1.0, Edge) * saturate(Along * 7 + 0.15);",
               [("A", (t, "R")), ("Along", (vc, "G")), ("Edge", (vc, "B")), ("Fine", (vc, "A"))], V1)
lib.connect_material_expressions(cover, "", dither, "C")
put(dither, MP.MP_OPACITY_MASK)
done(m)

# ---- groom cards of the MetaHuman Creator: coverage in R of their atlas ------------------------------------------
# A stand-in until a groom's own atlas is set (people.py makes those).
stand_path = DIR + "/T_Card_Default"
if not eal.does_asset_exist(stand_path):
    assert eal.duplicate_asset(card.get_path_name(), stand_path)
stand_in = unreal.load_asset(stand_path)
stand_in.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
stand_in.set_editor_property("srgb", False)
eal.save_loaded_asset(stand_in, False)
default_atlas = stand_in.get_path_name()
m = make("M_Human_Card")
m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
m.set_editor_property("two_sided", True)
m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
m.set_editor_property("opacity_mask_clip_value", 0.33)
t = node(m, "TextureSampleParameter2D", parameter_name="Atlas", texture=unreal.load_asset(default_atlas),
         sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
col = custom(m, "return Hair * (0.5 + 1.0 * Seed) * (0.8 + 0.4 * Strand);",
             [("Hair", vec(m, "HairColor", (0.05, 0.028, 0.015))), ("Seed", (t, "B")), ("Strand", (t, "G"))])
put(col, MP.MP_BASE_COLOR)
put(custom(m, "return C * 0.3;", [("C", col)]), MP.MP_SUBSURFACE_COLOR)
put(const(m, 0.55), MP.MP_ROUGHNESS)
put(const(m, 0.12), MP.MP_SPECULAR)
local = node(m, "PreSkinnedPosition")
li = node(m, "VertexInterpolator")
lib.connect_material_expressions(local, "", li, "")
cut = custom(m, """
// Under a helmet the hair above its brim is gone.
if (P.z > ClipZ + ClipK * P.y || P.z < FloorZ) return 0;
return A * Density > 0.33 + (InterleavedGradientNoise(Parameters.SvPosition.xy, View.StateFrameIndexMod8) - 0.5) * 0.45 ? 1 : 0;
""", [("A", (t, "R")), ("Density", scalar(m, "Density", 1.3)), ("P", li), ("ClipZ", scalar(m, "ClipZ", 100000.0)), ("ClipK", scalar(m, "ClipK", 0.0)), ("FloorZ", scalar(m, "FloorZ", -100000.0))], V1)
put(cut, MP.MP_OPACITY_MASK)
done(m)
# ---- the editor studio behind the person -----------------------------------------------------------------------
m = make("M_Human_Backdrop")
m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
m.set_editor_property("two_sided", True)
uv = node(m, "TextureCoordinate")
put(custom(m, """
float2 d = (UV - float2(0.5, 0.55)) * float2(2.2, 1.5);
return lerp(float3(0.20, 0.22, 0.25), float3(0.035, 0.040, 0.050), saturate(length(d)));
""", [("UV", uv)]), MP.MP_EMISSIVE_COLOR)
done(m)

# ---- teeth, and the helper surfaces of the head that are not drawn ----------------------------------------------
m = make("M_Human_Teeth")
put(const(m, (0.45, 0.38, 0.30)), MP.MP_BASE_COLOR)
put(const(m, 0.35), MP.MP_ROUGHNESS)
done(m)
m = make("M_Human_Hidden")
m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
put(const(m, 0.0), MP.MP_OPACITY_MASK)
done(m)

unreal.log("MHPROBE mats done")
unreal.SystemLibrary.quit_editor()
