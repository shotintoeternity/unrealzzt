"""Import the free nature models and surface textures into /Game/Free.

Run inside the editor, headless, with the folder infra/runpod/free-assets.sh
prepares:

    UnrealEditor-Cmd UnrealZZT.uproject -run=pythonscript \
        -script="tools/import_free.py /path/to/out" -unattended -nullrhi

* textures/*.jpg, the surface textures, become /Game/Free/Textures/<name>,
  colour maps in sRGB, normal maps as normals and ARM maps (occlusion,
  roughness, metal) as linear masks;
* models/<asset>/<variant>.fbx, one joined mesh per variant of a model,
  becomes the static mesh /Game/Free/Models/<variant> with Nanite on, and
  each of its material slots gets an instance of /Game/Free/M_ZztNature with
  the model's own textures, listed in models.json and shared by the model's
  variants under /Game/Free/Models/<asset>_Parts.
"""
import json
import os
import sys

import unreal

ROOT = "/Game/Free"
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()

args = [a for a in sys.argv[1:] if not a.startswith("-")]
if not args:
    raise RuntimeError("give the folder free-assets.sh prepares")
folder = args[0]


def import_file(path, dest, name, options=None):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", path)
    task.set_editor_property("destination_path", dest)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", False)
    if options:
        task.set_editor_property("options", options)
    tools.import_asset_tasks([task])
    paths = task.get_editor_property("imported_object_paths")
    if not paths:
        raise RuntimeError("could not import " + path)
    return unreal.load_asset(paths[0])


def texture(path, dest, name, kind):
    """kind is colour, normal_dx, normal_gl or arm."""
    t = import_file(path, dest, name)
    if kind.startswith("normal"):
        t.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        t.set_editor_property("srgb", False)
        t.set_editor_property("flip_green_channel", kind == "normal_gl")
    elif kind == "arm":
        t.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
        t.set_editor_property("srgb", False)
    eal.save_loaded_asset(t, False)
    return t


# The surface textures: <name>_diff_2k.jpg, <name>_nor_dx_2k.jpg, <name>_arm_2k.jpg.
tex_dir = os.path.join(folder, "textures")
for entry in sorted(os.listdir(tex_dir)):
    stem, ext = os.path.splitext(entry)
    if ext.lower() != ".jpg":
        continue
    name = stem[:-3] if stem.endswith("_2k") else stem
    kind = "normal_dx" if name.endswith("_nor_dx") else "arm" if name.endswith("_arm") else "colour"
    texture(os.path.join(tex_dir, entry), ROOT + "/Textures", name, kind)
    unreal.log("ZZT: texture " + name)


