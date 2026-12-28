# Character materials (`/Game/Terra/Character/`)

Built by `Tools/Editor/build_character.py`, in the game's stylised look. C++ (`TerraHumanComponent.cpp`) loads each
one by name and makes one dynamic instance per draw group. A missing asset falls back to `BasicShapeMaterial`
with a flat colour: only a safety net.

## Parameters

| Name | Type | Set on | Meaning |
|---|---|---|---|
| `Color` | vector | all | colour of slot 0 (skin, eye white, hair, jacket, straps, helmet, tape, lens) |
| `Color1`, `Color2` | vector | fabric, leather | slot 1 (trousers, gloves) and slot 2 (shirt under the vest, boots) |
| `LipColor`, `StubbleColor` | vector | skin | lips; shaved head and short beard |
| `IrisColor` | vector | eye | iris |
| `Dirt`, `Wetness` | scalar 0..1 | all | mud and water on the person |

## Mesh data

`ProceduralMeshComponent` skinned on the CPU, one section per draw group and detail level: skin, eye, hair,
fabric, leather, plastic, reflective, lens. Levels: full (camera under about 2 m, and portraits), about third
person distance, far (beyond about 15 m); the coarse ones are clustered from the full one.

| Channel | Meaning |
|---|---|
| UV0 | unwrapped, 1 UV unit = 1 metre. Eyes: 0..1 around the eyeball centre, 1 unit = 25 mm, facing forward |
| UV1.x | 1 lips, 2 the line between the lips, below 0 stubble (amount = -value) |
| UV1.y | 1 fingernails |
| UV2.x | below 1.5 random per vertex; 2..3.5 a hair lock (value - 2 = its random); above 3.5 brows, lashes, mouth line |
| UV3.x | colour slot inside the group: 0, 1 or 2 |
| Vertex R | dirt exposure: 1 at the boots, about 0.15 at the head |
| Vertex G | how much the surface faced up in the bind pose |
| Vertex B | cavity, 1 open (softened on the face) |
| Vertex A | skin: blush (cheeks, nose, ears, knuckles). Cloth, leather, tape: wear |
Common layering, all materials except eye and lens:

- Mud: `DirtMask = saturate((Dirt * R * (1.4 - B) - Noise) * 4)`, colour (0.085, 0.052, 0.028), roughness 0.95,
  with a little normal height from the same noise (clumps about 1 cm).
- Dry dust: `Dirt * G * 0.35` blended towards (0.25, 0.19, 0.12).
- Wet: base colour x (1 - 0.45 * Wetness * porosity), roughness towards 0.12, a little more where G is high.
- Ambient occlusion: `lerp(0.35, 1, B)`.

Noise and normal textures must be tileable and sampled with UV0 multiplied by (tiles per metre).

## Materials: far / middle / close

"Far" is above 8 m, "middle" 1.5 to 8 m, "close" under 1.5 m.

### `M_TC_Skin` (skin, lips)
Subsurface, specular 0.3. Smooth warm gradients: no freckles, mottling or pore grain (they read as stains).
- Far: `Color`, soft blush from A. Middle: cavity tint, lips and mouth line.
- Close: a very faint normal, stubble dots, nails glossy and pink with a dirt line when muddy.

### `M_TC_Hair` (locks, brows, lashes, beard)
Opaque solid shapes, roughness 0.5, specular 0.3.
- Far: `Color`. Middle: soft stripes along V. Close: a shallow combed normal; locks lighten towards the tip.

### `M_TC_Eye`
Clear coat, roughness 0.08. Everything painted from the distance r to the centre of UV0: white shading to pink
at the rim, shadow of the upper lid, iris 6.5 mm with dark ring and lighter lower half, pupil 2.9 mm, two catch
lights (also emissive, so the eyes stay alive in shade). Ignores `Dirt`.
### `M_TC_Fabric` (upper garment, trousers, shirt under the vest)
Cloth shading model, roughness 0.9, porosity 1.
- Far: `Color`, fading blotches at 3 per metre (+-8 %), AO from B so that the modelled folds read.
- Middle: twill weave normal and albedo at 450 per metre (diagonal for trousers, which arrive with a blue
  `Color`: add denim two-tone threads), crease normal at 25 per metre; wear (A) lightens by up to 25 % and desaturates.
- Close: individual threads at 450 per metre with normal strength 0.6, fuzz colour at grazing angles,
  frayed light threads where A > 0.6, grime gathering where B is low.

### `M_TC_Leather` (gloves, boots, soles, belt, straps, laces, zip, knee pads, sunglasses)
Default Lit, porosity 0.5.
- Far: `Color`, roughness 0.65.
- Middle: crease normal at 60 per metre, wear (A) exposes a lighter, rougher nap (roughness 0.8).
- Close: pebble grain normal at 500 per metre, scratches (stretched noise, random direction) stronger with A,
  darker polish in cavities.

### `M_TC_Plastic` (hard hat, cap, motocross helmet)
Clear coat, roughness 0.25, specular 0.5, porosity 0.
- Far: `Color`, mud as large blotches.
- Middle: sun fading at 5 per metre, scuffed roughness patches (0.45).
- Close: orange-peel normal at 250 per metre, fine scratches at random angles, dust in cavities.

### `M_TC_Reflective` (vest bands, safety glasses rims)
Metallic 0.6, roughness 0.35, emissive `Color * 0.08`.
- Far: bright band.
- Middle: emissive and base reduced by mud; slight waviness normal at 30 per metre.
- Close: glass-bead grid at 900 per metre (sparkle through roughness), stitched border noise, cracks where A is high.

### `M_TC_Lens` (motocross goggles)
Opaque or translucent dark tint, roughness 0.04, two-sided off.
- Far: tint from `Color` with strong Fresnel.
- Middle: colour shift with view angle (iridescent orange to blue).
- Close: thin scratches, mud splats from `Dirt` (round spots at 60 per metre), water beads normal from `Wetness`.
## Motion capture on foot
`TerraHumanMocapData.inl` holds rotations and foot/pelvis positions sampled from the unarmed mannequin animations shipped with Unreal Engine 5.9 (`Templates/TemplateResources/High/Characters/Content/Mannequins/Anims/Unarmed`: MM_Idle, walk and jog in 8 directions, MM_Jump, MM_Fall_Loop, MM_Land; the jump, fall and landing poses are now computed in code and those three clips are baked but unused). Source: local engine install, nothing downloaded. Licence: Epic Games engine content under the Unreal Engine EULA, usable only in Unreal Engine products. Regenerate with `Tools/Editor/human/mocap_bake.py` after copying the Mannequins folder into the project content; the copy is not part of the game.
