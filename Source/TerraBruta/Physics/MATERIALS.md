# Prop materials (input for `Tools/Editor/build_props.py`)

`TerraPropMeshes::LoadMaterials()` loads these seven assets by exact path. A missing one logs a warning and
uses the engine default material. No textures are required: everything below can be done with Noise,
VectorNoise and math nodes. Generated tiling textures are welcome but must live in the same folder.

| Asset (`/Game/Terra/Props/...`) | Used by | Blend / shading | Two sided |
|---|---|---|---|
| `M_BarkPine` | pine trunks, branches, roots, bush stems, pine stumps | Opaque, Default Lit | no |
| `M_BarkBirch` | birch trunks, branches, roots, birch stumps | Opaque, Default Lit | no |
| `M_Needles` | pine boughs | Masked (clip 0.4), Two Sided Foliage | yes |
| `M_Leaves` | birch and bush leaves | Masked (clip 0.4), Two Sided Foliage | yes |
| `M_WoodCut` | broken/sawn trunk ends | Opaque, Default Lit | no |
| `M_Rock` | rocks and boulders | Opaque, Default Lit | no |
| `M_Chain` | chain links | Opaque, Default Lit | no |

**All seven need the usage flag "Used with Instanced Static Meshes"** (`used_with_instanced_static_meshes`).
Without it a packaged game shows the default material. Do not use Nanite or tessellation: meshes are built at run time.

## Mesh data

Units are cm. Local origin of trees, bushes and stumps: ground level at the trunk, Z up. Rocks: centre, about
100 cm radius before scale (scale = half size in metres). Values are linear 0..1, exactly as written here.

| Channel | Trees and bushes | Rock | Stump | Chain |
|---|---|---|---|---|
| UV0.U | bark: 0..2 around the trunk (0..1 on roots, twigs); foliage: 0..1 across the card | 0..1 per cube face (seams: prefer triplanar) | as bark / disc | 0..1 around the wire |
| UV0.V | bark: metres along the trunk or branch; foliage: 0 at the twig, 1 at the tip | 0..1 per cube face | as bark / disc | metres along the wire |
| Colour R | wind flexibility: 0 trunk foot, 1 twig tips | exposure: 0 cavity, 1 edge | 0 | 0 |
| Colour G | random phase per branch, 0..1 | facing up: 0 down, 1 up (mesh space) | random | 0 |
| Colour B | ambient occlusion: 0.35 inside the crown .. 1 outside | 1 | 0.8 | 1 |
| Colour A | 1 | 1 | 1 | 1 |

Cut discs (`M_WoodCut`): UV centred on the pith at (0.5, 0.5), bark at radius 0.5.
Foliage normals already lean out of the crown (soft volume lighting): do not flip them for back faces;
turn "Tangent Space Normal" detail down to 0.3 or less.
`PerInstanceRandom` varies per tree/rock instance (0 on felled trees and moving rocks, so keep its effect subtle).

## Parameters

Scalars unless noted. Ranges are what a slider should allow; the first value is the default.

### M_BarkPine, M_BarkBirch
- `BaseColorA` (vector): pine (0.115, 0.066, 0.040) deep plates; birch (0.62, 0.58, 0.52) paper white
- `BaseColorB` (vector): pine (0.30, 0.15, 0.075) orange flakes; birch (0.035, 0.030, 0.027) black marks
- `PlateScale` 3.0 (1..8, cells per metre), `Relief` 1.0 (0..2, normal strength)
- `Roughness` 0.88 (0.6..1), `Moss` 0.25 (0..1), `Wetness` 0 (0..1), `WindStrength` 1.0 (0..3)

Pine: vertical, elongated Voronoi plates (stretch V by 3), dark cracks, grey-brown at the foot turning
flaky orange above about 4 m (use local Z). Birch: horizontal dark lenticels (thin streaks stretched along U),
black diamond scars, dark cracked bark in the lowest 60 cm. Moss on one world side (dot of the normal with
world -X) below 1.5 m. Wet: base colour x 0.55, roughness towards 0.35. Below ground (local Z < 0) blend to
soil brown (0.09, 0.06, 0.04): that is the root ball seen when a tree is torn out.

### M_Needles
- `ColorNew` (vector) (0.075, 0.135, 0.045), `ColorOld` (vector) (0.022, 0.050, 0.020)
- `Translucency` 0.35 (0..1), `Roughness` 0.6 (0.4..0.9), `Dry` 0 (0..1, towards (0.20, 0.11, 0.04)), `WindStrength` 1.0 (0..3), `Wetness` 0

