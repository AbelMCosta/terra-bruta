# Imports the scanned CC0 sets of Assets/Tex into /Game/Terra/Tex as T_<set>_<map>.
# Every set ends up with the same four maps: color, normal (DirectX), arm (R ao, G rough, B metal), height.
# ambientCG sets ship ao/rough/metal as separate files: they are packed into one ARM texture here
# (one BC1 sample instead of three), with Windows' own System.Drawing. Idempotent.
# Run: UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this> -unattended -nosplash -nullrhi -stdout
# Source folder: env TERRA_TEX, default <project of this script>/Assets/Tex.
import os
import subprocess
import tempfile

import unreal

DEST = "/Game/Terra/Tex"
SRC = os.environ.get("TERRA_TEX") or os.path.normpath(
    os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "Assets", "Tex"))
PACK = os.path.join(tempfile.gettempdir(), "terra", "pack")

_PS = r"""
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @'
using System; using System.Drawing; using System.Drawing.Imaging; using System.Runtime.InteropServices;
public static class Arm {
  static byte[] Read(string p, int w, int h) {
    if (p == "") return null;
    using (var s = new Bitmap(p)) using (var b = new Bitmap(w, h, PixelFormat.Format24bppRgb)) {
      using (var g = Graphics.FromImage(b)) g.DrawImage(s, 0, 0, w, h);
      var d = b.LockBits(new Rectangle(0, 0, w, h), ImageLockMode.ReadOnly, PixelFormat.Format24bppRgb);
      var a = new byte[d.Stride * h]; Marshal.Copy(d.Scan0, a, 0, a.Length); b.UnlockBits(d); return a;
    }
  }
  public static void Pack(string ao, string rough, string metal, string dst) {
    int w, h; using (var s = new Bitmap(rough)) { w = s.Width; h = s.Height; }
    var A = Read(ao, w, h); var R = Read(rough, w, h); var M = Read(metal, w, h);
    using (var o = new Bitmap(w, h, PixelFormat.Format24bppRgb)) {
      var d = o.LockBits(new Rectangle(0, 0, w, h), ImageLockMode.WriteOnly, PixelFormat.Format24bppRgb);
      var x = new byte[d.Stride * h];
      for (int y = 0; y < h; y++) for (int i = 0; i < w; i++) {
        int k = y * d.Stride + i * 3;           // BGR
        x[k + 2] = A == null ? (byte)255 : A[k]; x[k + 1] = R[k]; x[k] = M == null ? (byte)0 : M[k];
      }
      Marshal.Copy(x, 0, d.Scan0, x.Length); o.UnlockBits(d); o.Save(dst, ImageFormat.Png);
    }
  }
}
'@
[Arm]::Pack($env:ARM_AO, $env:ARM_ROUGH, $env:ARM_METAL, $env:ARM_DST)
"""


def fail(msg):
    unreal.log_error("TERRA_ASSETS tex: " + msg)
    raise RuntimeError(msg)


def pack_arm(name):
    """Returns the path of the packed ARM png of an ambientCG set."""
    src = {m: os.path.join(SRC, "%s_%s.jpg" % (name, m)) for m in ("ao", "rough", "metal")}
    src = {m: p if os.path.isfile(p) else "" for m, p in src.items()}
    dst = os.path.join(PACK, name + "_arm.png")
    newest = max(os.path.getmtime(p) for p in src.values() if p)
    if os.path.isfile(dst) and os.path.getmtime(dst) >= newest:
        return dst
    os.makedirs(PACK, exist_ok=True)
    env = dict(os.environ, ARM_AO=src["ao"], ARM_ROUGH=src["rough"], ARM_METAL=src["metal"], ARM_DST=dst)
    r = subprocess.run(["powershell", "-NoProfile", "-NonInteractive", "-Command", "-"],
                       input=_PS + "\n\n", env=env, capture_output=True, text=True)
    if r.returncode or not os.path.isfile(dst):
        fail("ARM packing of %s failed: %s %s" % (name, r.stdout, r.stderr))
    return dst


def settings(kind):
    c = unreal.TextureCompressionSettings
    g = unreal.TextureGroup
    return {
        "color": (True, c.TC_DEFAULT, g.TEXTUREGROUP_WORLD),
        "normal": (False, c.TC_NORMALMAP, g.TEXTUREGROUP_WORLD_NORMAL_MAP),
        "arm": (False, c.TC_MASKS, g.TEXTUREGROUP_WORLD_SPECULAR),
        "height": (False, c.TC_ALPHA, g.TEXTUREGROUP_WORLD),  # BC4
    }[kind]


def import_one(path, asset):
    """Imports path as DEST/asset unless it is already there and newer than the source."""
    full = "%s/%s" % (DEST, asset)
    stamp = "%d_%d" % (os.path.getsize(path), int(os.path.getmtime(path)))
    if unreal.EditorAssetLibrary.does_asset_exist(full):
        tex = unreal.load_asset(full)
        if unreal.EditorAssetLibrary.get_metadata_tag(tex, "TerraSource") == stamp:
            return tex, False
    task = unreal.AssetImportTask()
    for key, value in (("filename", path), ("destination_path", DEST), ("destination_name", asset),
                       ("automated", True), ("replace_existing", True), ("save", False)):
        task.set_editor_property(key, value)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    tex = unreal.load_asset(full)
    if not isinstance(tex, unreal.Texture2D):
        fail("import failed: " + path)
    unreal.EditorAssetLibrary.set_metadata_tag(tex, "TerraSource", stamp)
    return tex, True


def apply(tex, kind, fresh):
    srgb, compression, group = settings(kind)
    wanted = {"srgb": srgb, "compression_settings": compression, "lod_group": group,
              "never_stream": False, "mip_gen_settings": unreal.TextureMipGenSettings.TMGS_FROM_TEXTURE_GROUP}
    if kind == "normal":
        wanted["flip_green_channel"] = False  # sources are already DirectX
    changed = fresh
    for key, value in wanted.items():
        if tex.get_editor_property(key) != value:
            tex.set_editor_property(key, value)
            changed = True
    if changed and not unreal.EditorAssetLibrary.save_loaded_asset(tex, False):
        fail("could not save " + tex.get_name())
    return changed


def main():
    if not os.path.isdir(SRC):
        fail("texture folder not found: " + SRC)
    sets = sorted({f.rsplit("_", 1)[0] for f in os.listdir(SRC) if f.endswith("_color.jpg")})
    if not sets:
        fail("no *_color.jpg in " + SRC)
    changed = 0
    for name in sets:
        for kind in ("color", "normal", "arm", "height"):
            path = os.path.join(SRC, "%s_%s.jpg" % (name, kind))
            if kind == "arm" and not os.path.isfile(path):
                path = pack_arm(name)
            if not os.path.isfile(path):
                fail("missing " + path)
            tex, fresh = import_one(path, "T_%s_%s" % (name, kind))
            changed += apply(tex, kind, fresh)
    unreal.log("TERRA_ASSETS tex: %d sets ready, %d textures written" % (len(sets), changed))


main()
