"""Bakes the engine's unarmed mannequin animations into compact tracks for our own skeleton.

Needs the engine template content copied to <project>/Content/Characters/Mannequins (Meshes, Anims/Unarmed).
Writes TERRA_MOCAP_OUT (default: Source/TerraBruta/Character/TerraHumanMocapData.inl of the open project).
Space of the output: metres, +X forward, +Y right (the mannequin mesh faces +Y).
"""
import math
import os
import unreal

BASE = "/Game/Characters/Mannequins"
RATE = 30.0
# Same order as TerraHuman::EBone up to FootR (the finger bones are skipped).
BONES = [("pelvis", 0), ("spine_02", 1), ("spine_04", 2), ("neck_01", 3), ("head", 4),
         ("clavicle_l", 5), ("upperarm_l", 6), ("lowerarm_l", 7), ("hand_l", 8),
         ("clavicle_r", 9), ("upperarm_r", 10), ("lowerarm_r", 11), ("hand_r", 12),
         ("thigh_l", 13), ("calf_l", 14), ("foot_l", 15), ("thigh_r", 16), ("calf_r", 17), ("foot_r", 18)]
# Bone that gives the reference direction of a limb.
CHILD = {"upperarm_l": "lowerarm_l", "lowerarm_l": "hand_l", "hand_l": "middle_01_l",
         "upperarm_r": "lowerarm_r", "lowerarm_r": "hand_r", "hand_r": "middle_01_r",
         "thigh_l": "calf_l", "calf_l": "foot_l", "thigh_r": "calf_r", "calf_r": "foot_r"}
DIRS = ["Fwd", "Fwd_Right", "Right", "Bwd_Right", "Bwd", "Bwd_Left", "Left", "Fwd_Left"]  # clockwise
CLIPS = ([("Idle", "Anims/Unarmed/MM_Idle")]
         + [("Walk" + d.replace("_", ""), "Anims/Unarmed/Walk/MF_Unarmed_Walk_" + d) for d in DIRS]
         + [("Jog" + d.replace("_", ""), "Anims/Unarmed/Jog/MF_Unarmed_Jog_" + d) for d in DIRS]
         + [("Jump", "Anims/Unarmed/Jump/MM_Jump"), ("Fall", "Anims/Unarmed/Jump/MM_Fall_Loop"),
            ("Land", "Anims/Unarmed/Jump/MM_Land")])

AP = unreal.AnimPoseExtensions
SPACE = unreal.AnimPoseSpaces.WORLD


def vec(v):  # mesh space cm -> our space m
    return (v.y * 0.01, -v.x * 0.01, v.z * 0.01)


def quat(q):  # mesh space -> our space (both sides turned by -90 degrees of yaw)
    return (q.y, -q.x, q.z, q.w)


def qmul(a, b):
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return (aw * bx + ax * bw + ay * bz - az * by, aw * by - ax * bz + ay * bw + az * bx,
            aw * bz + ax * by - ay * bx + az * bw, aw * bw - ax * bx - ay * by - az * bz)


def qinv(q):
    return (-q[0], -q[1], -q[2], q[3])


def qrot(q, v):
    r = qmul(qmul(q, (v[0], v[1], v[2], 0.0)), qinv(q))
    return (r[0], r[1], r[2])


def sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def norm(a):
    n = math.sqrt(sum(x * x for x in a)) or 1.0
    return tuple(x / n for x in a)


def read(pose, name, ref=False):
    t = AP.get_ref_bone_pose(pose, name, SPACE) if ref else AP.get_bone_pose(pose, name, SPACE)
    return vec(t.translation), quat(t.rotation)


