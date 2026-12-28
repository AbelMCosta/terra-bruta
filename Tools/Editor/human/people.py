# The people of the game, made offline from the MetaHuman Creator core data (presets, local skin synthesis, card grooms).
#
# HOW TO BUILD THEM (about 30 minutes, offline, nothing to sign in to). Needs the engine's optional
# "MetaHuman Creator Core Data". Run each script in a full editor (not a commandlet), in this order:
#   UnrealEditor.exe <project> -EnablePlugins=MetaHumanCharacter,GeometryScripting
#       -ExecutePythonScript=<this folder>/<script> -unattended -nosplash -RenderOffscreen
#   1. mats.py    materials and shared textures (needs tex/)
#   2. people.py  heads, skin textures, grooms, head gear (imports gear.py); TERRA_PEOPLE="M1,F1" limits them
#   3. cloth.py   one dressed body per body type ({M,F}_Worker0..2: slim, average, heavy) from M1_FullBody and F1_FullBody, which it removes
#   4. own.py     moves heads and bodies to skeletons of our own, so the game needs no plugin
# people.py, cloth.py and own.py belong together: run all three again after changing any of them.
# Everything the game loads ends up in /Game/Terra/Character/Human; the game itself enables no MetaHuman plugin.
import math, os, struct, subprocess, sys, unreal
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gear

DIR = "/Game/Terra/Character/Human"
SRC = "/Game/Terra/MHSource"  # not for cooking: needs the MetaHuman plugin
TMP = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "TerraHuman")
OPT = "/MetaHumanCharacter/Optional/"
# Body type A: M1..M5, body type B: F1..F5 (the face choice of the character editor).
PEOPLE = {"M1": "Jorge", "M2": "Omari", "M3": "Walter", "M4": "Mateo", "M5": "Victor",
          "F1": "Ada", "F2": "Sook-ja", "F3": "Sunita", "F4": "Zuri", "F5": "Vivian"}
# Editor choices: hair 0 shaved, 1 short, 2 medium, 3 long, 4 ponytail, 5 curly. Beard 2 short, 3 full (1 is painted).
HAIR = ["Hair_S_BuzzCut", "Hair_S_Casual", "Hair_M_Layered", "Hair_L_Straight", "Hair_S_LowPonytail", "Hair_M_BobCurly"]
BEARD = ["Beard_S_Full", "Beard_L_Full"]
BROWS = {"M": "Eyebrows_M_Natural", "F": "Eyebrows_M_Fine"}

eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
sub = unreal.get_editor_subsystem(unreal.MetaHumanCharacterEditorSubsystem)
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
RL = unreal.RenderingLibrary
GA = unreal.GeometryScript_AssetUtils
GQ = unreal.GeometryScript_MeshQueries
GL = unreal.GeometryScript_List
reg = unreal.AssetRegistryHelpers.get_asset_registry()


def log(s):
    unreal.log("MHPROBE " + s)


def fresh(path):
    if eal.does_asset_exist(path):
        eal.delete_asset(path)


def points(dm):
    return GL.convert_vector_list_to_array(GQ.get_all_vertex_positions(dm, False)[1])


def head_points(mesh):
    dm = unreal.DynamicMesh()
    GA.copy_mesh_from_skeletal_mesh(mesh, dm, unreal.GeometryScriptCopyMeshFromAssetOptions(), unreal.GeometryScriptMeshReadLOD())
    return dm, [(p.x, p.y, p.z) for p in points(dm)]


def skin_vertices(dm):
    tris = GL.convert_triangle_list_to_array(GQ.get_all_triangle_indices(dm, False)[1])
    used = set()
    for t, tri in enumerate(tris):
        if unreal.GeometryScript_Materials.get_triangle_material_id(dm, t)[0] == 0:
            used.update((tri.x, tri.y, tri.z))
    return sorted(used)


