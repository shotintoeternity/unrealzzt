"""Re-export an animated FBX posed, for tools/import_creatures.py.

Run with Blender in the background:

    blender -b --python tools/pose_fbx.py -- in.fbx out/Ruffian.fbx

An animated model imports into a static mesh in its bind pose, which for a
character is a T-pose. This imports the FBX, puts its armature into the
middle of its idle animation (or walk, or the first it has), and exports the
mesh in that pose, so the creature stands as it would in play.
"""
import sys

import bpy

args = sys.argv[sys.argv.index("--") + 1:]
src, out = args[0], args[1]

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=src)

actions = list(bpy.data.actions)
chosen = None
for want in ("idle", "walk"):
    chosen = next((a for a in actions if want in a.name.lower()), None)
    if chosen:
        break
if not chosen and actions:
    chosen = actions[0]

for arm in [o for o in bpy.data.objects if o.type == "ARMATURE"]:
    if chosen:
        arm.animation_data_create()
        arm.animation_data.action = chosen
if chosen:
    start, end = chosen.frame_range
    bpy.context.scene.frame_set(int((start + end) / 2))

bpy.ops.export_scene.fbx(
    filepath=out,
    object_types={"MESH"},
    use_mesh_modifiers=True,
    apply_scale_options="FBX_SCALE_ALL",
    path_mode="COPY",
    embed_textures=True,
    bake_anim=False,
)
print("ZZT: posed %s with %s" % (out, chosen.name if chosen else "no animation"))
