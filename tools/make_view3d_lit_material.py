"""Create /Game/ZZT/M_View3DLit, the photoreal DOS look of the 3D board.

Run inside the editor, headless:

    UnrealEditor-Cmd UnrealZZT.uproject -run=pythonscript -script=tools/make_view3d_lit_material.py -unattended -AllowCommandletRendering

The same vertex layout as M_View3D (make_view3d_material.py): the glyph at UV0
in the Zeta EGA atlas, fg in UV1.xy and UV2.x, bg in UV2.y and UV3.xy (linear,
unshaded: the light does the shading here), the background's opacity in
vertex color G. Vertex color A is a per-block random value that varies each
block's colour and gloss a little, as no two pieces of a real model are the
same. The board is a lit object:

* base color is the EGA color, scaled by Albedo so white is not a perfect mirror
  of the light, and never below MinAlbedo, so black floors take shadows;
* the glyph's ink is glossy enamel (InkRoughness) on a satin ground
  (GroundRoughness), and glows faintly (InkGlow), as phosphor would;
* a tile whose vertex color R is set is a light source (energizers, passages,
  torches) and shines in its own colors (SourceGlow);
* the ink is embossed: a normal is made from the atlas itself, sampling the
  neighbouring texels left, right, up and down, so every character stands up
  off its tile and catches the light along its edges (Emboss).

Masked at 0.5 and two-sided, as M_View3D is, so the two materials cut exactly
the same shapes.
"""
import unreal

PATH = "/Game/ZZT"
NAME = "M_View3DLit"
FULL = PATH + "/" + NAME
# One texel of the 256 x 112 atlas (32 x 8 glyphs of 8 x 14).
TEXEL_U = 1.0 / 256.0
TEXEL_V = 1.0 / 112.0

mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary

if eal.does_asset_exist(FULL):
    eal.delete_asset(FULL)
mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, PATH, unreal.Material, unreal.MaterialFactoryNew())
mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
mat.set_editor_property("two_sided", True)
mat.set_editor_property("opacity_mask_clip_value", 0.5)

col = [0]


def node(cls, y=0, **props):
    col[0] += 1
    n = mel.create_material_expression(mat, cls, -1800 + 160 * (col[0] % 12), y + 120 * (col[0] // 12))
    for k, v in props.items():
        n.set_editor_property(k, v)
    return n


def link(a, a_out, b, b_in):
    if not mel.connect_material_expressions(a, a_out, b, b_in):
        raise RuntimeError("cannot connect %s.%s -> %s.%s" % (a.get_name(), a_out, b.get_name(), b_in))


def scalar(name, value):
    return node(unreal.MaterialExpressionScalarParameter, parameter_name=name, default_value=value)


default_tex = unreal.load_asset("/Engine/EngineResources/DefaultTexture.DefaultTexture")
uv0 = node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=0)


# The glyph cell UV0 is in, as the texel centres nearest its edges: a
# neighbour is never read from the next glyph over, which would raise a false
# edge along every tile.
cells = node(unreal.MaterialExpressionConstant2Vector, r=32.0, g=8.0)
cell_uv = node(unreal.MaterialExpressionMultiply)
link(uv0, "", cell_uv, "A")
link(cells, "", cell_uv, "B")
cell = node(unreal.MaterialExpressionFloor)
link(cell_uv, "", cell, "")
cell_lo = node(unreal.MaterialExpressionDivide)
link(cell, "", cell_lo, "A")
link(cells, "", cell_lo, "B")
half = node(unreal.MaterialExpressionConstant2Vector, r=0.5 * TEXEL_U, g=0.5 * TEXEL_V)
lo = node(unreal.MaterialExpressionAdd)
link(cell_lo, "", lo, "A")
link(half, "", lo, "B")
cell_next = node(unreal.MaterialExpressionAdd)
link(cell, "", cell_next, "A")
link(node(unreal.MaterialExpressionConstant, r=1.0), "", cell_next, "B")
cell_hi = node(unreal.MaterialExpressionDivide)
link(cell_next, "", cell_hi, "A")
link(cells, "", cell_hi, "B")
hi = node(unreal.MaterialExpressionSubtract)
link(cell_hi, "", hi, "A")
link(half, "", hi, "B")


def atlas_at(du, dv):
    """The atlas alpha at UV0 shifted by (du, dv) texels, kept in its glyph."""
    s = node(unreal.MaterialExpressionTextureSampleParameter2D, parameter_name="Atlas", texture=default_tex)
    if du == 0 and dv == 0:
        link(uv0, "", s, "UVs")
    else:
        off = node(unreal.MaterialExpressionConstant2Vector, r=du * TEXEL_U, g=dv * TEXEL_V)
        add = node(unreal.MaterialExpressionAdd)
        link(uv0, "", add, "A")
        link(off, "", add, "B")
        kept = node(unreal.MaterialExpressionClamp)
        link(add, "", kept, "")
        link(lo, "", kept, "Min")
        link(hi, "", kept, "Max")
        link(kept, "", s, "UVs")
    return s


atlas = atlas_at(0, 0)

# fg = (UV1.x, UV1.y, UV2.x), bg = (UV2.y, UV3.x, UV3.y)
uv1 = node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=1)
uv2 = node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=2)
uv3 = node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=3)
uv2x = node(unreal.MaterialExpressionComponentMask, r=True, g=False, b=False, a=False)
uv2y = node(unreal.MaterialExpressionComponentMask, r=False, g=True, b=False, a=False)
link(uv2, "", uv2x, "")
link(uv2, "", uv2y, "")
fg = node(unreal.MaterialExpressionAppendVector)
link(uv1, "", fg, "A")
link(uv2x, "", fg, "B")
bg = node(unreal.MaterialExpressionAppendVector)
link(uv2y, "", bg, "A")
link(uv3, "", bg, "B")

