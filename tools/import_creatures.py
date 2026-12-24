"""Import creature models into /Game/Creatures for the true photoreal look.

Run inside the editor, headless, with the folder of models to import:

    UnrealEditor-Cmd UnrealZZT.uproject -run=pythonscript \
        -script="tools/import_creatures.py /path/to/models" -unattended -nullrhi

Each model file (FBX, glTF or GLB) is named for the creature it plays, as the game looks it up
(ZztView3DReal.cpp CreatureNames): Lion.glb, Tiger.glb, Bear.glb,
Ruffian.fbx, CentipedeHead.fbx, CentipedeSegment.fbx, Shark.fbx, Slime.fbx,
SpinningGun.fbx, Pusher.fbx. Each becomes one static mesh, its parts
combined, at /Game/Creatures/<Name>; a creature with no model keeps the
figure the game builds from simple shapes. Where a model came from and its
licence belong in CREDITS.md beside it.
"""
import os
import sys

import unreal

DEST = "/Game/Creatures"
NAMES = {"Lion", "Tiger", "Bear", "Ruffian", "CentipedeHead", "CentipedeSegment", "Shark", "Slime", "SpinningGun", "Pusher"}

args = [a for a in sys.argv[1:] if not a.startswith("-")]
if not args:
    raise RuntimeError("give the folder of models to import")
folder = args[0]

tasks = []
for entry in sorted(os.listdir(folder)):
    name, ext = os.path.splitext(entry)
    if ext.lower() not in (".fbx", ".glb", ".gltf"):
        continue
    if name not in NAMES:
        unreal.log_warning("ZZT: %s is not a creature the game looks for; skipped" % entry)
        continue
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", os.path.join(folder, entry))
    task.set_editor_property("destination_path", DEST)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    if ext.lower() != ".fbx":
        # glTF goes through the engine's own importer, with its defaults.
        tasks.append(task)
        continue
    options = unreal.FbxImportUI()
    options.set_editor_property("import_mesh", True)
    options.set_editor_property("import_as_skeletal", False)
    options.set_editor_property("import_animations", False)
    options.set_editor_property("import_materials", True)
    options.set_editor_property("import_textures", True)
    options.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
    static = options.get_editor_property("static_mesh_import_data")
    static.set_editor_property("combine_meshes", True)
    task.set_editor_property("options", options)
    tasks.append(task)

unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
for task in tasks:
    for path in task.get_editor_property("imported_object_paths"):
        unreal.log("ZZT: imported " + path)
