param([string]$Tag = "a", [string]$Extra = "")
# Saltos en el lugar y en 4 direcciones (video Call of Duty 2026-11-27 00-07-40.mp4, 46,9-75 s) con [CAMLOG] por cuadro.
$steps = @("idle 5", "exec=cg_testCamLog~1 0.05")
if ($Extra) { foreach ($e in $Extra.Split(";")) { $steps += "exec=$($e.Trim().Replace(" ", "~")) 0.05" } }
$steps += @("seed=1+name=parado 1.0", "seed=1+name=j1+jump 1.5", "seed=1+name=j2+jump 1.5", "idle 0.5")
$cmds = (($steps | ForEach-Object { "cg_autoTest $_" }) + @("cg_autoTest quit")) -join ","
$log = "jumplog_$Tag.log"
$p = Start-Process -FilePath "D:\Program Files\Epic Games\UE_5.5\Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList ('"D:\Unreal Projects\keeper\keeper.uproject" /Game/proto -game -windowed -ResX=960 -ResY=540 -UseFixedTimeStep -FPS=60 -log=' + $log + ' -ExecCmds="' + $cmds + '"') -PassThru
$p.WaitForExit(600000) | Out-Null
"log: D:\Unreal Projects\keeper\Saved\Logs\$log"
