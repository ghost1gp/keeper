param([string]$Weapon = "m4", [string]$Tag = "a", [string]$Extra = "", [double]$RearFrac = -1)
# Desfase entre el alza trasera y el poste delantero en ADS caminando en 8 direcciones (keeper). Mismos pasos que
# sway_calib.ps1, con [POSELOG] por cuadro: por dirección, (alza - poste) en px a 1080p respecto del reposo y su
# oscilación p10-p90. Comparar con sight_gap_video.awk sobre M4-Kastov-ADS-Sway-8dir.mp4.
$dirs = [ordered]@{ adelante = "walk_forward"; atras = "walk_back"; derecha = "walk_right"; izquierda = "walk_left"; adel_der = "walk_forward+walk_right";
	atras_izq = "walk_back+walk_left"; atras_der = "walk_back+walk_right"; adel_izq = "walk_forward+walk_left" }
$steps = @("idle 5", "exec=cg_testCamLog~1 0.05")
if ($RearFrac -ge 0) { $steps += "exec=cg_testRearFrac~$RearFrac 0.05" }
if ($Extra) { foreach ($e in $Extra.Split(";")) { $steps += "exec=$($e.Trim().Replace(" ", "~")) 0.05" } }
if ($Weapon -eq "m4") { $steps += @("slot2 3", "idle 1.5") }
$steps += @("ads 1.0", "seed=1+name=reposo+ads 1.6")
foreach ($d in $dirs.Keys) { $steps += "seed=1+name=$d+ads+$($dirs[$d]) 3.0"; $steps += "ads 1.0" }
$cmds = (($steps | ForEach-Object { "cg_autoTest $_" }) + @("cg_autoTest quit")) -join ","
$log = "sightgap_$($Weapon)_$Tag.log"
$p = Start-Process -FilePath "D:\Program Files\Epic Games\UE_5.5\Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList ('"D:\Unreal Projects\keeper\keeper.uproject" /Game/proto -game -windowed -ResX=960 -ResY=540 -UseFixedTimeStep -FPS=60 -log=' + $log + ' -ExecCmds="' + $cmds + '"') -PassThru
$p.WaitForExit(600000) | Out-Null
& "C:\Program Files\Git\usr\bin\gawk.exe" -f "$PSScriptRoot\sight_gap_keeper.awk" "D:\Unreal Projects\keeper\Saved\Logs\$log"
