"""Turn a glTF model into one joined mesh in an FBX, for tools/import_free.py.

Run with Blender in the background:

    blender -b --python tools/gltf_to_fbx.py -- model.gltf out/model.fbx [node]

Many models hold several variants side by side; node names the one to keep
(with the meshes under it), and without it every mesh is kept. The meshes
kept become one object, each keeping its glTF material as
a named slot, which the importer gives the model's own textures. Textures are
not written into the FBX.
"""
import sys

import bpy

args = sys.argv[sys.argv.index("--") + 1:]
src, out = args[:2]
keep = args[2] if len(args) > 2 else None
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=src)


def under(o, name):
    while o is not None:
        if o.name == name:
            return True
        o = o.parent
    return False


meshes = [o for o in bpy.context.scene.objects if o.type == "MESH" and (keep is None or under(o, keep))]
if not meshes:
    raise RuntimeError("no meshes%s in %s" % (" under " + keep if keep else "", src))
bpy.ops.object.select_all(action="DESELECT")
for o in meshes:
    o.select_set(True)
bpy.context.view_layer.objects.active = meshes[0]
bpy.ops.object.parent_clear(type="CLEAR_KEEP_TRANSFORM")
if len(meshes) > 1:
    bpy.ops.object.join()
bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)
bpy.ops.export_scene.fbx(
    filepath=out,
    use_selection=True,
    object_types={"MESH"},
    apply_scale_options="FBX_SCALE_ALL",
    path_mode="STRIP",
    embed_textures=False,
    bake_anim=False,
)
print("ZZT: exported " + out)
