"""Export a Blender file's meshes as one FBX, for tools/import_creatures.py.

Run with Blender in the background:

    blender -b model.blend --python tools/blend_to_fbx.py -- out/Tiger.fbx

The meshes are written as they stand in the file (modifiers applied, an
armature in its rest pose), with their textures embedded so the import finds
them. Cameras, lights and empties are left out.
"""
import sys

import bpy

out = sys.argv[sys.argv.index("--") + 1]
bpy.ops.object.mode_set(mode="OBJECT") if bpy.context.object else None
bpy.ops.export_scene.fbx(
    filepath=out,
    object_types={"MESH"},
    use_mesh_modifiers=True,
    apply_scale_options="FBX_SCALE_ALL",
    path_mode="COPY",
    embed_textures=True,
    bake_anim=False,
)
print("ZZT: exported " + out)
