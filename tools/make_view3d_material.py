"""Create /Game/ZZT/M_View3D, the material every face of the 3D board uses.

Run inside the editor, headless:

    UnrealEditor-Cmd UnrealZZT.uproject -run=pythonscript -script=tools/make_view3d_material.py -unattended -AllowCommandletRendering

A translation of zztmmo's FRAGMENT shader (engine/web/src/view3d/scene.ts):

    float ink = texture2D(atlas, vUv).a;
    if (ink < 0.5 && vBgAlpha < 0.5) discard;
    vec3 color = ink >= 0.5 ? vFg : vBg;
    color *= vShade;
    float fog = smoothstep(fogNear, fogFar, vDist);
    gl_FragColor = vec4(mix(color, fogColor, fog), 1.0);

The atlas is Zeta's 8x14 EGA sheet with white ink, sampled nearest. The
vertex carries its foreground and background already multiplied by the face
shade and converted to linear on the CPU (ZztView3D), so the screen shows the
exact EGA values once the post-process curve is neutral: fg in UV1.xy and
UV2.x, bg in UV2.y and UV3.xy, the background's opacity in vertex color G.
The fog color is black, so mixing toward it in display space is a scale by
(1 - fog) there, which is converted to linear here with the exact sRGB curve.
Unlit, masked at 0.5, two-sided, as the shader draws.
"""
import unreal

PATH = "/Game/ZZT"
NAME = "M_View3D"
FULL = PATH + "/" + NAME

mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary

if eal.does_asset_exist(FULL):
    eal.delete_asset(FULL)
mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, PATH, unreal.Material, unreal.MaterialFactoryNew())
mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
mat.set_editor_property("two_sided", True)
mat.set_editor_property("opacity_mask_clip_value", 0.5)

col = [0]


def node(cls, y=0, **props):
    col[0] += 1
    n = mel.create_material_expression(mat, cls, -1600 + 160 * (col[0] % 10), y + 120 * (col[0] // 10))
    for k, v in props.items():
        n.set_editor_property(k, v)
    return n


def link(a, a_out, b, b_in):
    if not mel.connect_material_expressions(a, a_out, b, b_in):
        raise RuntimeError("cannot connect %s.%s -> %s.%s" % (a.get_name(), a_out, b.get_name(), b_in))


# ink: the atlas alpha at UV0.
atlas = node(unreal.MaterialExpressionTextureSampleParameter2D, parameter_name="Atlas",
             texture=unreal.load_asset("/Engine/EngineResources/DefaultTexture.DefaultTexture"))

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

# color = ink >= 0.5 ? fg : bg  (the atlas is 0 or 1, so a lerp is the select)
color = node(unreal.MaterialExpressionLinearInterpolate)
link(bg, "", color, "A")
link(fg, "", color, "B")
link(atlas, "A", color, "Alpha")

# fog = smoothstep(FogNear, FogFar, depth)
near = node(unreal.MaterialExpressionScalarParameter, parameter_name="FogNear", default_value=3400.0)
far = node(unreal.MaterialExpressionScalarParameter, parameter_name="FogFar", default_value=9500.0)
depth = node(unreal.MaterialExpressionPixelDepth)
d_minus = node(unreal.MaterialExpressionSubtract)
link(depth, "", d_minus, "A")
link(near, "", d_minus, "B")
span = node(unreal.MaterialExpressionSubtract)
link(far, "", span, "A")
link(near, "", span, "B")
ratio = node(unreal.MaterialExpressionDivide)
link(d_minus, "", ratio, "A")
link(span, "", ratio, "B")
t = node(unreal.MaterialExpressionSaturate)
link(ratio, "", t, "")
three_minus_2t = node(unreal.MaterialExpressionMultiply, const_b=-2.0)
link(t, "", three_minus_2t, "A")
three = node(unreal.MaterialExpressionAdd, const_b=3.0)
link(three_minus_2t, "", three, "A")
tt = node(unreal.MaterialExpressionMultiply)
link(t, "", tt, "A")
link(t, "", tt, "B")
fog = node(unreal.MaterialExpressionMultiply)
link(tt, "", fog, "A")
link(three, "", fog, "B")

# k = 1 - fog in display space, to linear: k <= 0.04045 ? k / 12.92 : ((k + 0.055) / 1.055) ^ 2.4
k = node(unreal.MaterialExpressionOneMinus)
link(fog, "", k, "")
k_low = node(unreal.MaterialExpressionDivide, const_b=12.92)
link(k, "", k_low, "A")
k_add = node(unreal.MaterialExpressionAdd, const_b=0.055)
link(k, "", k_add, "A")
k_div = node(unreal.MaterialExpressionDivide, const_b=1.055)
link(k_add, "", k_div, "A")
k_high = node(unreal.MaterialExpressionPower, const_exponent=2.4)
link(k_div, "", k_high, "Base")
# The branch as a select: step = saturate((k - 0.04045) * 1e6) is 0 at or
# below the cut and 1 above it, so the lerp picks the curve's two pieces.
k_minus_cut = node(unreal.MaterialExpressionAdd, const_b=-0.04045)
link(k, "", k_minus_cut, "A")
k_scaled = node(unreal.MaterialExpressionMultiply, const_b=1000000.0)
link(k_minus_cut, "", k_scaled, "A")
k_step = node(unreal.MaterialExpressionSaturate)
link(k_scaled, "", k_step, "")
k_lin = node(unreal.MaterialExpressionLinearInterpolate)
link(k_low, "", k_lin, "A")
link(k_high, "", k_lin, "B")
link(k_step, "", k_lin, "Alpha")

emissive = node(unreal.MaterialExpressionMultiply)
link(color, "", emissive, "A")
link(k_lin, "", emissive, "B")
mel.connect_material_property(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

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
