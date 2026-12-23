"""Imports the four plain bodies and their moves from Art/Bodies into /Game/Bodies. Safe to run again; it replaces them.

  UnrealEditor-Cmd.exe RumbleBorough.uproject -AllowCommandletRendering -run=pythonscript -script="Tools/import_bodies.py"
"""
import glob
import os

import unreal

SOURCE = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Art", "Bodies")
TARGET = "/Game/Bodies"
HEIGHTS = {"Small": 162, "Medium": 179, "Slim": 189, "Large": 211}
MOVES = ("Idle", "Walk", "Run", "Panic", "Wave", "Jump", "Fall", "Land", "Attack", "AttackB", "Guard", "Hit",
         "Lift", "Hold", "Throw", "Lower", "Scoop", "Cradle", "SetDown", "Held", "Cradled", "Rip", "Bat", "Swing", "Aim", "Shoot",
         "Stance", "Jab", "Cross", "Uppercut", "Kick", "Heavy", "Block", "BlockHit", "Dodge", "HitB", "Down", "GetUp")
EXTRA = {"Medium": ("Mallet", "MalletB", "Smash", "Upswing")}  # for whoever fights with a mallet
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
        options.set_editor_property("import_materials", False)  # the game paints them by role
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
    slots = [str(m.get_editor_property("material_slot_name")) for m in mesh.get_editor_property("materials")]
    if not any("Dark" in s for s in slots) or not any("Main" in s for s in slots):
        complain(f"{name} needs Main and Dark material slots, found {slots}")
    for move in MOVES + EXTRA.get(name, ()):
        clip_name = f"{name}_{move}"
        bring_in(os.path.join(SOURCE, clip_name + ".fbx"), mesh.get_editor_property("skeleton"))
        if not isinstance(unreal.EditorAssetLibrary.load_asset(f"{TARGET}/{clip_name}"), unreal.AnimSequence):
            complain(f"{clip_name} did not import as an animation")
unreal.EditorAssetLibrary.save_directory(TARGET)
unreal.log(f"Bodies: {len(HEIGHTS)} bodies with at least {len(MOVES)} moves each, {bad} problems")
