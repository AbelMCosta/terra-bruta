# Mods: structure and rules

User decision (2026-12-25): the game may be published on Steam with community mods (Workshop), so content
is kept as data, separate from code, from now on. The Workshop connection itself comes later.

## What works today

A mod is a folder `Mods/<name>/` with a `game.json` holding only what it changes. Same format as
`Data/game.json`, applied after it in alphabetical order:

```json
{
  "format": 1,
  "shop": { "Dozer": { "name": "Buldózer Teste", "price": 30000 } },
  "price_per_tonne": { "GoldOre": 1200 }
}
```

It can change names, descriptions, prices, tank costs and material prices. It cannot yet add anything new.

Translations: the game speaks English, French, Spanish and Portuguese (`Data/lang/<code>.json`). A mod can correct any
text with `Mods/<name>/lang/<code>.json`, same format, holding only the texts it changes.

## Next steps, in this order

1. Vehicle numbers (`TerraCore/Vehicle/VehicleSpec.cpp`) and soils (`TerraCore/Terrain/TerrainSoil.cpp`),
   already tables in code, read from data files with the same rules.
2. Vehicles, soils and missions identified by text ids, in saves too, so that a mod can add new ones.
   Today they are fixed enums.
3. Models, materials and sounds from mods, as Unreal content packs (.pak).
4. Maps from data. 5. Steam Workshop: publish, subscribe, a mods page in the menu.

## Rules for every agent

- New balance numbers, names and texts of content go to a data file, not to code.
- Every text a player sees is a `LOCTEXT` in Portuguese, never `FText::FromString`. After adding or changing one, run
  `Tools\check_lang.ps1` (it rewrites `pt.json` and lists what is missing) and add the en, fr and es texts.
- Refer to content by a stable text id; never reuse or rename an id.
- Mods are files from strangers: data only, never code. Check type, range and size of every value; report
  and ignore bad ones; never use a path that a mod gives without keeping it inside the mod's own folder.
- In multiplayer, all players must have the same mods.
