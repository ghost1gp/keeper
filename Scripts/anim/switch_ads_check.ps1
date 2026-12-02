param([string]$Tag = "a", [string]$Extra = "")
# Bug de Ghost: cambiar de arma manteniendo apretado el ADS hasta que entra. Mide saltos de la mano y del arma
# (hand_pop, gun_pop, rel_pop) en el paso del cambio con ADS apretado, después de un ADS normal con la primera arma.
$steps = @("idle 5")
if ($Extra) { foreach ($e in $Extra.Split(";")) { $steps += "exec=$($e.Trim().Replace(" ", "~")) 0.05" } }
$a = if ($NoAds) { "" } else { "+ads" }
$steps += @("seed=1+name=ads_kastov+ads 1.2", "idle 1", "seed=1+name=cambio_m4+slot2$a 3.0", "idle 1", "seed=1+name=cambio_kastov+slot1$a 3.0", "idle 0.5")
$cmds = (($steps | ForEach-Object { "cg_autoTest $_" }) + @("cg_autoTest quit")) -join ","
$log = "switchads_$Tag.log"
$p = Start-Process -FilePath "D:\Program Files\Epic Games\UE_5.5\Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList ('"D:\Unreal Projects\keeper\keeper.uproject" /Game/proto -game -windowed -ResX=960 -ResY=540 -UseFixedTimeStep -FPS=60 -log=' + $log + ' -ExecCmds="' + $cmds + '"') -PassThru
$p.WaitForExit(600000) | Out-Null
foreach ($l in (Select-String -Path "D:\Unreal Projects\keeper\Saved\Logs\$log" -Pattern '\[METRIC\] (\w+)\.(hand_pop|gun_pop|rel_pop|anim_pop|hand_max)=(-?[0-9.]+)')) { $g = $l.Matches[0].Groups; "  {0,-20} {1,-9} {2}" -f $g[1].Value, $g[2].Value, $g[3].Value }
