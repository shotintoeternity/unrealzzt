"""Create /Game/ZZT/M_ZztReal, the master material of the true photoreal look.

Run inside the editor, headless:

    UnrealEditor-Cmd UnrealZZT.uproject -run=pythonscript -script=tools/make_real_material.py -unattended -AllowCommandletRendering

Every photoreal surface is an instance of this one material with its own
textures (the engine's Starter Content: brick, stone, cobbles, wood, metal):

* Base and Normal are the surface's textures, repeated Tiling times per UV
  unit (the board's meshes give UV0 in metres along each face), and drifting
  Flow texture widths a second, which keeps water moving;
* the surface is tinted toward its DOS colour, keeping the texture's light and
  shade: TintAmount 0 is the texture as it is, 1 is the texture's brightness
  in the DOS colour. The colour comes from UV1.xy and UV2.x on the board's
  own meshes (UseVertexTint 1), or from TintColor on a static mesh, whose UV1
  is its lightmap (UseVertexTint 0);
* Roughness, Metallic and Specular are plain values per surface;
* Emissive makes the surface give off light in its tint (passages,
  energizers).
"""
import unreal

PATH = "/Game/ZZT"
NAME = "M_ZztReal"
FULL = PATH + "/" + NAME

mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary

if eal.does_asset_exist(FULL):
    eal.delete_asset(FULL)
mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, PATH, unreal.Material, unreal.MaterialFactoryNew())
mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
# Two-sided, as M_View3DLit is: the board's faces carry the same frame, and
# the side seen is the side lit.
mat.set_editor_property("two_sided", True)

col = [0]


def node(cls, **props):
    col[0] += 1
    n = mel.create_material_expression(mat, cls, -1600 + 200 * (col[0] % 8), 140 * (col[0] // 8))
    for k, v in props.items():
        n.set_editor_property(k, v)
    return n


def link(a, a_out, b, b_in):
    if not mel.connect_material_expressions(a, a_out, b, b_in):
        raise RuntimeError("cannot connect %s.%s -> %s.%s" % (a.get_name(), a_out, b.get_name(), b_in))


def scalar(name, value):
    return node(unreal.MaterialExpressionScalarParameter, parameter_name=name, default_value=value)


def const(value):
    return node(unreal.MaterialExpressionConstant, r=value)


# UV0 repeated Tiling times, drifting Flow texture widths a second (water).
uv0 = node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=0)
repeated = node(unreal.MaterialExpressionMultiply)
link(uv0, "", repeated, "A")
link(scalar("Tiling", 1.0), "", repeated, "B")
drift = node(unreal.MaterialExpressionMultiply)
link(node(unreal.MaterialExpressionTime), "", drift, "A")
link(scalar("Flow", 0.0), "", drift, "B")
tiled = node(unreal.MaterialExpressionAdd)
link(repeated, "", tiled, "A")
link(drift, "", tiled, "B")

base = node(unreal.MaterialExpressionTextureSampleParameter2D, parameter_name="Base",
            texture=unreal.load_asset("/Engine/EngineResources/DefaultTexture.DefaultTexture"))
link(tiled, "", base, "UVs")
normal = node(unreal.MaterialExpressionTextureSampleParameter2D, parameter_name="Normal",
              texture=unreal.load_asset("/Engine/EngineMaterials/DefaultNormal.DefaultNormal"),
              sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
link(tiled, "", normal, "UVs")
mel.connect_material_property(normal, "RGB", unreal.MaterialProperty.MP_NORMAL)

# The tint: UV1.xy and UV2.x on the board's meshes, TintColor on a static mesh.
uv1 = node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=1)
uv2 = node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=2)
uv2x = node(unreal.MaterialExpressionComponentMask, r=True, g=False, b=False, a=False)
link(uv2, "", uv2x, "")
vertex_tint = node(unreal.MaterialExpressionAppendVector)
link(uv1, "", vertex_tint, "A")
link(uv2x, "", vertex_tint, "B")
param_tint = node(unreal.MaterialExpressionVectorParameter, parameter_name="TintColor",
                  default_value=unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
param_rgb = node(unreal.MaterialExpressionComponentMask, r=True, g=True, b=True, a=False)
link(param_tint, "", param_rgb, "")
tint = node(unreal.MaterialExpressionLinearInterpolate)
link(param_rgb, "", tint, "A")
link(vertex_tint, "", tint, "B")
link(scalar("UseVertexTint", 1.0), "", tint, "Alpha")

# The texture's brightness in the tint, then partway from the texture to that.
luma_weights = node(unreal.MaterialExpressionConstant3Vector, constant=unreal.LinearColor(0.3, 0.59, 0.11, 1.0))
luma = node(unreal.MaterialExpressionDotProduct)
link(base, "RGB", luma, "A")
link(luma_weights, "", luma, "B")
tinted_luma = node(unreal.MaterialExpressionMultiply)
link(luma, "", tinted_luma, "A")
link(tint, "", tinted_luma, "B")
tinted = node(unreal.MaterialExpressionMultiply)
link(tinted_luma, "", tinted, "A")
link(scalar("TintBoost", 2.0), "", tinted, "B")
color = node(unreal.MaterialExpressionLinearInterpolate)
link(base, "RGB", color, "A")
link(tinted, "", color, "B")
link(scalar("TintAmount", 0.0), "", color, "Alpha")
mel.connect_material_property(color, "", unreal.MaterialProperty.MP_BASE_COLOR)

roughness = scalar("Roughness", 0.7)
# An ARM map (occlusion, roughness, metal), where the surface has one: UseArm
# 1 takes roughness and occlusion from it. It needs a masks texture for its
# default, so it is left out until the free textures are imported.
ARM_DEFAULT = "/Game/Free/Textures/metal_plate_arm"
if eal.does_asset_exist(ARM_DEFAULT):
    arm = node(unreal.MaterialExpressionTextureSampleParameter2D, parameter_name="ARM",
               texture=unreal.load_asset(ARM_DEFAULT), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    link(tiled, "", arm, "UVs")
    use_arm = scalar("UseArm", 0.0)
    arm_rough = node(unreal.MaterialExpressionLinearInterpolate)
    link(roughness, "", arm_rough, "A")
    link(arm, "G", arm_rough, "B")
    link(use_arm, "", arm_rough, "Alpha")
    roughness = arm_rough
    arm_ao = node(unreal.MaterialExpressionLinearInterpolate)
    link(const(1.0), "", arm_ao, "A")
    link(arm, "R", arm_ao, "B")
    link(use_arm, "", arm_ao, "Alpha")
    mel.connect_material_property(arm_ao, "", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
mel.connect_material_property(roughness, "", unreal.MaterialProperty.MP_ROUGHNESS)
mel.connect_material_property(scalar("Metallic", 0.0), "", unreal.MaterialProperty.MP_METALLIC)
mel.connect_material_property(scalar("Specular", 0.5), "", unreal.MaterialProperty.MP_SPECULAR)

glow = node(unreal.MaterialExpressionMultiply)
link(tint, "", glow, "A")
link(scalar("Emissive", 0.0), "", glow, "B")
mel.connect_material_property(glow, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

mel.recompile_material(mat)
if not eal.save_asset(FULL, only_if_is_dirty=False):
    raise RuntimeError("could not save " + FULL)
unreal.log("ZZT: created " + FULL)
