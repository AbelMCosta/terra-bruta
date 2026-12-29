# Terra Bruta: architecture and rules for every agent

Original game (own name, code, art, map, texts) with the same *mechanics* as Dirt Town: heavy
machines, a fully deformable layered terrain, road building, mining, side missions, dirt bikes.
Never copy its name, logo, models, map or texts. No real manufacturer names or logos either. Machine shapes should follow the real machines closely; only the names are parodies.

Target: Unreal Engine 5.9, Windows, 60 fps on an RTX 3060 Ti / Ryzen 9 5900X at 1440p.

## Layers

- `Source/TerraCore`: pure C++17, **no Unreal includes**. All simulation: terrain, water, rigid
  bodies, terramechanics, vehicles, character movement. Testable without the engine.
- `Source/TerraBruta`: Unreal module. Rendering, input, sound, UI, missions, saving. It never
  re-implements simulation. **Chaos physics is not used for gameplay**; Unreal meshes have no collision.
- `Tools/Editor/build_<area>.py`: Unreal editor Python that creates materials/assets under
  `/Game/Terra/<Area>/`. C++ must work (plain fallback look, log a warning) if an asset is missing.

Units and axes: see `TerraMath.h`. Conversions: only through `TerraUnits` in `TerraTypes.h`.
Threading: core is called from the game thread only; it may parallelise internally.

## Ownership: write ONLY in your own folders

| Agent | Folders |
|---|---|
| Terrain | `Source/TerraCore/Terrain`, `Source/TerraBruta/Terrain`, `Tests/test_terrain.cpp`, `Tools/Editor/build_terrain.py` |
| Physics | `Source/TerraCore/Physics`, `Source/TerraBruta/Physics`, `Tests/test_physics.cpp`, `Tools/Editor/build_props.py` |
| Vehicles | `Source/TerraCore/Vehicle`, `Source/TerraBruta/Vehicles`, `Tests/test_vehicle.cpp`, `Tools/Editor/build_vehicles.py` |
| Character | `Source/TerraCore/Character`, `Source/TerraBruta/Character`, `Tests/test_character.cpp`, `Tools/Editor/build_character.py` |
| Gameplay | `Source/TerraBruta/Game`, `Tools/Editor/build_map.py` |
| Interface | `Source/TerraBruta/UI` |
| Integrator | everything else: contract headers, `.uproject`, `*.Build.cs`, `Config`, `docs`, `Tools/*.ps1` |

Contract headers (`TerraMath.h`, `ITerrain.h`, `IPhysics.h`, `IVehicle.h`, `TerraTypes.h`,
`TerraWorldSubsystem.*`) are read-only. If one is wrong or insufficient, say so in your final
report; do not edit it and do not work around it silently.

## Cross-area Unreal classes (exact names and public signatures)

