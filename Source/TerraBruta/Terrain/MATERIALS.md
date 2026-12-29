# Terrain materials

Input for `Tools/Editor/build_terrain.py`. Six materials under `/Game/Terra/Terrain/`, loaded by exact
name in `ATerraTerrainActor::Setup`. A missing one falls back to the engine default with a warning.

Visual bar: every surface needs albedo, normal, roughness, ambient occlusion and height, with detail at
three distances. Tiling scans or baked textures go to `/Game/Terra/Terrain/T_<Soil>_<BC|N|ORH>`
(ORH = occlusion, roughness, height); `Noise` nodes serve for macro variation and as a fallback.
World units are cm. Vertex colours are raw linear 0..1 (not sRGB). Project textures from
`Absolute World Position`: the soil meshes have no texture coordinates.

| Asset | Domain / blend / shading | Flags |
|---|---|---|
| `M_Terrain` | Surface, Opaque, Default Lit, **tangent space normal off** | |
| `M_Clod` | Surface, Opaque, Default Lit | used with instanced static meshes |
| `M_Water` | Surface, Translucent, Default Lit, lighting mode Surface Forward Shading | |
| `M_Grass` | Surface, Opaque, Two Sided Foliage | two-sided, used with instanced static meshes |
| `M_Dust` | Surface, Translucent, Default Lit, lighting mode Volumetric Non Directional | two-sided, no depth write |
| `M_Print` | Surface, Masked (clip 0.333), Default Lit | dithered mask |

## M_Terrain (soil chunks)

| Channel | Meaning |
|---|---|
| Color.R | moisture, 0 dry .. 1 saturated |
| Color.G | compaction, 0 loose .. 1 road-hard; undisturbed ground is about 0.45 |
| Color.B | loose depth, 0 .. 1 = 0 .. 0.5 m |
| Color.A | grass cover, 0 .. 1 |
| UV0 | x sand, y clay |
| UV1 | x gravel, y mud |
| UV2 | x bedrock, y coal |
| UV3 | x metal ore weight, y ore kind: 0 iron, 0.5 copper, 1 gold; negative y without ore = carved rock, -(0.02 + 0.36 * how far the spot stands out, 0..1); below -0.5 = skirt |
| Vertex tangent | world direction (XY) of the last blade, tyre or track, sign meaningless; +X if none |

The weights are fractions, already blended over about 50 cm on each side of a border; UV3.y is premultiplied (kind = y / x). **Topsoil = saturate(1 - sum of the other seven weights).**
Blend by height: `w' = max(0, w + height - (max over soils of (w + height) - 0.15))`, normalised.

Vertices are 25 cm apart near the camera, 2 m far away. Relief of 1-10 cm comes from three sources: real
litter instances (`M_Clod`), the height maps (bump offset or 8-16 step parallax occlusion within 12 m) and
normals. Do not use world position offset or displacement: skirts, prints and litter would come apart.

Detail for each soil. Far = 20-200 m, middle = 3-20 m, close = under 3 m.

| Soil | Dry colour (linear) | Rough. | Far | Middle | Close |
|---|---|---|---|---|---|
| Topsoil | 0.30 0.22 0.14 | 0.92 | brown drifts of 15-60 m, darker in hollows | crumb clusters of 5-15 cm, dead leaves, root ends | 0.5-3 cm crumbs, dark humus specks, pale fibres; height 3 cm |
| Sand | 0.52 0.42 0.28 | 0.85 | pale and rusty lenses of 20 m | wind ripples of 8-12 cm, small slip faces | visible grains, sparse mica glints; height 1 cm |
| Clay | 0.42 0.24 0.15 | 0.80 | red and grey layers, horizontal on cut walls | dry: polygonal cracks of 10-25 cm, curled edges; moist: smeared slabs | fine matte skin, hairline cracks, tool gloss; height 2.5 cm |
| Gravel | 0.40 0.38 0.35 | 0.75 | grey, dust-white where driven | stones of 2-6 cm, sorted into patches | each stone its own tint (+-25%), rounded edges, dust between; height 3 cm, deep AO |
| Mud | 0.16 0.11 0.07 | 0.55 | almost black, sky reflections | smooth folds, suction holes, slumped edges | wet film, bubbles, fine cracked skin when drying; height 1.5 cm |
| Bedrock | 0.40 0.38 0.35 | 0.80 | strata of 0.5-2 m, dark water streaks | fracture planes of 20-60 cm, ledges with debris | grain, quartz veins, lichen on old faces only; height 5 cm |
| Coal | 0.05 0.05 0.05 | 0.45 | black band with brown margins | blocky cleats of 5-10 cm | mirror-like facets next to matte ones, brown dust; height 3 cm |
| Iron | 0.35 0.15 0.09 | 0.65 | rust-red bands on grey | banding of 2-8 cm, ochre stains running down | metallic grey grains (metallic 0.6) in rust; height 3 cm |
| Copper | 0.20 0.30 0.24 | 0.60 | green stain visible from afar | malachite crusts in the cracks | blue-green botryoidal skin, brass flecks; height 3 cm |
| Gold | 0.42 0.36 0.24 | 0.55 | pale quartz body in darker rock | white veins of 3-15 cm | sparse flecks of 1-4 mm, metallic 1, colour 1.0 0.72 0.28; height 3 cm |

