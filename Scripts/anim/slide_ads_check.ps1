param([string]$Tag = "a", [string]$Extra = "")
# Bug de Ghost: deslizarse y apuntar ("desfase"). Esprinta, entra al slide y aprieta ADS durante el slide; registra
# [CAMLOG]/[POSELOG] por cuadro (poste en pantalla, ADS, giro del arma) y métricas de saltos de mano/arma.
$steps = @("idle 5", "exec=cg_testCamLog~1 0.05")
if ($Extra) { foreach ($e in $Extra.Split(";")) { $steps += "exec=$($e.Trim().Replace(" ", "~")) 0.05" } }
$steps += @("seed=1+name=slide+sprint+crouch@0.8 1.0", "seed=1+name=slide_ads+walk_forward+ads 1.2", "seed=1+name=fin_ads+ads 1.0", "idle 1",
	"turn_right 2", "seed=1+name=slide2+sprint+crouch@0.8 1.05", "seed=1+name=slide2_ads_tarde+walk_forward 0.25", "seed=1+name=slide2_ads+walk_forward+ads 1.2", "idle 0.5")
$cmds = (($steps | ForEach-Object { "cg_autoTest $_" }) + @("cg_autoTest quit")) -join ","
$log = "slideads_$Tag.log"
$p = Start-Process -FilePath "D:\Program Files\Epic Games\UE_5.5\Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList ('"D:\Unreal Projects\keeper\keeper.uproject" /Game/proto -game -windowed -ResX=960 -ResY=540 -UseFixedTimeStep -FPS=60 -log=' + $log + ' -ExecCmds="' + $cmds + '"') -PassThru
$p.WaitForExit(600000) | Out-Null
foreach ($l in (Select-String -Path "D:\Unreal Projects\keeper\Saved\Logs\$log" -Pattern '\[METRIC\] (\w+)\.(hand_pop|gun_pop|rel_pop|anim_pop|hand_max)=(-?[0-9.]+)')) { $g = $l.Matches[0].Groups; "  {0,-20} {1,-9} {2}" -f $g[1].Value, $g[2].Value, $g[3].Value }
"log: D:\Unreal Projects\keeper\Saved\Logs\$log"
