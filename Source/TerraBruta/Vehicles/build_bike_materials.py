# Creates the five materials of the motocross bike under /Game/Terra/Vehicles: M_BikePlastic, M_BikeWhite, M_BikeAlloy, M_BikeCast, M_BikeAnodised.
# Uses the shared code of Tools/Editor/build_vehicles.py. Idempotent. Run (needs a renderer, one at a time, Tools/gpu_lock.ps1):
# UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this> -unattended -nosplash -RenderOffscreen -AllowCommandletRendering
import os
import runpy

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.environ.get("TERRA_EDITOR_TOOLS") or os.path.join(HERE, "..", "..", "..", "Tools", "Editor")
lib = runpy.run_path(os.path.join(TOOLS, "build_vehicles.py"), run_name="tb_lib")
vehicle = lib["vehicle"]

# Glossy injection-moulded plastic: clear depth, scuffs from boots and brush, whitened where it was knocked.
PLASTIC = r"""
float big = L.S(TNoise, uv / 1.7).r;
col = Paint * (0.94 + 0.12 * big);
float hair = L.S(TNoise, float2(uv.x * 1.1 + n60.g * 0.06, uv.y * 26.0)).a;
float hair2 = L.S(TNoise, float2(uv.x * 19.0, uv.y * 1.6 + n60.r * 0.08) + 0.31).a;
float worn = smoothstep(0.62, 0.92, n60.g * 0.50 + VG * 0.60 + (big - 0.5) * 0.3);
float scratch = (smoothstep(0.66, 0.86, hair) + smoothstep(0.70, 0.90, hair2) * 0.7) * lerp(0.10, 0.85, worn) * nearW;
col = lerp(col, col * 1.5 + 0.045, saturate(scratch) * 0.55);
float knock = smoothstep(0.62, 0.95, VR + (n8.r - 0.5) * 0.7);
col = lerp(col, L.Luma(col) * 0.6 + col * 0.8 + 0.06, knock * 0.55);
rough = lerp(0.16, 0.38, worn) + saturate(scratch) * 0.12 + knock * 0.15;
nxy = L.Nrm(PNormal, uv / 1.1).xy * 0.10 + float2(hair2 - 0.5, hair - 0.5) * scratch * 0.18;
OCoat = saturate(1.0 - worn * 0.55 - scratch * 0.4) * saturate(1 - 1.4 * max(Dirt * 0.8, VG * Dirt));
"""

# Bare aluminium: forged spars, clamps and rims, brushed along U, dull grey film in the corners.
ALLOY = r"""
float s0 = L.S(TNoise, float2(uv.x * 2.2, uv.y * 42.0)).a, s1 = L.S(TNoise, float2(uv.x * 2.2, uv.y * 42.0 + 0.007)).a;
col = float3(0.63, 0.615, 0.59) * lerp(0.96, 1.03, n60.r) * (1 + (s0 - 0.5) * 0.16 * nearW);
metal = 1;
float film = smoothstep(0.60, 0.20, VB + (n8.g - 0.5) * 0.12);
rough = 0.38 + (s0 - 0.5) * 0.16 * nearW + (n8.r - 0.5) * 0.08 + film * 0.22;
col *= lerp(1.0, 0.55, film);
float polish = smoothstep(0.55, 0.95, VR);
col = lerp(col, float3(0.74, 0.74, 0.75), polish * 0.6);
rough = lerp(rough, 0.20, polish * 0.7);
nxy = float2(0, (s1 - s0) * 0.55 * nearW) + (n8.rg - 0.5) * 0.06;
"""

# Cast magnesium of the engine covers: dark, fine orange-peel, rubbed bright where the boots touch.
CAST = r"""
float grain = L.S(TNoise, uv / 0.045 + 0.2).a, grain1 = L.S(TNoise, uv / 0.045 + float2(0.21, 0.2)).a, grain2 = L.S(TNoise, uv / 0.045 + float2(0.2, 0.21)).a;
col = float3(0.105, 0.108, 0.115) * lerp(0.82, 1.18, n60.g) * (1 + (grain - 0.5) * 0.25 * nearW);
metal = 0.55;
rough = 0.50 + (grain - 0.5) * 0.18 * nearW + (n8.r - 0.5) * 0.10;
nxy = float2(grain - grain1, grain - grain2) * 1.3 * nearW + L.Nrm(PNormal, uv / 0.5).xy * 0.25;
float rub = smoothstep(0.50, 0.90, VR + (n8.g - 0.5) * 0.45 + (n60.r - 0.5) * 0.35);
col = lerp(col, float3(0.42, 0.42, 0.43), rub * 0.8);
metal = lerp(metal, 1.0, rub);
rough = lerp(rough, 0.30, rub);
float oil = smoothstep(0.50, 0.15, VB + (n60.g - 0.5) * 0.5);
col *= 1 - 0.5 * oil;
rough = lerp(rough, 0.24, oil);
"""

# Anodised aluminium: a warm bronze film over fine turning marks.
ANODISED = r"""
float s0 = L.S(TNoise, float2(uv.x * 1.6, uv.y * 60.0)).a, s1 = L.S(TNoise, float2(uv.x * 1.6, uv.y * 60.0 + 0.007)).a;
col = float3(0.50, 0.235, 0.050) * lerp(0.92, 1.06, n60.r) * (1 + (s0 - 0.5) * 0.10 * nearW);
metal = 1;
rough = 0.26 + (s0 - 0.5) * 0.10 * nearW;
float bare = smoothstep(0.72, 0.98, VR + (n8.g - 0.5) * 0.5);
col = lerp(col, float3(0.62, 0.61, 0.60), bare * 0.7);
nxy = float2(0, (s1 - s0) * 0.30 * nearW);
"""


def main():
    pn = ("PNormal", "paint_normal")
    vehicle("M_BikePlastic", PLASTIC, [pn], [("Paint", lambda g: g.vector("Paint", (0.18, 0.035, 0.42)))], dust="0.6", coat=True)
    vehicle("M_BikeWhite", PLASTIC, [pn], [("Paint", lambda g: g.vector("Base", (0.74, 0.74, 0.72)))], dust="0.6", coat=True)
    vehicle("M_BikeAlloy", ALLOY, [], [], dirt_scale="(Dirt * 0.8)", dust="0.6")
    vehicle("M_BikeCast", CAST, [pn], [], dust="0.7")
    vehicle("M_BikeAnodised", ANODISED, [], [], dirt_scale="(Dirt * 0.7)", dust="0.4")


if __name__ == "__main__":
    main()