Opacity mask, procedural bough. With x = abs(U - 0.5) * 2 and v = V:
1. central twig: `x < 0.035`;
2. needles: angled stripes `frac(v * 26 - x * 7 + 0.35 * noise(U*9, V*9)) < 0.42`, on both sides, pointing to the tip;
3. outline: needles only where `x < 0.92 * sqrt(sin(pi * clamp(0.06 + v * 0.9, 0, 1)))`, edge broken up with noise;
4. mask = twig OR (stripes AND outline). In the far LODs a card is a whole bough: fade the stripes to a solid
   outline with distance (PixelDepth 25 m to 60 m), or the crown thins out and shimmers.

Base colour: lerp(ColorOld, ColorNew, V^1.5) * lerp(0.8, 1.2, G), times B; the twig in bark colour.

### M_Leaves
- `LeafColor` (vector) (0.105, 0.185, 0.035), `LeafColor2` (vector) (0.21, 0.23, 0.045)
- `Translucency` 0.55 (0..1), `Roughness` 0.5 (0.3..0.9), `Autumn` 0 (0..1, towards (0.45, 0.24, 0.02)), `WindStrength` 1.0 (0..3), `Wetness` 0

Mask: a cluster of 14 to 18 leaves per card. Divide UV into a 4 x 4 grid, jitter the centre, rotation and size of
each cell with a hash, draw a pointed ellipse (length 0.30, width 0.19) in each; drop cells beyond radius 0.5
from (0.5, 0.45) so that the card outline never shows. Thin twigs from (0.5, 0) to the leaves. Vary the hue per
leaf with the same hash; lighter mid-vein; back side 15 % paler. Same distance rule as the needles.

### Wind (WPO, foliage and bark share one material function so that nothing separates)
World Position Offset = trunk sway + branch sway + flutter, everything times `WindStrength`:
- trunk: dir * (localZ_cm / 1500)^2 * 14 cm * sin(t * 0.9 + object position hash)
- branch: R * 7 cm * sin(t * 2.1 + G * 6.28), mostly vertical
- flutter (foliage only): R * V * 1.6 cm * sin(t * 9 + G * 40 + V * 5) along the normal
Direction: world (0.8, 0.6, 0), multiplied by a slow gust 0.5 + 0.5 * noise(worldXY / 40 m + t * 0.15).
C++ switches WPO off beyond 70 m. Felled trees use the same material: multiply the trunk term by
saturate(object up vector Z) so that logs do not sway.

### M_WoodCut
- `Heart` (vector) (0.42, 0.25, 0.12), `Sap` (vector) (0.66, 0.48, 0.28), `Rings` 22 (8..40), `Roughness` 0.8 (0.5..1)

Growth rings: r = distance(UV, 0.5) * 2, dark line at frac(r * Rings + noise * 0.4) > 0.8; heartwood inside r 0.45;
two or three radial cracks; splintered fibre normal; bark ring outside r 0.94.

### M_Rock
- `RockColorA` (vector) (0.185, 0.175, 0.160), `RockColorB` (vector) (0.30, 0.275, 0.235)
- `DetailScale` 1.0 (0.3..4), `Relief` 1.0 (0..2), `Roughness` 0.82 (0.4..1), `Dust` 0.35 (0..1), `DustColor` (vector) (0.32, 0.25, 0.17)
- `Lichen` 0.2 (0..1), `Wetness` 0 (0..1)

Granite/gneiss. Triplanar in LOCAL space so that the pattern does not swim on rolling rocks, scaled by the object
scale. Large-scale colour variation, faint parallel bedding, 1 to 3 mm crystals in albedo and roughness, sharp fracture
normals. Edges (R > 0.75) lighter and fresher, cavities (R < 0.35) darker. Dust and soil by WORLD up normal in
the upper cavities and on the lowest 15 %; grey-green lichen spots on upward faces. Wet: albedo x 0.5, roughness 0.25.

### M_Chain
- `SteelColor` (vector) (0.42, 0.41, 0.40), `RustColor` (vector) (0.20, 0.075, 0.028)
- `Rust` 0.35 (0..1), `Roughness` 0.38 (0.2..0.9), `Dirt` 0.3 (0..1)

Metallic 1 where clean, 0 where rusty. Rust in noise patches, polished at the inner ends of the links
(abs(local X) > 4.5 cm); dried mud (0.16, 0.11, 0.07), roughness 0.95, on `Dirt`.