Avoid visible repetition: sample each texture at two scales (x1 and x0.23) and two rotations, mixed by a
4 m noise; add macro variation of +-12% brightness at 15 m and 60 m.

| Name | Type | Default | Range | Use |
|---|---|---|---|---|
| `DetailScale` | scalar | 1 | 0.25..4 | multiplies all tiling frequencies |
| `NormalStrength` | scalar | 1 | 0..2 | detail normal |
| `HeightStrength` | scalar | 1 | 0..2 | parallax depth |
| `AOStrength` | scalar | 1 | 0..2 | cavities |
| `CloseDistance`, `MiddleDistance` | scalar | 300, 2000 | cm | where the layers fade |
| `WetDarkening` | scalar | 0.55 | 0..0.8 | base *= 1 - WetDarkening * moisture |
| `WetRoughness` | scalar | 0.18 | 0.05..0.5 | roughness at saturation |
| `MarkStrength` | scalar | 1 | 0..2 | scrape and wheel lines |
| `GrassColor` | vector | 0.10 0.16 0.04 | | ground tint under the grass |
| `DryGrassColor` | vector | 0.28 0.24 0.09 | | patches, by 10 m noise |
| `TopsoilColor` ... `GoldColor` | vector | table above | | one per soil |

Reaction to the simulation:

- Moisture: darken; lerp roughness to `WetRoughness` with smoothstep(0.35, 0.95). Above 0.85 fill the low part
  of the height map with a flat, mirror-like film (specular 0.25). Gravel, rock and ores darken half as much.
  Between 0.05 and 0.2 lighten the high parts by 10%: they dry first.
- Compaction: multiply height, normal and crumb contrast by (1 - 0.75 * G), roughness - 0.1 * G. A rolled
  surface must look visibly pressed: stones flush with the fines.
- Looseness (B): height x (1 + B), larger clusters, stronger AO, +8% brightness when dry.
- Marks: streaks along the vertex tangent (noise stretched 20:1, 1-4 cm wide) where
  smoothstep(0.47, 0.55, G) * (1 - rock weight). Fresh cuts carry G = 0.5: fine parallel scrape lines, slightly
  glossy on clay. Roads and ruts carry G > 0.7: longer, softer lines.
- Sharp edges: the slope changes within one 25 cm cell at a cut. Use the screen-space derivative of the world
  normal to lighten and roughen convex edges and darken concave ones.
- Steep faces: triplanar when |normal.z| < 0.6. Cut walls show the layers and vertical tooth marks.
- Grass (A): blend to grass colour over topsoil only, threshold by the height map. It covers the distance where
  tufts are not drawn (over 44 m): match the brightness of `M_Grass`.

## M_Clod (simulated clods and stones, crumbs, droplets, litter)

Instanced irregular meshes, radius 0.25 to 20 cm. Use the same textures and colours as `M_Terrain`.

| Per-instance custom data | Meaning |
|---|---|
| 0 | soil index: 0 topsoil, 1 sand, 2 clay, 3 gravel, 4 mud, 5 bedrock, 6 coal, 7 iron, 8 copper, 9 gold |
| 1 | moisture 0..1 |
| 2 | random 0..1, constant for the life of the piece |
| 3 | radius in m |

Project textures triplanar in **local** space times the radius (local units / 100 * radius = metres), offset by
the random value: patterns must stick to a rolling piece and keep their real size. Parameters:
`ColorVariation` (0.25, brightness spread by random), `BreakContrast` (0.3: freshly broken faces are darker and
moister than the dusty skin; mask by local noise), `WetDarkening` and `WetRoughness` as above.
Clay above moisture 0.5 is smooth with a soft sheen; dry clay is matte with hairline cracks; stones have
individual tints; mud droplets are glossy. AO: darken the lower third by local-to-world up direction.
## M_Water

| Channel | Meaning |
|---|---|
| UV0 | flow velocity in m/s, x and y, -4..4 (not a texture coordinate) |
| UV1.x | depth in m |
| UV1.y | speed in m/s |
| Color.R | turbidity 0..1 (mud or freshly dug bed) |
| Color.A | 1 on wet vertices, 0 on the shore vertices sunk into the bank |