class Fit:
    """Carries a point from the head a groom was made on to ours (same topology, vertex by vertex)."""
    CELL = 1.5

    def __init__(self, ref, skin, ours):
        assert len(ref) == len(ours), (len(ref), len(ours))
        self.ref = ref
        self.move = [tuple(ours[i][k] - ref[i][k] for k in range(3)) for i in range(len(ref))]
        self.grid = {}
        for i in skin:
            self.grid.setdefault(tuple(int(math.floor(c / self.CELL)) for c in ref[i]), []).append(i)

    def __call__(self, p):
        key = tuple(int(math.floor(c / self.CELL)) for c in p)
        found, ring = [], 0
        while ring < 14 and (len(found) < 6 or ring < 2):
            for x in range(-ring, ring + 1):
                for y in range(-ring, ring + 1):
                    for z in range(-ring, ring + 1):
                        if max(abs(x), abs(y), abs(z)) == ring:
                            found += self.grid.get((key[0] + x, key[1] + y, key[2] + z), [])
            ring += 1
        best = sorted((sum((self.ref[i][k] - p[k]) ** 2 for k in range(3)), i) for i in found)[:6]
        if not best:
            return p
        w = [1.0 / (d + 0.2) for d, _ in best]
        total = sum(w)
        return tuple(p[k] + sum(w[n] * self.move[i][k] for n, (_, i) in enumerate(best)) / total for k in range(3))


# ---- grooms ------------------------------------------------------------------------------------------------------------
def groom_folder(name):
    kind = {"Hair": "Hair", "Beard": "Beards", "Eyebrows": "Eyebrows"}[name.split("_")[0]]
    return OPT + "Grooms/GroomAssets/%s/%s" % (kind, name)


def groom_parts(name, lod):
    meshes, atlas = [], {}
    for a in reg.get_assets_by_path(groom_folder(name), True):
        n = str(a.asset_name)
        low = n.lower()
        if "card" in low and "mesh" in low and n.endswith("_LOD%d" % lod):
            group = n.split("_Group")[-1].split("_")[0] if "_Group" in n else "0"
            meshes.append((group, a.get_asset()))
        if "attribute" in low:
            atlas[n.split("_Group")[1][0] if "_Group" in n else "all"] = a.get_asset()
    return sorted(meshes, key=lambda m: m[0]), atlas


REFS = {}
def reference(name):
    kind = {"Hair": "Hair", "Beard": "Beards", "Eyebrows": "Eyebrows"}[name.split("_")[0]]
    binding = unreal.load_asset(OPT + "Grooms/Bindings/%s/%s_Binding" % (kind, name))
    source = binding.get_editor_property("source_skeletal_mesh")
    key = source.get_name()
    if key not in REFS:
        dm, pts = head_points(source)
        REFS[key] = (pts, skin_vertices(dm))
    return REFS[key]


def halve(source, target, times):
    """Every second pixel of an uncompressed BMP, times over."""
    data = open(source, "rb").read()
    offset, width, height, bits = struct.unpack_from("<I", data, 10)[0], *struct.unpack_from("<ii", data, 18), struct.unpack_from("<H", data, 28)[0]
    b, step = bits // 8, 1 << times
    stride, rows = (width * b + 3) // 4 * 4, abs(height)
    w, h = width // step, rows // step
    out_stride = (w * b + 3) // 4 * 4
    out = bytearray(out_stride * h)
    for y in range(h):
        line = data[offset + y * step * stride: offset + y * step * stride + width * b]
        for c in range(b):
            out[y * out_stride + c: y * out_stride + w * b: b] = line[c::b * step][:w]
    head = bytearray(data[:offset])
    struct.pack_into("<I", head, 2, offset + len(out))
    struct.pack_into("<ii", head, 18, w, h if height > 0 else -h)
    struct.pack_into("<I", head, 34, len(out))
    open(target, "wb").write(bytes(head) + bytes(out))


