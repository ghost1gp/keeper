param([string]$Tag = "a", [string]$Extra = "")
# Agacharse y pararse varias veces (video jump-crouch-prone-to-implement.mp4, 40,7-47 s) con [CAMLOG] por cuadro:
# altura de la cámara, poste delantero en pantalla y giro del arma. Al final, ADS parado y agachado.
$steps = @("idle 5", "exec=cg_testCamLog~1 0.05")
if ($Extra) { foreach ($e in $Extra.Split(";")) { $steps += "exec=$($e.Trim().Replace(" ", "~")) 0.05" } }
$steps += @("seed=1+name=parado 1.0", "seed=1+name=c1+crouch 1.2", "seed=1+name=c2+crouch 1.2", "seed=1+name=c3+crouch 1.2", "seed=1+name=c4+crouch 1.2", "seed=1+name=c5+crouch 1.2", "seed=1+name=agachado 1.0", "seed=1+name=agachado_ads+ads 1.5", "seed=1+name=c6+crouch+ads 1.5", "seed=1+name=parado_ads+ads 1.0", "idle 0.5")
$cmds = (($steps | ForEach-Object { "cg_autoTest $_" }) + @("cg_autoTest quit")) -join ","
$log = "crouchlog_$Tag.log"
$p = Start-Process -FilePath "D:\Program Files\Epic Games\UE_5.5\Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList ('"D:\Unreal Projects\keeper\keeper.uproject" /Game/proto -game -windowed -ResX=960 -ResY=540 -UseFixedTimeStep -FPS=60 -log=' + $log + ' -ExecCmds="' + $cmds + '"') -PassThru
$p.WaitForExit(600000) | Out-Null
"log: D:\Unreal Projects\keeper\Saved\Logs\$log"
