# Vuelca un banco IW a texto (para comparar antes/después de regenerarlo).
# Uso: UnrealEditor-Cmd.exe keeper.uproject -run=pythonscript -script="Scripts/audio/iw_bank_dump.py SB_IW_MP5 salida.txt" -nullrhi
import sys
import unreal

name = sys.argv[1] if len(sys.argv) > 1 else "SB_IW_MP5"
out = sys.argv[2] if len(sys.argv) > 2 else unreal.Paths.project_saved_dir() + "Logs/iw_bank_dump_%s.txt" % name
b = unreal.load_asset("/Game/_main/audio/iw/" + name)
L = []
for p in ("weapon_class", "source_alias_table", "volume", "low_ammo_rounds", "burst_ramp_shots", "burst_gap_sec"):
    L.append("%s = %s" % (p, b.get_editor_property(p)))
for e in b.get_editor_property("bus_eq"):
    L.append("eq %.1f Hz %.2f dB %.2f oct" % (e.get_editor_property("frequency_hz"), e.get_editor_property("gain_db"),
                                          e.get_editor_property("bandwidth_octaves")))
for a in b.get_editor_property("aliases"):
    row = []
    for p in ("name", "role", "enabled", "trigger", "skip_on_last_round", "space", "volume", "volume_ads", "burst_drop_db",
              "burst_drop_db_ads", "max_voices", "voice_steal_fade_sec"):
        v = a.get_editor_property(p)
        row.append("%s=%s" % (p, ("%.4f" % v) if isinstance(v, float) else v))
    L.append(" ".join(row))
    for p in ("variations", "variations_ads"):
        L.append("    %s: %s" % (p, " ".join(s.get_path_name() if s else "NINGUNO" for s in a.get_editor_property(p))))
open(out, "w", encoding="utf-8").write("\n".join(L) + "\n")
unreal.log("[IWDUMP] %s -> %s (%d alias)" % (name, out, len(b.get_editor_property("aliases"))))
