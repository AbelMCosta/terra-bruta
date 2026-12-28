import os, unreal

DIR = "/Game/Terra/Character/Human"
tools = unreal.AssetToolsHelpers.get_asset_tools()
sub = unreal.get_editor_subsystem(unreal.MetaHumanCharacterEditorSubsystem)


def log(*a):
    unreal.log("MHPROBE " + " ".join(str(x) for x in a))


# Face sculpting on the 79 landmarks (cm; x to the side, y forward, z up). Pairs are mirrored in x:
# (left, right, out, forward, up). Single points on the middle line: (i, forward, up).
STRENGTH = 1.6


def sculpt(ch, pairs, mids):
    ids, deltas = [], []
    for a, b, out, fwd, up in pairs:
        pts = sub.get_face_landmarks(ch)
        for i in (a, b):
            ids.append(i)
            deltas.append(unreal.Vector(out if pts[i].x > 0 else -out, fwd, up))
    for i, fwd, up in mids:
        ids.append(i)
        deltas.append(unreal.Vector(0.0, fwd, up))
    for i, d in zip(ids, deltas):
        sub.translate_face_landmarks(ch, [i], [unreal.Vector(d.x * STRENGTH, d.y * STRENGTH, d.z * STRENGTH)])
    sub.commit_face_state(ch)


MAN = ([(1, 28, 0.55, 0.0, -0.35), (43, 63, 0.45, 0.1, -0.45), (3, 30, 0.45, 0.2, -0.3), (0, 27, 0.0, 0.45, -0.1),
        (45, 67, 0.2, 0.0, 0.0), (46, 68, 0.3, 0.0, 0.0), (20, 44, 0.0, 0.0, -0.09), (37, 53, 0.0, 0.0, 0.05),
        (32, 48, 0.26, 0.0, 0.55), (29, 2, 0.0, 0.08, 0.26)],
       [(62, 0.4, -0.55), (8, 0.0, -0.35), (7, 0.35, -0.1), (64, 0.25, -0.1), (65, 0.0, -0.1)])
WOMAN = ([(1, 28, -0.7, -0.1, 0.35), (43, 63, -0.55, -0.1, 0.25), (3, 30, -0.45, -0.05, 0.2), (0, 27, 0.05, -0.3, 0.3),
          (71, 75, 0.0, -0.15, 0.25), (45, 67, -0.22, -0.2, 0.05), (23, 66, 0.18, 0.25, 0.05), (32, 48, 0.06, 0.0, 0.62),
          (31, 47, 0.0, 0.2, 0.14), (9, 16, 0.0, 0.22, -0.12), (46, 68, -0.35, 0.0, 0.0), (20, 44, 0.0, 0.0, -0.07),
          (37, 53, 0.0, 0.0, 0.05), (29, 2, 0.0, 0.1, 0.24)],
         [(62, -0.2, 0.4), (8, 0.0, 0.25), (7, -0.3, 0.0), (64, -0.4, 0.18), (50, 0.12, 0.08), (4, 0.25, -0.1)])


def make(name, settings, face):
    path = DIR + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    ch = tools.create_asset(name, DIR, unreal.MetaHumanCharacter,
                            unreal.new_object(type=unreal.MetaHumanCharacterFactoryNew))
    assert sub.try_add_object_to_edit(ch)
    before = sub.get_face_landmarks(ch)
    cons = list(sub.get_body_constraints(ch))
    for c in cons:
        n = str(c.name)
        if n in settings:
            c.is_active = True
            c.target_measurement = settings[n]
    sub.set_body_constraints(ch, cons)
    sub.commit_body_state(ch)
    sculpt(ch, *face)
    after = sub.get_face_landmarks(ch)
    log(name, "face landmarks moved by body, mean cm", sum((a - b).length() for a, b in zip(after, before)) / len(after))
    for c in sub.get_body_constraints(ch):
        if str(c.name) in ("Height", "Across Shoulder", "Waist", "Hip", "Chest", "Neck", "Inseam", "Fat"):
            log(name, c.name, round(c.target_measurement, 1))
    p = unreal.MetaHumanGeometryExportParams()
    p.project_path = DIR
    p.head_skeletal_mesh = True
    p.body_skeletal_mesh = True
    p.full_body_skeletal_mesh = True
    p.overwrite_existing_assets = True
    log(name, "export", unreal.MetaHumanCharacterExportBlueprintLibrary.export_geometry(ch, p))
    unreal.EditorAssetLibrary.save_directory(DIR, False, True)
    sub.remove_object_to_edit(ch)


try:
    make("MaleA", {"Masculine/Feminine": -1.2, "Height": 178.0, "Muscularity": 0.4, "Fat": -0.8, "Waist": 82.0, "Across Shoulder": 34.0, "Neck": 40.0}, MAN)
    make("FemaleA", {"Masculine/Feminine": 1.2, "Height": 167.0, "Waist": 71.0, "Fat": -0.6, "Muscularity": -0.3, "Across Shoulder": 29.0, "Neck": 32.5}, WOMAN)
    for a in unreal.EditorAssetLibrary.list_assets(DIR):
        log("saved", a)
except Exception:
    import traceback
    log(traceback.format_exc())
log("DONE")
unreal.SystemLibrary.quit_editor()
