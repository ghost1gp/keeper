# Reaplica la calibración de MW19 (2026-12-26) a los bancos SB_IW_MP5, SB_IW_M4 y SB_IW_AK47 sin reimportar los wav, y pone la cadencia
# medida de la MP5. Commandlet pythonscript con -AllowCommandletAudio. Ver Docs/IW_WEAPON_AUDIO.md, sección 4.
import os
import sys

import unreal

sys.path.insert(0, os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Scripts", "audio"))
import iw_bank_lib as L  # noqa: E402
from iw_bank_ak47_values import EQ as AK_EQ, OVERRIDES as AK_OVERRIDES  # noqa: E402
from iw_bank_m4_values import EQ as M4_EQ, OVERRIDES as M4_OVERRIDES  # noqa: E402

L.retune("mpapa5", "SB_IW_MP5")
L.retune("mike4", "SB_IW_M4", overrides=M4_OVERRIDES, eq=M4_EQ)
L.retune("akilo47", "SB_IW_AK47", overrides=AK_OVERRIDES, eq=AK_EQ)
mp5 = "/Game/_main/DA_Weapon_MP5"
L.writable(mp5)
w = unreal.load_asset(mp5)
L.log("MP5 rpm %.1f -> 800 (ráfagas de MW19: 75,0 ms de media)" % w.get_editor_property("base_rounds_per_minute"))
w.set_editor_property("base_rounds_per_minute", 800.0)
L.EAL.save_loaded_asset(w)
a = unreal.load_asset("/Game/_main/DA_Weapon_AR15")
L.log("AR15 rpm %.1f, banco %s" % (a.get_editor_property("base_rounds_per_minute"), a.get_editor_property("iw_sound_bank")))
L.write_log("iw_bank_retune.txt")
