# Weather materials: /Game/Terra/World/M_Rain, a faint lit streak.
# Run: UnrealEditor-Cmd <uproject> -run=pythonscript -script=build_world.py -RenderOffscreen -AllowCommandletRendering
import unreal

PATH, NAME = "/Game/Terra/World", "M_Rain"
lib = unreal.MaterialEditingLibrary
full = PATH + "/" + NAME
if unreal.EditorAssetLibrary.does_asset_exist(full):
    mat = unreal.EditorAssetLibrary.load_asset(full)
    lib.delete_all_material_expressions(mat)
else:
    mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, PATH, unreal.Material, unreal.MaterialFactoryNew())
if not mat:
    raise RuntimeError("could not create " + full)
mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
mat.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_VOLUMETRIC_NON_DIRECTIONAL)
mat.set_editor_property("enable_responsive_aa", True)  # thin and fast: keep it out of the temporal history
lib.set_base_material_usage(mat, unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)

colour = lib.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -400, 0)
colour.set_editor_property("constant", unreal.LinearColor(0.75, 0.8, 0.85, 1.0))
lib.connect_material_property(colour, "", unreal.MaterialProperty.MP_BASE_COLOR)
opacity = lib.create_material_expression(mat, unreal.MaterialExpressionConstant, -400, 200)
opacity.set_editor_property("r", 0.3)
lib.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY)
lib.recompile_material(mat)
if not unreal.EditorAssetLibrary.save_asset(full):
    raise RuntimeError("could not save " + full)
unreal.log("TERRA_ASSETS world: done")