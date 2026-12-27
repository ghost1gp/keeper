# Banco de alias IW de la M4 (MW19 iw8_mike4), 2026-12-11. Commandlet pythonscript con -AllowCommandletAudio.
# Todo sale de weapon_ar_mike4.all.sabs.csv con la plantilla de la MP5 (iw_bank_lib). Volúmenes, tonos y EQ medidos
# en video: iw_bank_m4_values.py. Para calibrar, grabar con Scripts/video/iw_fire_rec.ps1 y medir con
# Scripts/video/iw_calib/score.ps1 contra un video, y poner lo medido en `overrides`.
# Cadena de la M4 (más larga que la de la MP5): clic de primer tiro (fire_dryfire), estampido, mecánica, sub, aire de rifle
# (ext1/int1) y una cadena propia para la bala que vacía el cargador (clic + last_plr + last_plr_mech + sub).
import os
import sys

import unreal

sys.path.insert(0, os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Scripts", "audio"))
import iw_bank_lib as L  # noqa: E402
from iw_bank_m4_values import EQ, OVERRIDES  # noqa: E402

L.build_bank(
    "mike4", "SB_IW_M4", unreal.IWWeaponClass.ASSAULT_RIFLE, da_path="/Game/_main/DA_Weapon_AR15",
    # weap_ar2_fire_plr_atmo_ext1 (el aire exterior que pide la tabla) no está en ningún volcado: el genérico de rifle.
    substitutes={"weap_ar2_fire_plr_atmo_ext1": "weap_ar_fire_plr_atmo_ext1"},
    overrides=OVERRIDES, eq=EQ,
)
L.write_log("iw_bank_m4.txt")
