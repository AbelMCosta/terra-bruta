# Builds /Game/Terra/Volume/M_Volume, the ground of the diggable volume: the soils of M_Terrain (build_terrain.py, run it
# first) with what a height map does not need: three smooth projections by the normal, so that ceilings, tunnels and round
# pits show neither streaks nor seams.
#   UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this> -unattended -nosplash -RenderOffscreen -AllowCommandletRendering
import os
import runpy

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
terrain = runpy.run_path(os.path.join(HERE, "build_terrain.py"), run_name="tb_lib")
DEST = "/Game/Terra/Volume"

# (what M_Terrain says, how often, what it becomes)
CHANGES = [
    # the volume has no water; its mesh still carries coal in UV2.y
    ("float wetS = saturate(UV2.y);", 1, "float wetS = 0;"),
    ("w[6] = ore * step(1.25, kind);", 1, "w[6] = UV2.y;"),
    ("UV1.x + UV1.y + UV2.x + UV3.x", 1, "UV1.x + UV1.y + UV2.x + UV2.y + UV3.x"),
    # all three projections instead of the top and one side
    ("""for (int k = 0; k < 2; ++k)
        {
            float w = k ? pw.y : pw.x;
            if (w < 0.02) continue;
            int j = k ? (int)pw.z : 0;""", 2, """for (int j = 0; j < 3; ++j)
        {
            float w = pw[j];
            if (w < 0.02) continue;"""),
    ("    float3 Slope(Texture2DArray T,", 1, """    float4 Tri(Texture2D T, float3 p, float3 dpx, float3 dpy, float3 pw, float scale, float off)
    {
        float4 sum = 0; float all = 0;
        [loop] for (int j = 0; j < 3; ++j)
        {
            float w = pw[j];
            if (w < 0.02) continue;
            sum += Noise(T, Proj(p, j) * scale + off, Proj(dpx, j) * scale, Proj(dpy, j) * scale) * w; all += w;
        }
        return sum / max(all, 0.001);
    }
    float3 Slope(Texture2DArray T,"""),
    # weights from the smooth normal, not from each triangle
    ("float3 an = UV2.x > 0.08 ? abs(normalize(Ng * (dot(Ng, N0) < 0 ? -1.0 : 1.0) + N0 * 0.45)) : abs(Ng);", 1,
     "float3 an = pow(abs(N0), 6.0); an /= an.x + an.y + an.z;"),
    ("float top = smoothstep(0.60, 0.82, an.z);", 1, "float top = an.z;"),
    ("float2 sideN = UV2.x > 0.08 ? abs(N0.xy) + float2(0.10 * sin(p.z * 3.1 + p.x * 1.3), 0) : an.xy;", 1,
     "float2 sideN = an.xy; float oneSide = smoothstep(0.10, 0.50, abs(an.x - an.y) / max(an.x + an.y, 0.001));"),
    ("float3 pw = float3(top, 1 - top, sideN.x > sideN.y ? 1.0 : 2.0);", 1,
     "float3 pw = float3(an.z, an.x, an.y); float sideJ = sideN.x > sideN.y ? 1.0 : 2.0;"),
    ("pw.z < 1.5", 5, "sideJ < 1.5"),
    ("#define NW(scale, off)", 1, "#define NT(scale, off) S.Tri(TNoise, p, dpx, dpy, pw, scale, off)\n#define NW(scale, off)"),
    ("S.Noise(TNoise, pr / 9.0 + 0.21, grx / 9.0, gry / 9.0)", 1, "NT(1.0 / 9.0, 0.21)"),
    ("S.Noise(TNoise, pf / 2.3 + 0.71, fx / 2.3, fy / 2.3)", 1, "NT(1.0 / 2.3, 0.71)"),
    ("top > 0.5 ? NZ(1.0 / 0.47, 0.43) : NW(1.0 / 0.47, 0.43)", 1, "NT(1.0 / 0.47, 0.43)"),
    ("top > 0.5 ? NZ(1.0 / 3.1, 0.33) : NW(1.0 / 3.1, 0.17)", 1, "NT(1.0 / 3.1, 0.33)"),
    ("pw.x > 0.5 ? NZ(1.0 / 5.7, 0.13) : NW(1.0 / 5.7, 0.13)", 1, "NT(1.0 / 5.7, 0.13)"),
    ("top > 0.5 ? NZ(1.0 / 1.9, 0.07) : NW(1.0 / 1.9, 0.07)", 1, "NT(1.0 / 1.9, 0.07)"),
    ("int j0 = top > 0.5 ? 0 : (int)pw.z;", 1, ""),
    ("S.Arr(TBC, S.Rot(S.Proj(p, j0)) * (0.23 / tile0) + 0.61, SL(d0), S.Rot(S.Proj(dpx, j0)) * (0.23 / tile0), S.Rot(S.Proj(dpy, j0)) * (0.23 / tile0)).rgb", 1,
     "S.Sample(TBC, p, dpx, dpy, pw, 1.0, SL(d0), tile0 / 0.23).rgb"),
    # parallax only on ground that is looked down on
    ("[branch] if (dist < 1200 && top > 0.5)", 1, "[branch] if (dist < 1200 && top > 0.5 && N0.z > 0)"),
    ("p.xy += Vv.xy / max(Vv.z, 0.4) *", 1, "p.xy += smoothstep(0.5, 0.85, top) * Vv.xy / max(Vv.z, 0.4) *"),
    # soils keep their own border on walls: ragged, and no rock where there is hardly any
    ("jag *= lerp(0.3, 1.0, smoothstep(0.0, 1.0, top))", 1, "jag *= lerp(0.75, 1.0, top)"),
    ("float faceW = (1 - top) * smoothstep(0.10, 0.30, UV2.x);", 1, "float faceW = 0;"),
    ("float bare = d0 == 5 ? 1.0 : 0.25;", 1, "float bare = (d0 == 5 ? 1.0 : 0.25) * smoothstep(0.80, 0.97, rockW);"),
    # what runs along one side fades where the other begins
    ("float4 st4 = NW(1.0 / 1.7, nC.rg * 0.04);", 1, "float4 st4 = NT(1.0 / 1.7, 0.31);"),
    ("* midW * saturate(topW * 2);", 1, "* midW * saturate(topW * 2) * oneSide;"),
    ("* midW * (1 - looseW) * (1 - gravelW);", 1, "* midW * (1 - looseW) * (1 - gravelW) * oneSide;"),
    ("float2 tilt = (nD.rg - 0.5) * 0.45 +", 1, "float2 tilt = (nD.rg - 0.5) * 0.45 * oneSide +"),
    ("float along_ = smoothstep(0.55, 0.85, abs(sideJ < 1.5 ? way.y : way.x));", 1, "float along_ = 0;"),
    ("smoothstep(0.55, 0.72, run.g) * pw.y *", 1, "smoothstep(0.55, 0.72, run.g) * (1 - top) * oneSide *"),
    ("float2 tilt = (nD.rg - 0.5) * 0.45 * oneSide + (st4.gr - 0.5) * stone * 1.6;", 1, "float2 tilt = (nD.rg - 0.5) * 0.45 * oneSide;"),
    ("tilt.x += cos(ph) * 0.6 * cutM;", 1, "tilt.x += cos(ph) * 0.2 * cutM;"),
    ("ec *= (1 - 0.34 * groove)", 1, "ec *= (1 - 0.15 * groove)"),
    # the same few stones again and again
    ("float stone = smoothstep(0.30, 0.24,", 1, "float stone = 0 * smoothstep(0.30, 0.24,"),
    ("ec *= 1 - 0.3 * smoothstep(0.38, 0.30, st4.b)", 1, "ec *= 1 - 0 * smoothstep(0.38, 0.30, st4.b)"),
    # nothing grows on rock that lay in the ground a moment ago
    ("float old = smoothstep(0.90, 0.97, compaction);", 1, "float old = 0;"),
    # grass ends in a ragged line, not along the triangles
    ("grass *= 1 - fresh;", 1, "grass *= 1 - smoothstep(0.35, 0.95, loose);"),
    ("* step(0.02, grass) *", 1, "* smoothstep(0.02, 0.25, grass) *"),
    # weathered is what still carries its grass; the soils in the depth differ in density, which M_Terrain takes for that
    ("float fresh = saturate(max(cut, loose * 6.0));", 1, "float weathered = smoothstep(0.02, 0.5, grass); cut = (1 - weathered) * (1 - saturate(loose * 3.0)); float fresh = 1 - weathered;"),
    ("float aged = smoothstep(0.34, 0.42, compaction) * (1 - smoothstep(0.15, 0.4, ramp));", 1, "float aged = weathered;"),
    ("float paleW = PARCHED(moisture)", 1, "float jitM = moisture + (nC.r - 0.5) * 0.10 + (nD.g - 0.5) * 0.05;\nfloat paleW = PARCHED(jitM)"),
    ("float dug = DUG_TONE(moisture);", 1, "float dug = DUG_TONE(jitM);"),
    # two soils in equal parts must not both lose to the noise: what was left was topsoil deep in the ground
    ("w[i] > 0.004 ? saturate(w[i] + n * saturate(w[i] * (1 - w[i]) * 4)) : 0;", 1, "w[i] > 0.004 ? max(w[i] * 0.25, saturate(w[i] + n * saturate(w[i] * (1 - w[i]) * 4))) : 0;"),
    # clay is kneaded on every side, not only seen from above
    ("float4 nE = S.Noise(TNoise, kneadU, S.Rot(gx) / 1.7, S.Rot(gy) / 1.7);", 1, "float4 nE = NT(1.0 / 1.7, 0.53);"),
    # humus is dark, not black
    ("albedo *= 0.8; ", 1, "albedo *= max(1.0, S.Luma(kColor[d0]) * 0.55 / max(S.Luma(albedo), 0.001));\nalbedo *= 0.8; "),
    # no direction of a tool is known here
    ("float markW = (cut", 1, "float markW = 0 * (cut"),
]