```cpp
// Vehicles/TerraVehicleActor.h  (Vehicles agent)
class ATerraVehicleActor : public APawn {
  ETerraVehicle VehicleType;                       // set before FinishSpawning
  terra::IVehicle* Core() const;                   // null after ReleaseSimulation
  void ReleaseSimulation();                        // destroys the core vehicle
  APawn* Driver() const;                           // character inside, or null
  bool Enter(class ATerraCharacter* Who);          // possesses this pawn; false if occupied
  void Exit();                                     // gives control back to the character
  void SetPaint(const FLinearColor& Color);
  FTransform SeatTransform() const;                // world
};
// Character/TerraCharacter.h  (Character agent)
class ATerraCharacter : public APawn {
  void ApplyLook(const FTerraCharacterLook& Look);
  const FTerraCharacterLook& Look() const;
  void SetSeated(ATerraVehicleActor* Vehicle);     // null = standing up
  ATerraVehicleActor* NearestVehicle() const;      // in interaction range, or null
};
// Game/TerraGameSubsystem.h  (Gameplay agent). UWorldSubsystem.
class UTerraGameSubsystem : public UTickableWorldSubsystem {
  int32 Money() const;
  bool Spend(int32 Amount);  void Earn(int32 Amount, const FText& Reason);
  const TArray<FTerraShopItem>& Shop() const;   bool Buy(FName ItemId);
  const TArray<FTerraMission>& Missions() const; bool StartMission(FName Id);
  void Notify(const FText& Message, bool bWarning = false);
  bool SaveGame(int32 Slot);  bool LoadGame(int32 Slot);  bool HasSave(int32 Slot) const;
  void SetWeather(float RainMmPerHour);
  float TimeOfDay() const;                         // hours 0..24
  const TArray<FTransform>& GradeStakes() const;   void AddGradeStake(const FTransform& T);  void ClearGradeStakes();
  FTerraCharacterLook PlayerLook;                  // edited by the UI, then OnLookChanged
  FTerraOnMoney OnMoney;  FTerraOnNotice OnNotice;  FTerraOnChanged OnMissionsChanged;  FTerraOnChanged OnLookChanged;
};
// Game/TerraGameMode.h, Game/TerraPlayerController.h  (Gameplay agent)
class ATerraPlayerController : public APlayerController {
  void SetMenuOpen(bool bOpen);                    // cursor + input mode
};
// UI/TerraHUD.h  (Interface agent). Slate only, created from C++, no UMG assets.
class ATerraHUD : public AHUD {
  void TogglePause(); void ToggleShop(); void ToggleMissions(); void ToggleCharacterEditor(); void ToggleMap();
};
// Terrain/TerraTerrainActor.h (Terrain agent), Physics/TerraPropsActor.h (Physics agent)
class ATerraTerrainActor : public AActor {};       // spawned once by the game mode after StartSimulation
class ATerraPropsActor : public AActor {};         // same: trees, rocks, logs, ropes; reads Scatter()
```

Input: legacy-free. Enhanced Input, with actions and mapping contexts created in C++
(`NewObject<UInputAction>`), so no input assets. Vehicle input lives in Vehicles, on-foot input in
Character, menu keys in Gameplay. Keyboard, mouse and gamepad.

Multiplayer (4 players) is phase 2. Phase 1 must not block it: keep state changes behind the
functions above, no hidden globals, and keep the core deterministic for a given input sequence.
Rules that keep it possible (design in `Source/TerraBruta/Net/ESTADO.md`):
- Game rules use `Vehicle->Driver()`, never `GetFirstPlayerController()`.
- The ground changes only through `ITerrain`; a machine's important state lives inside `Machine`.
- Tree, bush and rock lists are never reordered and entries never deleted.
- Money and missions change only through `UTerraGameSubsystem`.

A new build mirror must not copy `Intermediate` or `Binaries` from another one: `Makefile.bin` holds
absolute paths, so the build would silently go to the original mirror.

## What the game must do (the supervisor checks every line)

1. Dig, push, carry and pile soil anywhere, persistent, saved with the game.
2. Layered materials with different behaviour: topsoil, sand, clay, gravel, mud, bedrock, ores.
3. Slopes collapse at their angle of repose; volume/mass is conserved.
4. Moisture changes grip and soil movement; rain makes puddles and streams; water flows and drains.
5. Machines: dozer, wheel loader, excavator, articulated truck, compactor, dirt bike, trailer.
6. Realistic drive: engine torque curve, gearbox/converter, differential, slip, ruts, sinkage, load transfer.
7. Hydraulics limited by pressure: tools stall when the soil is too strong.
8. Auto-grade along stakes, with slopes and curves.
9. Trees and bushes fall and get crushed; rocks are pushed, drilled, broken into gravel.
10. Tow chain/rope between bodies; realistic hitch for trailers and implements.
11. Leave the vehicle; walk and climb on terrain and on machines.
12. Economy: extract and sell ore, missions, buy machines and conveyors, delivery fee.
13. Side missions: build and race a bike track, cliff jump with the truck, crush rock for roads,
    drain a bog, build a haul road.
14. Character customisation.
15. Interface: HUD, telemetry, shop, missions, map, pause, save, settings, character editor. pt-PT texts.
16. Beautiful stylised graphics (see "Art direction"): Lumen, distinct soil per material, wetness, dust, flying clods, tracks and ruts.
17. 60 fps at the target spec.

