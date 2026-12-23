"""Imports finished designs and their moves from Art/Designs into /Game/Custom, where the game looks for them by name. Safe to run again; it replaces them.

  UnrealEditor-Cmd.exe RumbleBorough.uproject -AllowCommandletRendering -run=pythonscript -script="Tools/import_designs.py"
"""
import glob
import os

import unreal

SOURCE = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Art", "Designs")
TARGET = "/Game/Custom"
HEIGHTS = {"Thug": 179, "Alien": 179, "Civilian": 179, "Officer": 179, "Hero1": 179, "Bulk": 211, "Gecko": 179, "Lightning": 179}
SHIELDS = ("Hero1",)  # designs that carry a shield, in a file of its own
HIDERS = ("Gecko",)  # designs that can blend into the background
MOVES = ("Idle", "Walk", "Run", "Panic", "Wave", "Jump", "Fall", "Land", "Attack", "AttackB", "Guard", "Hit",
         "Lift", "Hold", "Throw", "Lower", "Scoop", "Cradle", "SetDown", "Held", "Cradled", "Rip", "Bat", "Swing", "Aim", "Shoot",
         "Stance", "Jab", "Cross", "Uppercut", "Kick", "Heavy", "Block", "BlockHit", "Dodge", "HitB", "Down", "GetUp")
EXTRA = {"Bulk": ("Pitch", "Spin"), "Gecko": ("Dangle", "Lash", "Cling", "Crawl"), "Lightning": ("Mallet", "MalletB", "Smash", "Upswing")}  # moves only one design has
tools = unreal.AssetToolsHelpers.get_asset_tools()


def bring_in(path, skeleton=None):
    options = unreal.FbxImportUI()
    options.set_editor_property("automated_import_should_detect_type", False)
    options.set_editor_property("import_as_skeletal", True)
    options.set_editor_property("create_physics_asset", False)
    if skeleton:
        options.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_ANIMATION)
        options.set_editor_property("skeleton", skeleton)
        options.set_editor_property("import_mesh", False)
        options.set_editor_property("import_animations", True)
    else:
        options.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_SKELETAL_MESH)
        options.set_editor_property("import_mesh", True)
        options.set_editor_property("import_animations", False)
        options.set_editor_property("import_materials", False)  # painted below
        options.set_editor_property("import_textures", False)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", path)
    task.set_editor_property("destination_path", TARGET)
    task.set_editor_property("destination_name", os.path.splitext(os.path.basename(path))[0])
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", True)
    task.set_editor_property("options", options)
    tools.import_asset_tasks([task])


def bring_in_shield(name):
    """A plain mesh in the same paint as its owner."""
    options = unreal.FbxImportUI()
    options.set_editor_property("automated_import_should_detect_type", False)
    options.set_editor_property("import_as_skeletal", False)
    options.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
    options.set_editor_property("import_materials", False)
    options.set_editor_property("import_textures", False)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", os.path.join(SOURCE, name + "_Shield.fbx"))
    task.set_editor_property("destination_path", TARGET)
    task.set_editor_property("destination_name", name + "_Shield")
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", True)
    task.set_editor_property("options", options)
    tools.import_asset_tasks([task])
    mesh = unreal.EditorAssetLibrary.load_asset(f"{TARGET}/{name}_Shield")
    if not isinstance(mesh, unreal.StaticMesh):
        complain(f"{name}_Shield did not import as a static mesh")
        return
    mesh.set_material(0, unreal.EditorAssetLibrary.load_asset(f"{TARGET}/M_{name}"))
    unreal.EditorAssetLibrary.save_loaded_asset(mesh)
    box = mesh.get_bounding_box()
    if not 70 < box.max.z - box.min.z < 90:
        complain(f"{name}_Shield is {box.max.z - box.min.z:.0f} cm tall, expected about 76")
    # The stud in the middle sticks out further than the back does.
    if box.max.y < -box.min.y:
        complain(f"{name}_Shield should face +Y")


def bring_in_texture(name):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", os.path.join(SOURCE, name + ".png"))
    task.set_editor_property("destination_path", TARGET)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", True)
    tools.import_asset_tasks([task])
    asset = unreal.EditorAssetLibrary.load_asset(f"{TARGET}/{name}")
    return asset if isinstance(asset, unreal.Texture2D) else None


