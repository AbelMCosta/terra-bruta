# Creates the soil Data Assets in /Game/Terra/Soils: one per material and DA_Soils, which lists them.
# Existing assets keep their values, because people edit them. SOILS_RESET=1 in the environment puts the defaults back.
# Run: UnrealEditor-Cmd <uproject> -run=pythonscript -script=build_soils.py
import os
import unreal

PATH = "/Game/Terra/Soils"
NAMES = {"TOPSOIL": "DA_Earth", "SAND": "DA_Sand", "CLAY": "DA_Clay", "GRAVEL": "DA_Gravel", "MUD": "DA_Mud", "BEDROCK": "DA_Bedrock",
         "COAL_ORE": "DA_Coal", "IRON_ORE": "DA_Iron", "COPPER_ORE": "DA_Copper", "GOLD_ORE": "DA_Gold", "RUBBLE": "DA_Rubble"}
reset = os.environ.get("SOILS_RESET") == "1"
lib = unreal.EditorAssetLibrary


def asset(name, cls):
    full = PATH + "/" + name
    if lib.does_asset_exist(full):
        return lib.load_asset(full), False
    factory = unreal.DataAssetFactory()
    factory.set_editor_property("data_asset_class", cls)
    made = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, PATH, cls, factory)
    if not made:
        raise RuntimeError("could not create " + full)
    return made, True


new = 0
materials = {}
for key, name in NAMES.items():
    soil = getattr(unreal.TerraSoil, key)
    a, made = asset(name, unreal.TerraSoilMaterial)
    if made or reset:
        a.reset_to(soil)
        new += 1
    if not lib.save_loaded_asset(a, only_if_is_dirty=False):
        raise RuntimeError("could not save " + name)
    materials[soil] = a
library, made = asset("DA_Soils", unreal.TerraSoilLibrary)
library.set_editor_property("materials", materials)
if not lib.save_loaded_asset(library, only_if_is_dirty=False):
    raise RuntimeError("could not save DA_Soils")
unreal.log("TERRA_ASSETS soils: {} materials, {} written with the default values".format(len(materials), new))