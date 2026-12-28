# The one place for the game's colours: warm, few, stylised. All values are linear albedo as seen on screen.
# build_props / build_terrain read it; re-run them after tuning.

# soils (digging must be readable at a glance)
TOPSOIL = (0.072, 0.042, 0.024)     # dark brown crumbs
SAND = (0.195, 0.132, 0.080)        # warm sand brown, not beach yellow
CLAY = (0.150, 0.090, 0.058)        # natural red-brown lumps, not orange
GRAVEL = (0.240, 0.200, 0.155)      # warm grey stones
MUD = (0.070, 0.042, 0.024)
BOG = (0.021, 0.020, 0.018)         # wet grey-brown bog mud
BEDROCK = (0.320, 0.262, 0.198)     # mid warm grey
COAL = (0.030, 0.028, 0.028)
IRON = (0.280, 0.100, 0.050)
COPPER = (0.140, 0.230, 0.180)
GOLD = (0.340, 0.270, 0.160)
ROAD = (0.215, 0.155, 0.100)        # packed earth with stones

# Soil that has been dug, heaped or cut: ONE colour per soil for trench wall, heap, clods and grains.
#   colour = SOIL * lerp(DUG_DRY, DUG_WET, smoothstep(WET_FROM, WET_TO, moisture))
# moisture is the terrain's 0..1. The grain layer should use exactly this.
DUG_DRY = 0.80
DUG_WET = 0.40
WET_FROM = 0.15
WET_TO = 0.75

# rock and cliffs
ROCK_DARK = (0.150, 0.128, 0.108)
ROCK_LIGHT = (0.290, 0.250, 0.200)

# grass: deep green root, light yellow-green tip; the ground under it takes the average
GRASS_ROOT = (0.016, 0.044, 0.009)
GRASS_TIP = (0.215, 0.315, 0.052)
GRASS_DRY = (0.380, 0.300, 0.085)


def mix(a, b, t):
    return tuple(x + (y - x) * t for x, y in zip(a, b))


# calm darker green-brown between the tufts
GRASS_GROUND = mix(mix(GRASS_ROOT, GRASS_TIP, 0.40), TOPSOIL, 0.22)
GRASS_GROUND_DRY = mix(GRASS_ROOT, GRASS_DRY, 0.42)

# machines
VEH_PAINT = (0.800, 0.420, 0.012)   # default; the game sets the player's colour
VEH_ACCENT = (0.720, 0.660, 0.540)  # warm cream: cab roofs and wheel rims
VEH_DIRT = (0.170, 0.095, 0.050)    # dried red-brown earth