## Priority number one: digging must feel real (the user's words: "the most important thing")

When any trade-off appears, digging wins over everything else in this document except stability.

1. **Grain sizes.** Broken soil is a mix, never one kind of particle: large clods (10-40 cm), lumps
   (3-10 cm), crumbs and stones (0.5-3 cm) and fines/dust. The mix depends on material and moisture:
   dry sand has no clods and pours; moist topsoil crumbles; wet clay comes off in big sticky slabs;
   gravel is loose stones; dry fines raise dust and wet soil raises none; mud splashes and smears.
2. **Clods behave.** They leave the cutting edge with the tool's motion, roll and bounce, split on hard
   impact according to cohesion and moisture, come to rest at the repose angle, then merge into the
   terrain. Their mass is part of the conservation check.
3. **Cutting.** Soil fails ahead of the tool as a rising wedge, cracks, and curls up the blade or into
   the bucket. The bucket fills from the lip to the back, heaps at the soil's own repose angle, and
   spills what does not fit.
4. **Dumping.** Material leaves as a stream that starts at the lip, spreads by material (sand flows,
   clay drops in lumps and partly sticks), and builds a cone with coarse pieces rolling to the foot.
5. **Banks.** Undercut faces hold according to cohesion, then collapse as slabs that break up. Loose
   slopes keep trickling for a moment after being disturbed.
6. **Resistance.** Force on the tool rises with depth, cohesion, compaction and width; the player feels
   it as engine load, slower hydraulics and the machine being dragged or lifted.
7. **Particle budget.** Clods and lumps are simulated in the core (thousands active); smaller grains are
   visual only, emitted from the measured cut volume and speed, never at random.

## Art direction (user decision, 2026-12-25; replaces "ultra-realistic graphics")

- Stylised and cohesive rather than photo-real: "beautiful, with nice lighting and good textures" matters
  more than realism "without love". The look only: physics and digging stay as realistic as possible.
- Tall thick grass that stands out, dark at the root and light at the tip; stones, clods and banks with
  real relief that casts shadows; nothing that reads as a smooth texture.
- Few, warm, chosen colours; warm sun, cool shade; clear contrast between grass, soil, rock and machines.
- The reference game shows the qualities wanted. Its models, textures, map and names are never copied.

## Visual bar (the user's explicit demand: never settle for basic textures)

- Nothing ships with a flat colour, an engine basic shape or a default material.
- Every surface has albedo, normal, roughness and ambient occlusion with detail at three distances:
  far (macro variation), middle (material structure) and close (grain, scratches, fibres).
- Surfaces react to the simulation: wet, dusty, muddy, worn, compacted.
- Improvement loop for everything visible: render it in the engine, look at the screenshot close up
  and from afar, name its three worst flaws, fix them, render again. At least three rounds, and it
  goes on while a round still brings a visible gain within the 60 fps budget.
- The supervisor compares before/after screenshots and sends back anything that looks basic.

## Ready for mods (user decision, 2026-12-25)

Content is data, separate from code: names, prices, balance numbers and texts go to `Data/`, content is named
by stable text ids, and mods in `Mods/<name>/` override it. Rules, state and next steps: `docs/MODS.md`.

## Loose soil as grains: the calls machines make

Grains are on by default (console `terra.Grains`; `-TerraNoGrains` starts without them). How many depends on the
processor: about 15,000 with 10 solver threads, 8,100 with 4, 2,400 with 1. A heap turns into terrain as a whole once it
lies still, never while soil still lands on it; what touches a tool or lies in a bucket or bed stays loose.

`Terrain/ToolSurfaces.h` (core). `ITerrain.h` is unchanged. Without grains the calls do nothing, and `CutEdge`,
`Deposit` and `Compact` behave as before; with grains they feed and read them by themselves:

- `CutEdge`: what is cut and not picked up becomes grains in front of the face; grains behind the edge go into
  `picked`; `surcharge` and `pushedVolume` include the heap of grains. For a blade (`EdgeStroke::capacity` 0; a
  full bucket passes a tiny positive value) loose soil in front that lies between firm soil counts as cut depth:
  a blade deep in a heap meets resistance and the machine slows down or stalls.
- `Deposit`: falls as grains from `pos`. `Compact`: grains under a tyre or track become ground, so wheels and
  tracks need no new call. At 90 % of the grain limit everything goes through the columns, as without grains.
- `TotalMass()` includes the grains; `Save()` and `SaveLater()` write them as terrain and leave the live ones as they are (`LaidDown` in `GrainSim.h`).

- `Sample()`: `compaction` and `looseDepth` count grains lying on the column, so the force model sees the same
  ground strength in both modes. `HeightAt()` does not include grains.

Rules of the grain solver that keep a pushed heap calm (28 Dec, checked by `Tests/test_blade.cpp`):

- Overlap that a blade squeezes into the soil is released by moving grains, not as speed, except for what carries the
  weight of the soil above the contact. Speed would add up from grain to grain and throw soil many metres.
- Where a tool works, soil is loosened gradually (at most 600 new grains a step), a heap does not merge back while the
  tool is in it, and what merges is laid where it lies. No soil waits in hidden stores to come down on one column.
- Grains grow a little when much soil is moving, and hidden small ones join, so the budget is not used up.
- A resting lump melts into the ground over several steps (`CrumbleClod`): no cell rises more than 0.03 m a step by it,
  0.08 m under a wheel or track.
- A grain that parts already gets no more speed from an overlap, and the weight above a contact counts sideways only by
  `kSideways` (0.4, earth pressure at rest).
- An edge carries along only grains above it (`Scrape`). New grains lie inside the soil they came from; a column gives at
  most 0.3 m of soil a step (`LoosenAhead`) and takes back only what fits under the heap that is seen (`MergeHeaps`).
- Soil takes its time to fall: sliding soil, and soil that a blade cuts while there is no room for grains, raises a
  column by at most 0.06 m a step (`Terrain::Raised`); mud flows freely. Without it a hole behind the blade filled by
  up to 1.5 m between two pictures.
- A machine buried on its side or back is lifted out at about 1 m/s (`Machine::ApplyHull`). Its hull points used to
  push like springs, and soil sliding over an overturned dozer shot it out at over 20 m/s.
- Auto-grade gives way to a load that stops the machine, but lifts the edge at most 0.5 m above the ground under the
  tracks (`Machine::Dozer`). Without the limit it left a ramp behind the blade, climbed it and tipped over the crest.
  In front of a heap that is too high it stands and pushes: the driver cuts it in slices.
- Ground does not jump up inside a machine. Tracks rest on `HeightAt()`: a heap that became ground round them threw
  the dozer up. Machines with a tool give their body to `MoveTool` too (`ToolPart::body`; not roller, bike and
  trailer). Merging grains and soil laid ahead of a blade stop at its underside (`GrainSim::Under`,
  `Terrain::RoomUnder`) and go on when it has left; sliding soil only trickles in, except mud, which flows. `Compact`
  still lifts a track a centimetre at a time.

Vibrating roller (28 Dec, `VibrateSoil` in `ToolSurfaces.h`, called by `Machine::PressSoil`): the weight alone decides how
deep the drum sinks; the blows of the eccentric only pack, deeper and faster, so more passes never plough the road.
`Tests/test_passes.cpp` drives every machine over a 5 m road and applies the check of the haul road mission.
- The steps of a long frame are cut by the number of contacts: the grains fall behind the clock a little, the next
  frame does not get longer.
- A column holds four loose soils (two before, and a third one was turned into another). Saves have format 4; format 3
  still loads.

`-TerraPush=<folder>` shows a dozer driving fast into a bed with a heap (`Terrain/TerraPushScene.h`).
What machines call (done by the vehicles agent in `Vehicle/VehicleSoil.cpp`, `TouchSoil` and `Gather`):

