# Importa los PNG de la carpeta pngs/ del proyecto como texturas de UI en /Game/_main/ui/hud.
# Uso (editor cerrado):
#   UnrealEditor-Cmd.exe "D:\Unreal Projects\keeper\keeper.uproject" -run=pythonscript
#       -script="D:\Unreal Projects\keeper\Scripts\import_hud_pngs.py" -unattended -nosplash
import os
import unreal

SRC_DIR = os.path.join(unreal.Paths.project_dir(), "pngs")
DEST = "/Game/_main/ui/hud"

tasks = []
for name in sorted(os.listdir(SRC_DIR)):
    if not name.lower().endswith(".png"):
        continue
    t = unreal.AssetImportTask()
    t.filename = os.path.join(SRC_DIR, name)
    t.destination_path = DEST
    t.automated = True
    t.replace_existing = True
    t.save = False
    tasks.append(t)

unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)

for t in tasks:
    for path in t.imported_object_paths:
        tex = unreal.load_asset(path)
        if isinstance(tex, unreal.Texture2D):
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
            tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
            tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
            tex.set_editor_property("srgb", True)
            tex.set_editor_property("filter", unreal.TextureFilter.TF_NEAREST)
            unreal.EditorAssetLibrary.save_loaded_asset(tex)
            unreal.log("[HUD] importada " + path)