def make_paint(name, texture):
    edit = unreal.MaterialEditingLibrary
    path = f"{TARGET}/M_{name}"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    material = tools.create_asset(f"M_{name}", TARGET, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("used_with_skeletal_mesh", True)
    color = edit.create_material_expression(material, unreal.MaterialExpressionTextureSample, -400, 0)
    color.set_editor_property("texture", texture)
    edit.connect_material_property(color, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
    rough = edit.create_material_expression(material, unreal.MaterialExpressionConstant, -400, 300)
    rough.set_editor_property("r", 0.85)
    edit.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    edit.recompile_material(material)
    return material


def make_hidden(name, texture):
    """What someone blending in looks like: a ghost of their own colors, with a brighter rim to steer by."""
    edit = unreal.MaterialEditingLibrary
    path = f"{TARGET}/M_{name}_Hidden"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    material = tools.create_asset(f"M_{name}_Hidden", TARGET, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("used_with_skeletal_mesh", True)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    rim = edit.create_material_expression(material, unreal.MaterialExpressionFresnel, -900, 250)
    rim.set_editor_property("exponent", 2.0)
    rim.set_editor_property("base_reflect_fraction", 0.0)
    color = edit.create_material_expression(material, unreal.MaterialExpressionTextureSample, -900, -200)
    color.set_editor_property("texture", texture)
    glow = edit.create_material_expression(material, unreal.MaterialExpressionConstant3Vector, -900, 50)
    glow.set_editor_property("constant", unreal.LinearColor(0.6, 1.4, 0.7, 1.0))

    def mix(pin_a, pin_b, y):
        made = edit.create_material_expression(material, unreal.MaterialExpressionLinearInterpolate, -450, y)
        for source, pin in ((pin_a, "A"), (pin_b, "B")):
            if not edit.connect_material_expressions(source, "RGB" if source is color else "", made, pin):
                complain(f"M_{name}_Hidden: could not connect {pin}")
        if not edit.connect_material_expressions(rim, "", made, "Alpha"):
            complain(f"M_{name}_Hidden: could not connect the rim")
        return made

    def number(value, y):
        made = edit.create_material_expression(material, unreal.MaterialExpressionConstant, -700, y)
        made.set_editor_property("r", value)
        return made

    edit.connect_material_property(mix(color, glow, -100), "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    edit.connect_material_property(mix(number(0.22, 400), number(0.85, 500), 300), "", unreal.MaterialProperty.MP_OPACITY)
    edit.recompile_material(material)
    unreal.EditorAssetLibrary.save_loaded_asset(material)


def paint(mesh, name, texture):
    material = make_paint(name, texture)
    # Other colors of the same design, which the game picks from at random.
    for path in sorted(glob.glob(os.path.join(SOURCE, name + "_Color_*.png"))):
        extra = os.path.splitext(os.path.basename(path))[0]
        made = bring_in_texture(extra)
        if made:
            make_paint(name + "_" + extra.rsplit("_", 1)[1], made)
    # Looping over the list hands out copies, so changed ones have to go into a new list.
    slots = []
    for slot in mesh.get_editor_property("materials"):
        slot.set_editor_property("material_interface", material)
        slots.append(slot)
    mesh.set_editor_property("materials", slots)
    unreal.EditorAssetLibrary.save_loaded_asset(mesh)
    worn = mesh.get_editor_property("materials")[0].get_editor_property("material_interface")
    if not worn or worn.get_name() != f"M_{name}":
        complain(f"{name} is not wearing M_{name}")


bad = 0


def complain(text):
    global bad
    bad += 1
    unreal.log_error(text)


for name, height in HEIGHTS.items():
    bring_in(os.path.join(SOURCE, name + ".fbx"))
    mesh = unreal.EditorAssetLibrary.load_asset(f"{TARGET}/{name}")
    if not isinstance(mesh, unreal.SkeletalMesh):
        complain(f"{name} did not import as a skeletal mesh")
        continue
    tall = mesh.get_bounds().box_extent.z * 2
    if abs(tall - height) > 8:
        complain(f"{name} is {tall:.0f} cm tall, expected {height}")
    # Wire the painted colors up by hand, so the look never depends on the importer's defaults.
    texture = bring_in_texture(f"{name}_Color")
    if not texture:
        complain(f"{name}_Color did not import as a texture")
    else:
        paint(mesh, name, texture)
        if name in HIDERS:
            make_hidden(name, texture)
        if name in SHIELDS:
            bring_in_shield(name)
    for move in MOVES + EXTRA.get(name, ()):
        clip_name = f"{name}_{move}"
        bring_in(os.path.join(SOURCE, clip_name + ".fbx"), mesh.get_editor_property("skeleton"))
        if not isinstance(unreal.EditorAssetLibrary.load_asset(f"{TARGET}/{clip_name}"), unreal.AnimSequence):
            complain(f"{clip_name} did not import as an animation")
unreal.EditorAssetLibrary.save_directory(TARGET)
unreal.log(f"Designs: {len(HEIGHTS)} characters with at least {len(MOVES)} moves each, {bad} problems")