| Call | When |
|---|---|
| `MoveTool(terrain, this, parts, n)` | once per physics substep, BEFORE `CutEdge`: every plate of blade, bucket or bed, same order each time |
| `ShellParts(...)` | optional helper: plates from a bucket outline |
| `CatchSoil(terrain, box, half, room, load)` | a bed takes the grains inside a box (at least 0.25 m high) as load |
| `GrainRoom(terrain)` | loose m3 that `Deposit` still turns into grains; ask before each pour |
| `PourSoil(terrain, pos, radius, vel, load)` | `Deposit` for soil that leaves with a speed of its own |

A lid on a bucket depends on its load, not on `Room()`: an empty bucket whose mouth points outwards must stay open.
Check with `Tools\test_core.ps1 -Test vehicle` and `-Test grain_vehicle` (`-Dirs Terrain,Physics,Vehicle`); the
second runs the same checks on terrains with grains.
## Running water and wet soil

`Terrain/TerrainErosion.cpp`, called by `StepWater`; `Terrain::SoakBanks` in `TerrainWater.cpp`.

- The bed gives way where the shear stress of the flow (Manning) is above a critical value per soil and compaction. Soil
  with binder goes at a rate per Pa above it, sped up like the weather (`kHydroSpeed`); sand and gravel go as fast as the
  stream can carry them (Engelund and Hansen), in real time. Rock never goes. Turf holds 100 Pa more.
- **Only disturbed cells (`Grid::touched`) erode or are woken by soaking.** Without this every storm reshapes the map
  (`Tests/test_rain.cpp` counts the disturbed cells).
- Soil in the water (`silt`, kg/m2 per soil) moves with the fluxes of the water. A save lays it on the bed; the format is still 4.
- The foot of a bank is washed out and what stands above falls: slabs with binder, grains trickle (`Undercut`).
- Water soaks into banks; `TerrainCollapse` sees the weaker soil. What is lost to the depth from flowing or deep water runs in
  real time, not at the speed of the weather.
- For the look, `TerrainVertex`: `wet`, `silt`, `siltSoil`, `foam`, and `flowX/flowY` as before.

`Tests/test_water.cpp` checks, `Tests/test_breach.cpp` prints a breach over time.

## Digging areas
Seven sites from the generator (`MapPoi`: WetGround x2, DryGround x2, SandGround, GravelPit, StonyGround), after the older
sites in the list. Moisture also varies over the rest of the map. Each column has a ground water value derived from the
generator, so it is not saved and the areas keep their character through rain and sun; a bed of sand or gravel over 1 m
thick drains. A face in sand or gravel only counts the strength of the layers it cuts. Generator version 4: older saves
are refused with a message.
Check with `Tools\test_core.ps1 -Test areas -Dirs Terrain,Physics,Vehicle -Parts 4`; pictures with
`-TerraAreaShots=<folder>` (`-TerraAreaOnly=n`). The materials come from `build_terrain.py` and `build_props.py`.
## Cliffs and mountains
Ledges, joints and broken edges are part of the generated ground (`TerrainGen.cpp`), so machines feel them. `TerraRockFace.cpp`
adds a carved skin to the drawn mesh: at most about 0.29 m from the felt ground on faces, about 6 cm on ledges. Its block
pattern and `S.Block` in `build_terrain.py` are the same function: change both together. Blocks at the foot are ordinary
scatter rocks with physics. Earth on the crags must pass `EarthHolds`, the rule of `Terrain::CollapseCell` with a margin;
the check "Crags" in the terrain test touches every such cell and none may slide.
## Quality rules

- Compile clean at `/W4`. No TODOs, stubs or fake results; report honestly what is missing.
- Core code comes with tests that assert physical behaviour. Run with `Tools/test_core.ps1`.
- Unreal code cannot be compiled until the engine is installed: stick to APIs you are sure exist in
  5.4+, prefer simple ones, and list in your report every API you are unsure about.
- `std::unique_ptr` and `std::vector` are fine at the core boundary; use Unreal containers elsewhere.
- Paths here are long (Windows 260 limit): keep file names short, no deep subfolders.