| Name | Type | Default | Range | Use |
|---|---|---|---|---|
| `ClearColor` | vector | 0.03 0.06 0.05 | | deep clear water |
| `MudColor` | vector | 0.20 0.13 0.07 | | mixed in by turbidity |
| `Clarity` | scalar | 1.2 | 0.2..5 m | opacity = 1 - exp(-depth / Clarity * (1 + 6 * turbidity)), min 0.15 |
| `RippleScale` | scalar | 60 | 10..300 cm | wavelength |
| `RippleStrength` | scalar | 0.25 | 0..1 | normal strength, times 0.25 + speed |
| `FoamSpeed` | scalar | 1.6 | 0.5..4 m/s | foam starts here |
| `RainAmount` | scalar | 0 | 0..1 | rain rings; nothing drives it yet |

Two-phase flow map: phase = frac(Time * 0.5), offset world XY by -velocity * 100 * phase, blend two copies
half a period apart. Roughness 0.05, specular 0.25 (water F0). Fade opacity in the last 2 cm of depth for a
soft shore. Foam is white noise streaks, opacity up to 0.7. Still puddles must be mirror-flat.

## M_Grass

UV0: x across the blade, y from root 0 to tip 1. `PerInstanceRandom` varies colour. A tuft is up to 30 cm tall.

| Name | Type | Default | Range | Use |
|---|---|---|---|---|
| `BaseColor` | vector | 0.05 0.09 0.02 | | root |
| `TipColor` | vector | 0.17 0.24 0.07 | | tip; mix 25% of instances to 0.35 0.30 0.12 (dry) |
| `WindStrength` | scalar | 5 | 0..20 cm | world position offset * uv.y^2, travelling noise |
| `WindSpeed` | scalar | 1 | 0..4 | |
| `FadeStart`, `FadeEnd` | scalar | 3200, 4200 | cm | shrink towards the root by camera distance: no pop |

Roughness 0.7, specular 0.2, subsurface colour = 0.6 * base colour. Ambient occlusion lerp(0.35, 1, uv.y).

## M_Dust

Camera-facing quads. UV0 = sprite coordinates 0..1. UV1.x = age 0..1, UV1.y = random seed 1.5..4 per puff.
Color.RGB = dust colour (linear), Color.A = opacity.

| Name | Type | Default | Range | Use |
|---|---|---|---|---|
| `Density` | scalar | 1 | 0..2 | multiplies opacity |
| `SoftDistance` | scalar | 80 | 10..300 cm | Depth Fade: no hard line on the ground |

Opacity = Color.A * Density * smooth radial falloff (0 before the edge) * 3D noise (offset by the seed, drifting
with age) * depth fade. Soft billows, never visible discs.

## M_Print (tyre and track prints, strips 1.2 cm above the soil)

UV0.x across the strip 0..1, UV0.y distance along it in metres. UV1.x kind: 0 tyre, 1 crawler track, 2 smooth
drum. UV1.y width in m. UV2 = direction of travel in world XY (unit). UV3.x = moisture.
Color.RGB = soil colour, already darkened by moisture; Color.A = strength 0..1.

| Name | Type | Default | Range | Use |
|---|---|---|---|---|
| `LugPitchTyre` | scalar | 0.16 | 0.05..0.4 m | distance between lugs |
| `LugPitchTrack` | scalar | 0.20 | 0.1..0.4 m | distance between grouser bars |
| `Depth` | scalar | 1 | 0..2 | normal strength |

Tyre: chevron bars, left half offset by half a pitch, about 35% bar. Narrow strips (width < 0.2) are bike tyres:
use a pitch of 0.05 m in square blocks. Track: straight bars across, 12% of the pitch, with the shoe plate flat
between. Drum: flat, only faint cross lines. Pattern normals are along the travel direction: rotate them by UV2
into tangent space. Base colour = Color.RGB * lerp(1, 0.65, pattern). Roughness 0.85 dry to 0.3 wet.
Opacity mask = Color.A * pattern (soft edges at x < 0.05 and x > 0.95) through `DitherTemporalAA`.

## Water and wet soil (29/12; replaces what is said above about these channels)
- Soil mesh: `UV2.y` = wet (1 under water or just out of it). Coal is now the fourth ore kind: `UV3.y / UV3.x` = 1.5. M_Volume keeps coal in `UV2.y`.
- Water mesh: `UV0` flow m/s, `UV1` depth and speed, `UV2.xy` + `UV3.x` colour of the soil in the water, vertex colour R silt, G white water, B bog, A wet cell.
- Dust mesh: `UV2.x` = 1 for spray (short soft distance).
- Code and materials belong together: with the old M_Terrain wet ground is drawn as coal.

Vertex colour R, G, B of the soil mesh (moisture, compaction, loose) are spread over 3x3 cells, like UV2.y. M_Water moves its own mesh (world position offset) by the standing waves of `FWaves`; the pixel normal uses the same function. Dust mesh UV2.y: 1 mist, 0 a burst of drops (only with UV2.x = 1). A change of a line of M_Terrain that `build_volume.py` patches must be made there too.