def atlas_copy(tex):
    """A smaller atlas with a small source picture: the originals are 4096 and 16 MB each on disk."""
    path = "%s/%s" % (DIR, tex.get_name())
    if not eal.does_asset_exist(path):
        full = os.path.join(TMP, tex.get_name() + "_full.bmp")
        export = unreal.AssetExportTask()
        export.object, export.filename = tex, full
        export.automated, export.prompt, export.replace_identical = True, False, True
        assert unreal.Exporter.run_asset_export_task(export) and os.path.getsize(full) > 1000, full
        small = os.path.join(TMP, tex.get_name() + ".bmp")
        width = abs(struct.unpack_from("<i", open(full, "rb").read(22), 18)[0])
        times = 0
        while width >> times > (2048 if "Hair_" in tex.get_name() else 1024):
            times += 1
        halve(full, small, times)
        os.remove(full)
        task = unreal.AssetImportTask()
        task.filename = small
        task.destination_path, task.destination_name = DIR, tex.get_name()
        task.automated, task.replace_existing, task.save = True, True, False
        tools.import_asset_tasks([task])
        copy = unreal.load_asset(path)
        assert copy, path
        copy.set_editor_property("srgb", False)
        copy.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
        eal.save_loaded_asset(copy, False)
    return unreal.load_asset(path)

def instance(name, parent, textures=(), vectors=(), scalars=()):
    path = DIR + "/" + name
    mi = unreal.load_asset(path) if eal.does_asset_exist(path) else tools.create_asset(name, DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, unreal.load_asset(DIR + "/" + parent))
    for k, v in textures:
        mel.set_material_instance_texture_parameter_value(mi, k, v)
    for k, v in vectors:
        mel.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(*v))
    for k, v in scalars:
        mel.set_material_instance_scalar_parameter_value(mi, k, v)
    mel.update_material_instance(mi)
    eal.save_loaded_asset(mi, False)
    return mi


def fit_groom(who, slot, name, ours, lod=1):
    meshes, atlas = groom_parts(name, lod)
    if not meshes:
        log("NO CARDS for %s" % name)
        return
    ref, skin = reference(name)
    fit = Fit(ref, skin, ours)
    for part, (group, mesh) in enumerate(meshes):
        dm = unreal.DynamicMesh()
        GA.copy_mesh_from_static_mesh(mesh, dm, unreal.GeometryScriptCopyMeshFromAssetOptions(), unreal.GeometryScriptMeshReadLOD())
        moved = [unreal.Vector(*fit((p.x, p.y, p.z))) for p in points(dm)]
        unreal.GeometryScript_MeshEdits.set_all_mesh_vertex_positions(dm, GL.convert_array_to_vector_list(moved))
        tex = atlas.get(group) or atlas.get("all") or next(iter(atlas.values()))
        mat = instance("MI_%s" % name + ("_%s" % group if len(meshes) > 1 else ""), "M_Human_Card", textures=[("Atlas", atlas_copy(tex))])
        path = "%s/%s_%s_%d" % (DIR, who, slot, part)
        fresh(path)
        opts = unreal.GeometryScriptCreateNewStaticMeshAssetOptions()
        opts.set_editor_property("enable_recompute_normals", False)
        opts.set_editor_property("enable_collision", False)
        unreal.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(dm, path, opts)
        made = unreal.load_asset(path)
        made.set_material(0, mat)
        eal.save_loaded_asset(made, False)
    log("%s %s = %s: %d part(s), %d vertices" % (who, slot, name, len(meshes), len(moved)))