def main():
    mesh = unreal.load_asset(BASE + "/Meshes/SKM_Manny_Simple")
    options = unreal.AnimPoseEvaluationOptions()
    options.set_editor_property("optional_skeletal_mesh", mesh)
    options.set_editor_property("extract_root_motion", False)

    lines, table, ref = [], [], None
    first = 0
    for label, path in CLIPS:
        anim = unreal.load_asset(BASE + "/" + path)
        length = unreal.AnimationLibrary.get_sequence_length(anim)
        count = max(2, int(round(length * RATE)) + 1)
        frames = []
        for f in range(count):
            pose = AP.get_anim_pose_at_time(anim, min(length, f * length / (count - 1)), options)
            if ref is None:
                ref = {n: read(pose, n, True) for n in [b for b, _ in BONES] + ["middle_01_l", "middle_01_r", "ball_l", "ball_r"]}
            root_p, root_q = read(pose, "root")
            back = qinv(root_q)
            rot, pos = [], {}
            for name, _ in BONES + [("ball_l", 0), ("ball_r", 0)]:
                p, q = read(pose, name)
                pos[name] = qrot(back, sub(p, root_p))
                if not name.startswith("ball"):
                    d = qmul(qmul(back, q), qinv(ref[name][1]))
                    rot.append(d if d[3] >= 0 else tuple(-x for x in d))
            frames.append((root_p, rot, pos))

        # Ground speed from the root; in-place clips fall back to the speed of the planted foot.
        travel = sub(frames[-1][0], frames[0][0])
        speed = math.hypot(travel[0], travel[1]) / length
        if speed < 0.2 and label.startswith(("Walk", "Jog")):
            total, weight = 0.0, 0
            for a, b in zip(frames, frames[1:]):
                for foot in ("foot_l", "foot_r"):
                    if a[2][foot][2] - ref[foot][0][2] < 0.02 and b[2][foot][2] - ref[foot][0][2] < 0.02:
                        total += math.hypot(b[2][foot][0] - a[2][foot][0], b[2][foot][1] - a[2][foot][1]) * RATE
                        weight += 1
            speed = total / max(1, weight)

        # Contacts: the sole is down when ankle or ball is near its reference height.
        contact = []
        for _, _, pos in frames:
            bits = 0
            for bit, side in ((1, "l"), (2, "r")):
                low = min(pos["foot_" + side][2] - ref["foot_" + side][0][2], pos["ball_" + side][2] - ref["ball_" + side][0][2])
                if low < (0.025 if label.startswith(("Walk", "Idle")) else 0.035):
                    bits |= bit
            contact.append(bits)

        # Looping gaits: the last frame equals the first. Cycles = strongest harmonic of the left foot along the
        # way; phase 0 = left foot furthest ahead, so that all clips can be blended by phase.
        cycles, offset = 1, 0.0
        if label.startswith(("Walk", "Jog")):
            frames, contact = frames[:-1], contact[:-1]
            n = len(frames)
            way = norm((travel[0], travel[1], 0.0))
            x = [sum((p["foot_l"][i] - p["pelvis"][i]) * way[i] for i in range(2)) for _, _, p in frames]
            best = 0.0
            for k in range(1, 7):
                re = sum(v * math.cos(2 * math.pi * k * i / n) for i, v in enumerate(x))
                im = sum(v * math.sin(2 * math.pi * k * i / n) for i, v in enumerate(x))
                if math.hypot(re, im) > best:
                    best, cycles, offset = math.hypot(re, im), k, (math.atan2(im, re) / (2 * math.pi)) % 1.0
        for (_, rot, pos), bits in zip(frames, contact):
            v = []
            for q in rot:
                v += [int(round(x * 32767)) for x in q]
            for key in ("pelvis", "foot_l", "foot_r"):
                v += [int(round(x * 10000)) for x in pos[key]]  # 0.1 mm
            v.append(bits)
            lines.append("{" + ",".join(map(str, v)) + "},")
        duration = length
        table.append('    { %d, %d, %.4ff, %.3ff, %d, %.4ff }, // %s' % (first, len(frames), duration, speed, cycles, offset, label))
        first += len(frames)
        unreal.log("MHPROBE %s frames %d length %.2f speed %.2f cycles %d offset %.2f %s" % (
            label, len(frames), length, speed, cycles, offset, "".join(str(c) for c in contact)))

    def v3(v):
        return "{ %.4ff, %.4ff, %.4ff }" % v

    dirs = []
    for name, _ in BONES:
        child = CHILD.get(name)
        dirs.append(v3(norm(sub(ref[child][0], ref[name][0]))) if child else "{ 0.f, 0.f, 0.f }")

    out = os.environ.get("TERRA_MOCAP_OUT") or os.path.join(
        unreal.SystemLibrary.get_project_directory(), "Source/TerraBruta/Character/TerraHumanMocapData.inl")
    with open(out, "w", encoding="ascii") as f:
        f.write("// Generated by Tools/Editor/human/mocap_bake.py from the UE 5.9 unarmed mannequin animations.\n")
        f.write("// Epic Games content, used under the Unreal Engine licence; see MATERIALS.md.\n\n")
        f.write("struct FMocapClip { int32 First, Count; float Duration, Speed; int32 Cycles; float Offset; };\n")
        f.write("const FMocapClip MocapClips[] = {\n%s\n};\n" % "\n".join(table))
        f.write("const float MocapHipHeight = %.4ff;\n" % ref["pelvis"][0][2])
        f.write("const FVector3f MocapPelvisRef = %s;\n" % v3(ref["pelvis"][0]))
        f.write("const FVector3f MocapFootRef[2] = { %s, %s };\n" % (v3(ref["foot_l"][0]), v3(ref["foot_r"][0])))
        f.write("const FVector3f MocapBoneDir[19] = {\n    %s };\n" % ",\n    ".join(dirs))
        f.write("// 19 rotations (xyzw * 32767), pelvis and feet positions (0.1 mm), contact bits.\n")
        f.write("const int16 MocapFrames[][86] = {\n%s\n};\n" % "\n".join(lines))
    unreal.log("MHPROBE wrote %s, %d frames" % (out, first))


main()
unreal.SystemLibrary.quit_editor()
