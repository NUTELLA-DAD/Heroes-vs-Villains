"""Creates the toon materials in /Game/RB. Safe to run again; it replaces them.

Run from a terminal, with the editor closed:
  UnrealEditor-Cmd.exe RumbleBorough.uproject -AllowCommandletRendering -run=pythonscript -script="Tools/setup_toon_look.py"
"""
import unreal

FOLDER = "/Game/RB"
assets = unreal.AssetToolsHelpers.get_asset_tools()
edit = unreal.MaterialEditingLibrary

OUTLINE_CODE = """
float2 uv = GetDefaultSceneTextureUV(Parameters, 14);
float3 color = SceneTextureLookup(uv, 14, false).rgb;
// Whole pixels of the depth picture, so both neighbors are equally far away even when the image is scaled up.
float2 texel = View.BufferSizeAndInvSize.zw;
float2 mid = (floor(GetDefaultSceneTextureUV(Parameters, 1) * View.BufferSizeAndInvSize.xy) + 0.5) * texel;
float d = SceneTextureLookup(mid, 1, false).r;
float3 n = SceneTextureLookup(mid, 8, false).rgb;
float edge = 0;
float2 dirs[2] = { float2(1,0), float2(0,1) };
for (int i = 0; i < 2; i++)
{
    float2 a = mid + dirs[i] * texel, b = mid - dirs[i] * texel;
    // One over depth changes evenly across any flat surface, so the ground never counts as an edge, however shallow the view.
    float gap = 2.0 - d / SceneTextureLookup(a, 1, false).r - d / SceneTextureLookup(b, 1, false).r;
    edge += smoothstep(0.012, 0.035, gap);
    edge += saturate(length(SceneTextureLookup(a, 8, false).rgb - n) - 0.5) * 0.5;
    edge += saturate(length(SceneTextureLookup(b, 8, false).rgb - n) - 0.5) * 0.5;
}
float light = max(dot(color, float3(0.3, 0.59, 0.11)), 0.0001);
float steps = 5.0;
float banded = (floor(sqrt(light) * steps) + smoothstep(0.35, 0.65, frac(sqrt(light) * steps))) / steps;
float3 toon = color * lerp(1.0, (banded * banded + 0.02) / light, d < 60000.0 ? 0.6 : 0.0);
float fade = saturate(1.0 - d / 14000.0);
return lerp(toon, float3(0.02, 0.015, 0.04), saturate(edge) * fade);
"""


def new_material(name):
    path = f"{FOLDER}/{name}"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    return assets.create_asset(name, FOLDER, unreal.Material, unreal.MaterialFactoryNew())


def make_toon():
    material = new_material("M_Toon")
    material.set_editor_property("used_with_instanced_static_meshes", True)
    material.set_editor_property("used_with_skeletal_mesh", True)
    color = edit.create_material_expression(material, unreal.MaterialExpressionVectorParameter, -400, 0)
    color.set_editor_property("parameter_name", "Color")
    color.set_editor_property("default_value", unreal.LinearColor(0.8, 0.8, 0.8, 1))
    edit.connect_material_property(color, "", unreal.MaterialProperty.MP_BASE_COLOR)
    rough = edit.create_material_expression(material, unreal.MaterialExpressionConstant, -400, 250)
    rough.set_editor_property("r", 0.85)
    edit.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    edit.recompile_material(material)


def make_smoke():
    """Soft dust: solid in the middle of the ball and clear at its rim, so no hard edge shows."""
    material = new_material("M_Smoke")
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    color = edit.create_material_expression(material, unreal.MaterialExpressionVectorParameter, -600, 0)
    color.set_editor_property("parameter_name", "Color")
    color.set_editor_property("default_value", unreal.LinearColor(0.85, 0.8, 0.72, 1))
    edit.connect_material_property(color, "", unreal.MaterialProperty.MP_BASE_COLOR)
    rim = edit.create_material_expression(material, unreal.MaterialExpressionFresnel, -800, 250)
    rim.set_editor_property("exponent", 1.0)
    rim.set_editor_property("base_reflect_fraction", 0.0)
    middle = edit.create_material_expression(material, unreal.MaterialExpressionOneMinus, -600, 250)
    edit.connect_material_expressions(rim, "", middle, "")
    soft = edit.create_material_expression(material, unreal.MaterialExpressionPower, -400, 250)
    soft.set_editor_property("const_exponent", 1.8)
    edit.connect_material_expressions(middle, "", soft, "Base")
    amount = edit.create_material_expression(material, unreal.MaterialExpressionMultiply, -200, 250)
    amount.set_editor_property("const_b", 0.7)
    edit.connect_material_expressions(soft, "", amount, "A")
    edit.connect_material_property(amount, "", unreal.MaterialProperty.MP_OPACITY)
    edit.recompile_material(material)


def make_portal():
    """A window: each pixel shows the same pixel of the picture taken from the portal's other end."""
    material = new_material("M_Portal")
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    view = edit.create_material_expression(material, unreal.MaterialExpressionTextureSampleParameter2D, -400, 0)
    view.set_editor_property("parameter_name", "View")
    view.set_editor_property("texture", unreal.load_asset("/Engine/EngineResources/Black"))
    where = edit.create_material_expression(material, unreal.MaterialExpressionScreenPosition, -700, 0)
    edit.connect_material_expressions(where, "", view, "UVs")
    edit.connect_material_property(view, "RGB", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    edit.recompile_material(material)


def make_outline():
    material = new_material("M_ToonOutline")
    material.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
    custom = edit.create_material_expression(material, unreal.MaterialExpressionCustom, -200, 0)
    inputs = []
    # The scene textures must be wired in for the shader to be allowed to read them.
    for row, (label, texture) in enumerate((
        ("SceneColorIn", unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0),
        ("DepthIn", unreal.SceneTextureId.PPI_SCENE_DEPTH),
        ("NormalIn", unreal.SceneTextureId.PPI_WORLD_NORMAL),
    )):
        node = edit.create_material_expression(material, unreal.MaterialExpressionSceneTexture, -600, row * 200)
        node.set_editor_property("scene_texture_id", texture)
        slot = unreal.CustomInput()
        slot.set_editor_property("input_name", label)
        inputs.append((slot, node, label))
    custom.set_editor_property("inputs", [slot for slot, _, _ in inputs])
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    custom.set_editor_property("code", OUTLINE_CODE)
    for _, node, label in inputs:
        edit.connect_material_expressions(node, "Color", custom, label)
    edit.connect_material_property(custom, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    edit.recompile_material(material)


make_toon()
make_smoke()
make_portal()
make_outline()
unreal.EditorAssetLibrary.save_directory(FOLDER)
unreal.log("Heroes vs Villains toon materials ready")
