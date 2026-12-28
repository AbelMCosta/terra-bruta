# Run after cloth.py: rebuilds heads and workers on skeletons of our own, so that the game loads them without the plugin.
import unreal

DIR = "/Game/Terra/Character/Human"
eal = unreal.EditorAssetLibrary
GA = unreal.GeometryScript_AssetUtils


def log(s):
    unreal.log("MHPROBE " + s)


def skeleton(name, source):
    path = DIR + "/" + name
    if not eal.does_asset_exist(path):
        assert eal.duplicate_asset(source.get_path_name(), path), path
    return unreal.load_asset(path)


MESHES = [("%s%d_Head" % (s, n), "SKEL_Human_Head") for s in "MF" for n in range(1, 6)]
MESHES += [("%s_Worker%d" % (s, n), "SKEL_Human_Body") for s in "MF" for n in range(3)]
for asset, own in MESHES:
        path = "%s/%s" % (DIR, asset)
        if not eal.does_asset_exist(path):
            assert own == "SKEL_Human_Head", path  # every body has to be there
            continue
        mesh = unreal.load_asset(path)
        current = mesh.get_editor_property("skeleton")
        if current and current.get_path_name().startswith(DIR):
            continue
        assert current, path
        target = skeleton(own, current)
        dm = unreal.DynamicMesh()
        GA.copy_mesh_from_skeletal_mesh(mesh, dm, unreal.GeometryScriptCopyMeshFromAssetOptions(), unreal.GeometryScriptMeshReadLOD())
        materials = {m.material_slot_name: m.material_interface for m in mesh.materials}
        count = len(mesh.materials)
        temp = path + "_own"
        opts = unreal.GeometryScriptCreateNewSkeletalMeshAssetOptions()
        opts.set_editor_property("materials", materials)
        opts.set_editor_property("enable_recompute_normals", False)
        opts.set_editor_property("enable_recompute_tangents", True)
        opts.set_editor_property("use_mesh_bone_proportions", True)  # the joints of this person, not of the skeleton
        unreal.GeometryScript_NewAssetUtils.create_new_skeletal_mesh_asset_from_mesh(dm, target, temp, opts)
        assert unreal.load_asset(temp), temp
        mesh = None
        assert eal.delete_asset(path), path
        assert eal.rename_asset(temp, path), path
        made = unreal.load_asset(path)
        eal.save_loaded_asset(made, False)
        log("%s: own skeleton, %d of %d material slots" % (path, len(made.materials), count))
    # A renamed asset leaves a redirector behind only if something referred to it; nothing does.

for name in ("SKEL_Human_Head", "SKEL_Human_Body"):
    s = unreal.load_asset(DIR + "/" + name)
    if s:
        for prop in ("compatible_skeletons", "preview_skeletal_mesh", "additional_preview_skeletal_meshes", "asset_user_data"):
            try:
                s.set_editor_property(prop, None if prop == "preview_skeletal_mesh" or prop.startswith("additional") else [])
            except Exception as error:
                log("%s keeps %s: %s" % (name, prop, error))
        eal.save_loaded_asset(s, False)
# The heads come with materials of the MetaHuman plugin: ours go on every one of them.
HEAD = {"eyelash": "M_Human_Lash", "eyeshell": "M_Human_Hidden", "cartilage": "M_Human_Hidden", "saliva": "M_Human_Hidden",
        "eyeEdge": "M_Human_Hidden", "lacrimal": "M_Human_Hidden", "fluid": "M_Human_Hidden", "teeth": "M_Human_Teeth", "eye": "M_Human_Eye"}
for who in [s + str(n) for s in "MF" for n in range(1, 6)]:
    path = "%s/%s_Head" % (DIR, who)
    if not eal.does_asset_exist(path):
        continue
    mesh = unreal.load_asset(path)
    materials = list(mesh.materials)
    for m in materials:
        name = next((v for k, v in HEAD.items() if k in str(m.material_slot_name)), "MI_%s_Skin" % who)
        m.set_editor_property("material_interface", unreal.load_asset(DIR + "/" + name))
    mesh.set_editor_property("materials", materials)
    eal.save_loaded_asset(mesh, False)
# Coarser levels for the distance.
lods = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem)
for asset, _ in MESHES:
    path = "%s/%s" % (DIR, asset)
    if eal.does_asset_exist(path):
        mesh = unreal.load_asset(path)
        done = lods.regenerate_lod(mesh, 3, False, False)
        log("%s: LODs %s, %d" % (asset, done, lods.get_lod_count(mesh)))
        eal.save_loaded_asset(mesh, False)
log("own done")
unreal.SystemLibrary.quit_editor()
