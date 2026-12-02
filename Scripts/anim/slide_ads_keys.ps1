param([string]$Tag = "a", [string]$Extra = "")
# Slide + ADS con teclas reales (Enhanced Input): W + Shift para esprintar, C para el slide, clic derecho para apuntar
# durante el slide y después quieto con el ADS apretado. [CAMLOG] y [SPRINTLOG] por cuadro.
$steps = @("idle 5", "exec=cg_testCamLog~1 0.05")
if ($Extra) { foreach ($e in $Extra.Split(";")) { $steps += "exec=$($e.Trim().Replace(" ", "~")) 0.05" } }
$steps += @("seed=1+name=sprint+key=w+key=leftshift+sprintlog 0.8", "seed=1+name=slide+key=w+key=leftshift+key=c+sprintlog 0.15",
	"seed=1+name=slide_ads+key=w+key=leftshift+key=rightmousebutton+sprintlog 1.2", "seed=1+name=fin_ads+key=rightmousebutton+sprintlog 1.0", "idle 0.5")
$cmds = (($steps | ForEach-Object { "cg_autoTest $_" }) + @("cg_autoTest quit")) -join ","
$log = "slideadskeys_$Tag.log"
$p = Start-Process -FilePath "D:\Program Files\Epic Games\UE_5.5\Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList ('"D:\Unreal Projects\keeper\keeper.uproject" /Game/proto -game -windowed -ResX=960 -ResY=540 -UseFixedTimeStep -FPS=60 -log=' + $log + ' -ExecCmds="' + $cmds + '"') -PassThru
$p.WaitForExit(600000) | Out-Null
"log: D:\Unreal Projects\keeper\Saved\Logs\$log"
