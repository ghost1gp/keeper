# Banco de alias IW del Kastov 762 con el sonido del AK-47 de MW19 (iw8_akilo47), 2026-12-27.
# Mismo sistema que la M4 (iw_bank_lib). Commandlet pythonscript con -AllowCommandletAudio. Para cambiar solo valores,
# iw_bank_retune.py.
# Cadena de la tabla weapon_ar_akilo47: clic de primer tiro -> estampido -> mecánica -> sub -> aire de rifle (ext1/int1).
# El AK no tiene cadena propia de última bala. El gatillo en vacío es deadtrigger.
# Faltan en todos los volcados: fire_first 02-06 y sus versiones _ads (suena siempre el 01) y disconnector (no se usa).
import os
import sys

import unreal

sys.path.insert(0, os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Scripts", "audio"))
import iw_bank_lib as L  # noqa: E402
from iw_bank_ak47_values import EQ, OVERRIDES  # noqa: E402

L.build_bank("akilo47", "SB_IW_AK47", unreal.IWWeaponClass.ASSAULT_RIFLE, da_path="/Game/_main/DA_Weapon_Kastov762",
             # La tabla pide lfe_01_8ms (el mismo sub con 8 ms de silencio delante), que no está en ningún volcado:
             # se usa lfe_01 y el retardo va en el banco (medido en el video: +9 ms).
             substitutes={"weap_akilo47_fire_plr_lfe_01_8ms": "weap_akilo47_fire_plr_lfe_01"},
             overrides=OVERRIDES, eq=EQ)
L.write_log("iw_bank_ak47.txt")