"""Importa el audio del sistema UMW19AudioComponent (prioridad IW9 -> IW8).
Uso: UnrealEditor-Cmd.exe keeper.uproject -run=pythonscript -script=Scripts/import_mw19_audio.py -nullrhi
Solo importa lo que todavía no existe en /Game/_main/audio/.
"""
import os
import re
import unreal

IW9 = r"D:/Unreal Assets/Sounds/core"
IW8 = r"D:/greyhound/exported_files/modern_warfare_4/sounds"
FLY9 = IW9 + "/fly"
FOLEY8 = IW8 + "/foley"
DEST = "/Game/_main/audio"
PROJ = r"D:/Unreal Projects/keeper"

# (destino, nombre final, ruta fuente)
jobs = []


def add(dest_sub, name, path):
    jobs.append((dest_sub, name, path))


def add_dir(dest_sub, d, pattern, rename=None, skip=None):
    """Agrega todos los .wav de d que cumplen la regex (no recursivo)."""
    if not os.path.isdir(d):
        return
    for f in sorted(os.listdir(d)):
        if not f.lower().endswith(".wav") or not re.match(pattern, f):
            continue
        if skip and re.search(skip, f):
            continue
        base = f[:-4]
        if rename:
            base = rename(base)
        add(dest_sub, base, os.path.join(d, f))


# ---- Pasos por superficie (carpeta destino, carpeta IW9, carpeta IW8) ----
SURF = [
    ("concrete", "concrete", "concrete"),
    ("dirt", "dirt", "dirt"),
    ("grass", "grass_short", "grass_short"),
    ("wood", "wood_floor", "wood_floor"),
    ("metal", "metal_thick", "metal_thick"),
    ("water", "water_puddle", "water_puddle"),
    ("glass", "glass_solid", "glass_solid"),
    ("gravel", "gravel", "gravel"),
    ("sand", "sand", "sand"),
    ("mud", "mud", "mud"),
    ("carpet", "carpet_solid", "carpet_solid"),
]
STEP_RE = r"^step_(walk|run|sprint|jump|land)_"
for dest, d9, d8 in SURF:
    src9 = f"{FLY9}/foot/{d9}"
    src8 = f"{FOLEY8}/foot/{d8}"
    n0 = len(jobs)
    add_dir(f"footsteps/{dest}", src9, STEP_RE)
    if len(jobs) == n0:  # IW9 no tiene la superficie: usar IW8
        add_dir(f"footsteps/{dest}", src8, STEP_RE)

# Prone: prone_<x>_NN.wav -> carpeta de la superficie con el prefijo que usa el código.
PRONE = {
    "concrete": ("concrete", "prone_concrete"), "dirt": ("dirt", "prone_dirt"),
    "grass": ("grass", "prone_grass_short"), "metal": ("metal", "prone_metal_thick"),
    "gravel": ("gravel", "prone_gravel"), "sand": ("sand", "prone_sand"),
    "mud": ("mud", "prone_mud"), "carpet": ("carpet", "prone_carpet_solid"),
}
for src_name, (dest, pref) in PRONE.items():
    add_dir(f"footsteps/{dest}", f"{FLY9}/foot", rf"^prone_{src_name}_\d+\.wav$",
            rename=lambda b, s=src_name, p=pref: b.replace(f"prone_{s}_", f"{p}_"))

# ---- Impactos en carne y agua ----
add_dir("impacts", f"{IW9}/prj/bullet_flesh", r"^bullet_large_flesh_(head|torso|limb)_cls_npc_\d+\.wav$")
add_dir("impacts", f"{IW9}/prj/impacts/bullet/water", r"^blt_water_impact_v1_\d+\.wav$")

# ---- Whizby / cracks supersónicos ----
add_dir("whizby", f"{IW9}/prj/whizby/ar", r"^ar_bullet_crack_(near|med|far)_\d+\.wav$")

# ---- Foley de equipo / ropa / postura ----
add_dir("foley", f"{FLY9}/mvmt/cloth", r"^gear_rattle_(walk|sprint)_cloth_\d+\.wav$")
add_dir("foley", f"{FLY9}/mvmt/cloth/creep", r"^iw9_mvmtstep_cloth_plr_creep_pre_\d+\.wav$")
add_dir("foley", f"{FLY9}/mvmt/vestheavy/gear/military_light", r"^iw9_mvmtstep_gear_military_light_plr_jumpland_\d+\.wav$")
add_dir("foley", f"{FLY9}/stance", r"^mvmt_vestheavy_plr_stance.*\.wav$")

# ---- Slide: starts/stops IW9, loops IW8 ----
add_dir("slide", f"{FLY9}/dtp/slide/starts", r".*_slide_start_\d+\.wav$")
add_dir("slide", f"{FLY9}/dtp/slide/stops", r".*_slide_stop_\d+\.wav$")
LOOPS = {
    "concrete": "plr_slide_concrete_lp", "dirt": "plr_slide_dirt_lp", "grass": "plr_slide_grass_lp",
    "gravel": "plr_slide_gravel_lp", "sand": "plr_slide_sand_lp", "mud": "plr_slide_mud_lp",
    "carpet": "plr_slide_carpet", "metal": "plr_slide_metal_thick", "wood": "plr_slide_wood_solid_lp",
}
for folder, name in LOOPS.items():
    p = f"{FOLEY8}/dtp/slide/{folder}/{name}.wav"
    if os.path.exists(p):
        add("slide", name, p)

# ---- Mantle ----
add_dir("mantle", f"{FLY9}/mantle", r"^iw9_mantle_(gear_mil_med|cloth)_(32|48|56)over_\d+\.wav$")

# ---- Filtrar los ya importados ----
tasks = []
seen = set()
skipped = 0
for dest_sub, name, path in jobs:
    key = (dest_sub, name)
    if key in seen:
        continue
    seen.add(key)
    obj_path = f"{DEST}/{dest_sub}/{name}"
    if unreal.EditorAssetLibrary.does_asset_exist(obj_path):
        skipped += 1
        continue
    t = unreal.AssetImportTask()
    t.set_editor_property("filename", path)
    t.set_editor_property("destination_path", f"{DEST}/{dest_sub}")
    t.set_editor_property("destination_name", name)
    t.set_editor_property("replace_existing", False)
    t.set_editor_property("automated", True)
    t.set_editor_property("save", True)
    tasks.append(t)

unreal.log(f"[AUDIOIMPORT] total={len(seen)} ya_existentes={skipped} a_importar={len(tasks)}")
BATCH = 100
ok = 0
for i in range(0, len(tasks), BATCH):
    chunk = tasks[i:i + BATCH]
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(chunk)
    ok += sum(1 for t in chunk if t.get_editor_property("imported_object_paths"))
unreal.log(f"[AUDIOIMPORT] importados={ok} de {len(tasks)}")

# Resumen por carpeta
from collections import Counter
c = Counter(t.get_editor_property("destination_path") for t in tasks
            if t.get_editor_property("imported_object_paths"))
for k, v in sorted(c.items()):
    unreal.log(f"[AUDIOIMPORT] {k}: {v}")
