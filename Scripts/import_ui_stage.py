"""Importa Saved/UIStage/<carpeta>/*.png (ver ui_stage.py) en /Game/_main/ui/<carpeta> como texturas de interfaz. Saltea lo que ya existe.
UnrealEditor-Cmd.exe keeper.uproject -run=pythonscript -script=Scripts/import_ui_stage.py -nullrhi -unattended
"""
import os
import unreal

ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()) + "UIStage"
eal = unreal.EditorAssetLibrary
new = 0
for base, _, files in os.walk(ROOT):
    dest = "/Game/_main/ui/" + os.path.relpath(base, ROOT).replace("\\", "/")
    for f in sorted(files):
        name = os.path.splitext(f)[0]
        if not f.lower().endswith(".png") or eal.does_asset_exist(f"{dest}/{name}"):
            continue
        t = unreal.AssetImportTask()
        for k, v in (("filename", os.path.join(base, f)), ("destination_path", dest), ("destination_name", name), ("automated", True), ("replace_existing", False), ("save", False)):
            t.set_editor_property(k, v)
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
        a = unreal.load_asset(f"{dest}/{name}")
        if not a:
            unreal.log_error(f"[UI] no entro {dest}/{name}")
            continue
        for k, v in (("compression_settings", unreal.TextureCompressionSettings.TC_BC7), ("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_FROM_TEXTURE_GROUP),
                     ("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI), ("srgb", True), ("never_stream", True)):
            a.set_editor_property(k, v)
        eal.save_loaded_asset(a)
        new += 1
unreal.log(f"[UI] {new} texturas nuevas")