def nature_material():
    """The parent of every model material: its colour (alpha cut out),
    normal and ARM maps, two-sided for leaves."""
    full = ROOT + "/M_ZztNature"
    if eal.does_asset_exist(full):
        eal.delete_asset(full)
    mat = tools.create_asset("M_ZztNature", ROOT, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("opacity_mask_clip_value", 0.4)
    base = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -600, 0)
    base.set_editor_property("parameter_name", "Base")
    base.set_editor_property("texture", unreal.load_asset("/Engine/EngineResources/DefaultTexture.DefaultTexture"))
    normal = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -600, 300)
    normal.set_editor_property("parameter_name", "Normal")
    normal.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    normal.set_editor_property("texture", unreal.load_asset("/Engine/EngineMaterials/DefaultNormal.DefaultNormal"))
    arm = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -600, 600)
    arm.set_editor_property("parameter_name", "ARM")
    arm.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    arm.set_editor_property("texture", unreal.load_asset(ROOT + "/Textures/metal_plate_arm"))
    # TintAmount turns the colour toward TintColor, keeping its light and
    # shade, as M_ZztReal does: a boulder keeps its DOS colour.
    tint = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -600, 900)
    tint.set_editor_property("parameter_name", "TintColor")
    tint.set_editor_property("default_value", unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
    amount = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -600, 1050)
    amount.set_editor_property("parameter_name", "TintAmount")
    amount.set_editor_property("default_value", 0.0)
    weights = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -400, 1200)
    weights.set_editor_property("constant", unreal.LinearColor(0.3, 0.59, 0.11, 1.0))
    luma = mel.create_material_expression(mat, unreal.MaterialExpressionDotProduct, -400, 900)
    mel.connect_material_expressions(base, "RGB", luma, "A")
    mel.connect_material_expressions(weights, "", luma, "B")
    tinted = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -250, 900)
    tint_rgb = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -400, 1050)
    for channel, on in (("r", True), ("g", True), ("b", True), ("a", False)):
        tint_rgb.set_editor_property(channel, on)
    mel.connect_material_expressions(tint, "", tint_rgb, "")
    mel.connect_material_expressions(luma, "", tinted, "A")
    mel.connect_material_expressions(tint_rgb, "", tinted, "B")
    boosted = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -100, 900)
    boosted.set_editor_property("const_b", 1.8)
    mel.connect_material_expressions(tinted, "", boosted, "A")
    color = mel.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, 50, 300)
    mel.connect_material_expressions(base, "RGB", color, "A")
    mel.connect_material_expressions(boosted, "", color, "B")
    mel.connect_material_expressions(amount, "", color, "Alpha")
    mel.connect_material_property(color, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(base, "A", unreal.MaterialProperty.MP_OPACITY_MASK)
    mel.connect_material_property(normal, "RGB", unreal.MaterialProperty.MP_NORMAL)
    mel.connect_material_property(arm, "R", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    mel.connect_material_property(arm, "G", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(arm, "B", unreal.MaterialProperty.MP_METALLIC)
    try:
        mel.recompile_material(mat)
    except RuntimeError as why:
        # Without a renderer 5.9 refuses; the material then compiles when it
        # is first drawn.
        unreal.log_warning("ZZT: not compiled here: %s" % why)
    eal.save_asset(full, only_if_is_dirty=False)
    return mat


parent = nature_material()
models = json.load(open(os.path.join(folder, "models.json")))
made = {}


def model_material(asset, slot_name, spec):
    """The instance for one material of a model, made once for its variants."""
    parts = ROOT + "/Models/" + asset + "_Parts"
    key = (asset, slot_name)
    if key in made:
        return made[key]
    mi_name = "MI_" + slot_name
    mi_full = parts + "/" + mi_name
    if eal.does_asset_exist(mi_full):
        eal.delete_asset(mi_full)
    mi = tools.create_asset(mi_name, parts, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, parent)
    mel.set_material_instance_texture_parameter_value(
        mi, "Base", texture(spec["base"], parts, slot_name + "_diff", "colour"))
    if spec.get("normal_gl"):
        mel.set_material_instance_texture_parameter_value(
            mi, "Normal", texture(spec["normal_gl"], parts, slot_name + "_nor", "normal_gl"))
    if spec.get("arm"):
        mel.set_material_instance_texture_parameter_value(
            mi, "ARM", texture(spec["arm"], parts, slot_name + "_arm", "arm"))
    eal.save_loaded_asset(mi, False)
    made[key] = mi
    return mi


for asset, mats in sorted(models.items()):
    model_dir = os.path.join(folder, "models", asset)
    for entry in sorted(os.listdir(model_dir)):
        variant, ext = os.path.splitext(entry)
        if ext.lower() != ".fbx":
            continue
        options = unreal.FbxImportUI()
        options.set_editor_property("import_mesh", True)
        options.set_editor_property("import_as_skeletal", False)
        options.set_editor_property("import_animations", False)
        options.set_editor_property("import_materials", False)
        options.set_editor_property("import_textures", False)
        options.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
        static = options.get_editor_property("static_mesh_import_data")
        static.set_editor_property("combine_meshes", True)
        static.set_editor_property("generate_lightmap_u_vs", False)
        mesh = import_file(os.path.join(model_dir, entry), ROOT + "/Models", variant, options)

        slots = mesh.get_editor_property("static_materials")
        for i, slot in enumerate(slots):
            slot_name = str(slot.get_editor_property("material_slot_name"))
            spec_name = slot_name if slot_name in mats else next((k for k in mats if slot_name.startswith(k)), None)
            if spec_name is None:
                unreal.log_warning("ZZT: %s slot %s has no material in models.json" % (variant, slot_name))
                continue
            mesh.set_material(i, model_material(asset, spec_name, mats[spec_name]))

        nanite = mesh.get_editor_property("nanite_settings")
        nanite.set_editor_property("enabled", True)
        if any(spec.get("masked") for spec in mats.values()):
            # Leaves and needles: Nanite keeps their area as it simplifies,
            # rather than thinning them away to bare twigs at a distance.
            # Keeps thin leaves from thinning away with distance. 5.7 turned the
            # flag into a choice.
            if hasattr(unreal, "NaniteShapePreservation"):
                nanite.set_editor_property("shape_preservation", unreal.NaniteShapePreservation.PRESERVE_AREA)
            else:
                nanite.set_editor_property("preserve_area", True)
        mesh.set_editor_property("nanite_settings", nanite)
        eal.save_loaded_asset(mesh, False)
        box = mesh.get_bounding_box()
        unreal.log("ZZT: model %s, %d slots, size %s" % (variant, len(slots), box.max - box.min))
