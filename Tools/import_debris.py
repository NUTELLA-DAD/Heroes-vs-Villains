"""Imports the broken building and road pieces from Art/Debris into /Game/RB/Debris. Safe to run again; it replaces them.

  UnrealEditor-Cmd.exe RumbleBorough.uproject -AllowCommandletRendering -run=pythonscript -script="Tools/import_debris.py"
"""
import glob
import os

import unreal

SOURCE = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Art", "Debris")
TARGET = "/Game/RB/Debris"
SLOTS = {"Wall", "Dark", "Trim", "Glass", "Iron", "Inside", "Shop", "Road", "Under", "Pit", "Deep"}
FLAT = ("Crater", "Crack")  # lie on the road, reach past a block and have no collision


def task_for(path):
    options = unreal.FbxImportUI()
    options.set_editor_property("automated_import_should_detect_type", False)
    options.set_editor_property("import_as_skeletal", False)
    options.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
    options.set_editor_property("import_materials", False)
    options.set_editor_property("import_textures", False)
    data = options.get_editor_property("static_mesh_import_data")
    data.set_editor_property("combine_meshes", True)
    data.set_editor_property("auto_generate_collision", False)  # each file brings its own collision shape
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", path)
    task.set_editor_property("destination_path", TARGET)
    task.set_editor_property("destination_name", os.path.splitext(os.path.basename(path))[0])
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", True)
    task.set_editor_property("options", options)
    return task


def problems(name):
    """The game relies on size, facing, slot names and collision, so check them all."""
    mesh = unreal.EditorAssetLibrary.load_asset(f"{TARGET}/{name}")
    if not isinstance(mesh, unreal.StaticMesh):
        return ["did not import as a static mesh"]
    found = []
    box = mesh.get_bounding_box()
    limit = 260 if name.startswith(FLAT) else 130
    if max(abs(v) for p in (box.min, box.max) for v in (p.x, p.y, p.z)) > limit or (box.max - box.min).length() < 30:
        found.append(f"unexpected size {box.min} to {box.max}, a block is 200 across")
    if name.startswith(("Window", "Shop")) and box.max.y > -50:
        found.append("the wall should face -Y")
    names = {str(m.get_editor_property("material_slot_name")) for m in mesh.get_editor_property("static_materials")}
    if not names <= SLOTS:
        found.append(f"unexpected material slots {names}")
    if not name.startswith(FLAT) and len(mesh.get_editor_property("body_setup").get_editor_property("agg_geom").get_editor_property("convex_elems")) < 1:
        found.append("no collision shape")
    return found


paths = sorted(glob.glob(os.path.join(SOURCE, "*.fbx")))
# Unreal 5.9's newer FBX importer drops the UCX_ collision shapes in these files, and rubble then falls through the street.
unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task_for(p) for p in paths])
unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")
bad = 0
for path in paths:
    piece = os.path.splitext(os.path.basename(path))[0]
    for problem in problems(piece):
        bad += 1
        unreal.log_error(f"{piece}: {problem}")
unreal.EditorAssetLibrary.save_directory(TARGET)
unreal.log(f"Debris: {len(paths)} pieces, {bad} problems")