# ink is 0 or 1 (nearest sampling); color = ink ? fg : bg
color = node(unreal.MaterialExpressionLinearInterpolate)
link(bg, "", color, "A")
link(fg, "", color, "B")
link(atlas, "A", color, "Alpha")

# Each block a shade lighter or darker than its neighbours, by vertex color A.
vc_var = node(unreal.MaterialExpressionVertexColor)
variation = node(unreal.MaterialExpressionLinearInterpolate)
link(node(unreal.MaterialExpressionConstant, r=0.9), "", variation, "A")
link(node(unreal.MaterialExpressionConstant, r=1.1), "", variation, "B")
link(vc_var, "A", variation, "Alpha")
albedo_k = node(unreal.MaterialExpressionMultiply)
link(scalar("Albedo", 0.82), "", albedo_k, "A")
link(variation, "", albedo_k, "B")
albedo = node(unreal.MaterialExpressionMultiply)
link(color, "", albedo, "A")
link(albedo_k, "", albedo, "B")
# EGA black would be a perfect absorber that no shadow can darken, so the lit
# look gives it the albedo of dark slate.
floor = node(unreal.MaterialExpressionMax)
link(albedo, "", floor, "A")
link(scalar("MinAlbedo", 0.035), "", floor, "B")
mel.connect_material_property(floor, "", unreal.MaterialProperty.MP_BASE_COLOR)

rough = node(unreal.MaterialExpressionLinearInterpolate)
link(scalar("GroundRoughness", 0.5), "", rough, "A")
link(scalar("InkRoughness", 0.16), "", rough, "B")
link(atlas, "A", rough, "Alpha")
# and a little glossier or more worn.
wear = node(unreal.MaterialExpressionLinearInterpolate)
link(node(unreal.MaterialExpressionConstant, r=0.85), "", wear, "A")
link(node(unreal.MaterialExpressionConstant, r=1.2), "", wear, "B")
link(vc_var, "A", wear, "Alpha")
rough_var = node(unreal.MaterialExpressionMultiply)
link(rough, "", rough_var, "A")
link(wear, "", rough_var, "B")
mel.connect_material_property(rough_var, "", unreal.MaterialProperty.MP_ROUGHNESS)

# Less specular than the default 0.5: the sky's reflection would otherwise
# grey the saturated EGA colors, worst on sprites, whose normals lean skyward.
mel.connect_material_property(scalar("Specular", 0.3), "", unreal.MaterialProperty.MP_SPECULAR)

# Emissive: the ink's faint phosphor glow, plus the whole tile shining where
# the vertex is marked as a light source (vertex color R: energizers,
# passages, torches): color * (ink * InkGlow + mark * SourceGlow).
vcolor = node(unreal.MaterialExpressionVertexColor)
ink_glow = node(unreal.MaterialExpressionMultiply)
link(atlas, "A", ink_glow, "A")
link(scalar("InkGlow", 0.35), "", ink_glow, "B")
source_glow = node(unreal.MaterialExpressionMultiply)
link(vcolor, "R", source_glow, "A")
link(scalar("SourceGlow", 2.5), "", source_glow, "B")
glow_sum = node(unreal.MaterialExpressionAdd)
link(ink_glow, "", glow_sum, "A")
link(source_glow, "", glow_sum, "B")
glow = node(unreal.MaterialExpressionMultiply)
link(color, "", glow, "A")
link(glow_sum, "", glow, "B")
mel.connect_material_property(glow, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

# The emboss: slope of the ink across one texel each way.
left = atlas_at(-1, 0)
right = atlas_at(1, 0)
up = atlas_at(0, -1)
down = atlas_at(0, 1)
dx = node(unreal.MaterialExpressionSubtract)
link(left, "A", dx, "A")
link(right, "A", dx, "B")
dy = node(unreal.MaterialExpressionSubtract)
link(down, "A", dy, "A")
link(up, "A", dy, "B")
emboss = scalar("Emboss", 0.6)
nx = node(unreal.MaterialExpressionMultiply)
link(dx, "", nx, "A")
link(emboss, "", nx, "B")
ny = node(unreal.MaterialExpressionMultiply)
link(dy, "", ny, "A")
link(emboss, "", ny, "B")
nxy = node(unreal.MaterialExpressionAppendVector)
link(nx, "", nxy, "A")
link(ny, "", nxy, "B")
one = node(unreal.MaterialExpressionConstant, r=1.0)
n3 = node(unreal.MaterialExpressionAppendVector)
link(nxy, "", n3, "A")
link(one, "", n3, "B")
nn = node(unreal.MaterialExpressionNormalize)
link(n3, "", nn, "")
mel.connect_material_property(nn, "", unreal.MaterialProperty.MP_NORMAL)

# A texel is drawn where the glyph has ink or the background is opaque.
vc = node(unreal.MaterialExpressionVertexColor)
opacity = node(unreal.MaterialExpressionMax)
link(atlas, "A", opacity, "A")
link(vc, "G", opacity, "B")
mel.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY_MASK)

mel.recompile_material(mat)
if not eal.save_asset(FULL, only_if_is_dirty=False):
    raise RuntimeError("could not save " + FULL)
unreal.log("ZZT: created " + FULL)
