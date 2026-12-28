# Creates the empty persistent level the game boots into. Terrain, lighting, props and
# vehicles are all spawned from C++ by the game mode, so the map only has to exist.
# Run headless: UnrealEditor-Cmd TerraBruta.uproject -run=pythonscript -script=build_map.py
import unreal

MAP = "/Game/Terra/Maps/Valley"

if unreal.EditorAssetLibrary.does_asset_exist(MAP):
    unreal.log("TERRA_ASSETS map: already exists")
else:
    levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    if not levels.new_level(MAP):
        raise RuntimeError("could not create " + MAP)
    if not levels.save_current_level():
        raise RuntimeError("could not save " + MAP)
    unreal.log("TERRA_ASSETS map: created")