def patched(code):
    code = code.replace("\r\n", "\n")
    for old, times, new in CHANGES:
        if code.count(old) != times:
            raise RuntimeError("build_terrain.py has changed: %d times instead of %d: %s" % (code.count(old), times, old[:70]))
        code = code.replace(old, new)
    if os.environ.get("TERRA_DEBUG"):   # paint black spots by their cause
        code = code.replace("return saturate(albedo);", """if (any(isnan(albedo))) return float3(1, 0, 0);
if (S.Luma(albedo) < 0.02) return d0 == 5 ? float3(0, 1, 0) : d0 == 2 ? float3(0, 0, 1) : d0 == 1 ? float3(1, 1, 0) : d0 == 6 ? float3(0, 1, 1) : d0 == 0 ? float3(1, 0, 1) : float3(1, 1, 1);
return saturate(albedo);""")
    return code


def main():
    build = terrain["terrain_material"]
    names = build.__globals__          # the function builds with what its own file defines
    make = names["material"]
    names["TERRAIN"] = patched(names["TERRAIN"])
    names["DEST"] = DEST
    names["material"] = lambda name, **k: make("M_Volume", **k)
    arrays = {}
    for kind in names["KINDS"]:
        arrays[kind] = unreal.load_asset("/Game/Terra/Terrain/TA_Soil_" + kind)
    noise = unreal.load_asset("/Game/Terra/Terrain/T_Noise")
    if not noise or not all(arrays.values()):
        raise RuntimeError("run build_terrain.py first")
    build(arrays, noise)
    unreal.log("TERRA_ASSETS volume: done")


main()