# ---- skin textures ------------------------------------------------------------------------------------------------------
def copier():
    path = SRC + "/M_Copy"
    fresh(path)
    m = tools.create_asset("M_Copy", SRC, unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    t = mel.create_material_expression(m, unreal.MaterialExpressionTextureSampleParameter2D, -400, 0)
    t.set_editor_property("parameter_name", "T")
    mel.connect_material_property(t, "RGB", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(m)
    return m


def jpeg(png):
    """A JPEG of the picture: the project stores it as such, a sixth of the size."""
    jpg = png[:-4] + ".jpg"
    command = ("Add-Type -AssemblyName System.Drawing; $i = [Drawing.Image]::FromFile('%s'); "
               "$c = [Drawing.Imaging.ImageCodecInfo]::GetImageEncoders() | ? MimeType -eq 'image/jpeg'; "
               "$p = New-Object Drawing.Imaging.EncoderParameters 1; "
               "$p.Param[0] = New-Object Drawing.Imaging.EncoderParameter ([Drawing.Imaging.Encoder]::Quality), ([long]93); "
               "$i.Save('%s', $c, $p); $i.Dispose()") % (png, jpg)
    subprocess.run(["powershell", "-NoProfile", "-Command", command], check=True, creationflags=0x08000000)
    return jpg


def synthesized(who, ch, name, texture, srgb):
    """The local synthesis leaves textures in memory only: draw them and import the picture."""
    size = 2048 if srgb else 1024
    rt = RL.create_render_target2d(world, size, size, unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB if srgb else unreal.TextureRenderTargetFormat.RTF_RGBA8)
    mid = unreal.MaterialLibrary.create_dynamic_material_instance(world, COPY)
    mid.set_texture_parameter_value("T", texture)
    RL.draw_material_to_render_target(world, rt, mid)
    asset = "T_%s_%s" % (who, name)
    RL.export_render_target(world, rt, TMP, asset + ".png")
    colour = None
    if srgb:
        # cheeks and forehead: clear of the eyes, the mouth, the beard and the hair
        places = [(u, v) for u in (0.29, 0.33, 0.67, 0.71) for v in (0.46, 0.50)] + [(u, v) for u in (0.42, 0.47, 0.53, 0.58) for v in (0.24, 0.29)]
        samples = [RL.read_render_target_raw_uv(world, rt, u, v) for u, v in places]
        samples.sort(key=lambda c: c.r + c.g + c.b)
        mid_ = samples[len(samples) // 2]
        lin = lambda v: (v / 255.0 / 12.92) if v <= 10 else ((v / 255.0 + 0.055) / 1.055) ** 2.4
        colour = (lin(mid_.r), lin(mid_.g), lin(mid_.b), 1.0)
    task = unreal.AssetImportTask()
    task.filename = jpeg(os.path.join(TMP, asset + ".png"))
    task.destination_path = DIR
    task.destination_name = asset
    task.automated = True
    task.replace_existing = True
    task.save = False
    tools.import_asset_tasks([task])
    tex = unreal.load_asset(DIR + "/" + asset)
    if not srgb:
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("flip_green_channel", False)
    eal.save_loaded_asset(tex, False)
    return tex, colour


# The man's body: the neutral character, an average build. A preset's body is as stout or thin as its face was made
# and takes no body constraints on export; cloth.py makes the slim and heavy builds from this one.
def neutral_body():
    path = SRC + "/Body/M1"
    fresh(path)
    ch = tools.create_asset("M1", SRC + "/Body", unreal.MetaHumanCharacter, unreal.MetaHumanCharacterFactoryNew())
    assert ch and sub.try_add_object_to_edit(ch)
    p = unreal.MetaHumanGeometryExportParams()
    p.project_path = DIR
    p.head_skeletal_mesh = False
    p.body_skeletal_mesh = False
    p.full_body_skeletal_mesh = True
    p.overwrite_existing_assets = True
    fresh(DIR + "/M1_FullBody")
    unreal.MetaHumanCharacterExportBlueprintLibrary.export_geometry(ch, p)
    full = unreal.load_asset(DIR + "/M1_FullBody")
    assert full
    eal.save_loaded_asset(full, False)


def person(who, preset):
    path = "%s/%s" % (SRC, who)
    fresh(path)
    assert eal.duplicate_asset(OPT + "Presets/" + preset, path), preset
    ch = unreal.load_asset(path)
    assert sub.try_add_object_to_edit(ch)
    p = unreal.MetaHumanGeometryExportParams()
    p.project_path = DIR
    p.head_skeletal_mesh = True
    p.body_skeletal_mesh = False
    p.full_body_skeletal_mesh = who == "F1"
    p.overwrite_existing_assets = True
    for part in ("_Head", "_FullBody") if who == "F1" else ("_Head",):  # M1_FullBody is the neutral body
        fresh(DIR + "/" + who + part)
    log("%s export %s" % (who, unreal.MetaHumanCharacterExportBlueprintLibrary.export_geometry(ch, p)))
    head = unreal.load_asset("%s/%s_Head" % (DIR, who))
    assert head, who
    eal.save_loaded_asset(head, False)
    if who == "F1":
        full = unreal.load_asset("%s/%s_FullBody" % (DIR, who))
        assert full, who
        eal.save_loaded_asset(full, False)  # cloth.py dresses it, then removes it
    sub.commit_skin_settings(ch, ch.get_editor_property("skin_settings"))
    maps = {str(k).split(".")[-1].split(":")[0]: v for k, v in ch.synthesized_face_textures.items()}
    colour_tex, average = synthesized(who, ch, "BC", maps["BASECOLOR"], True)
    normal_tex, _ = synthesized(who, ch, "N", maps["NORMAL"], False)
    log("%s = %s, skin %.3f %.3f %.3f" % (who, preset, average[0], average[1], average[2]))
    instance("MI_%s_Body" % who, "M_Human_Body", vectors=[("Tone", average), ("Average", average)])

    dm, ours = head_points(head)
    slots = [str(m.material_slot_name) for m in head.materials]
    eye_ids = [i for i, s in enumerate(slots) if "eye" in s.lower() and not any(k in s for k in ("lash", "shell", "Edge"))]
    tris = GL.convert_triangle_list_to_array(GQ.get_all_triangle_indices(dm, False)[1])
    eyes = set()
    for t, tri in enumerate(tris):
        if unreal.GeometryScript_Materials.get_triangle_material_id(dm, t)[0] in eye_ids:
            eyes.update((tri.x, tri.y, tri.z))
    shape, brim_z, brim_k = gear.make(who, [ours[i] for i in skin_vertices(dm)], [ours[i] for i in eyes])
    log("%s head: top %.1f eyes %.1f at x %.1f, chin %.1f, slots %s" % (who, shape.top, shape.eye_z, shape.eye_x, shape.chin_z, eye_ids))
    instance("MI_%s_Skin" % who, "M_Human_Skin", textures=[("Face", colour_tex), ("FaceNormal", normal_tex)], vectors=[("Average", average)],
             scalars=[("BrimZ", brim_z), ("BrimK", brim_k), ("MeasuredEyeZ", shape.eye_z)])
    for n, hair in enumerate(HAIR):
        fit_groom(who, "Hair%d" % n, hair, ours)
    fit_groom(who, "Brows", BROWS[who[0]], ours, 0)
    if who[0] == "M":
        for n, beard in enumerate(BEARD):
            fit_groom(who, "Beard%d" % (n + 2), beard, ours, 2)


os.makedirs(TMP, exist_ok=True)
for a in eal.list_assets(SRC):
    eal.delete_asset(a.split(".")[0])
COPY = copier()
import sys, traceback
only = os.environ.get("TERRA_PEOPLE")
for who, preset in PEOPLE.items():
    if only and who not in only.split(","):
        continue
    try:
        if who == "M1":
            neutral_body()
        person(who, preset)
    except Exception:
        log("FAILED %s\n%s" % (who, traceback.format_exc()))
log("people done")
unreal.SystemLibrary.quit_editor()
