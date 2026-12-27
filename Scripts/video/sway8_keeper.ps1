param([string]$Weapon = "m4", [string]$Tag = "a", [string]$Extra = "")
# Sway caminando en ADS en las 8 direcciones con [POSELOG] por cuadro (cg_testCamLog 1): poste (corrimiento medio y
# oscilación p10-p90), desfase alza-poste (rear2 - poste) y período dominante del paso en x e y. Se compara con
# OJO (2026-12-27): en la AR15/MP5 `rear2` es un punto sintetico a ~7 cm del ojo (el aro real esta a 14,6): exagera el desfase x2.
# Para esas armas medir sobre la imagen: Scripts/video/shot_match/swp.ps1 + swr.py.
# sway8_video.txt (M4-Kastov-ADS-Sway-8dir.mp4, medido con [Sway]::Run y sway8.awk). px a 1080p.
$Root = (Resolve-Path "$PSScriptRoot\..\..").Path
$dirs = [ordered]@{ adelante = "walk_forward"; atras = "walk_back"; derecha = "walk_right"; izquierda = "walk_left"; adel_der = "walk_forward+walk_right";
	atras_izq = "walk_back+walk_left"; atras_der = "walk_back+walk_right"; adel_izq = "walk_forward+walk_left" }
$steps = @("idle 5", "exec=cg_testCamLog~1 0.05")
if ($Extra) { foreach ($e in $Extra.Split(";")) { $steps += "exec=$($e.Trim().Replace(" ", "~")) 0.05" } }
if ($Weapon -eq "m4") { $steps += @("slot2 3", "idle 1.5") }
$steps += @("ads 1.0", "seed=1+name=reposo+ads 1.6")
$steps += @("seed=1+name=calent+ads+walk_forward 2.0", "ads 1.0")
foreach ($d in $dirs.Keys) { $steps += "seed=1+name=$d+ads+$($dirs[$d]) 4.0"; $steps += "ads 1.0" }
$cmds = (($steps | ForEach-Object { "cg_autoTest $_" }) + @("cg_autoTest quit")) -join ","
$log = "sway8_$($Weapon)_$Tag.log"
$p = Start-Process -FilePath "D:\Program Files\Epic Games\UE_5.5\Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList ('"' + $Root + '\keeper.uproject" /Game/proto -game -windowed -ResX=960 -ResY=540 -UseFixedTimeStep -FPS=60 -log=' + $log + ' -ExecCmds="' + $cmds + '"') -PassThru
$p.WaitForExit(900000) | Out-Null
$ri = if ($Weapon -eq "m4") { 12 } else { 6 } # alza: rear2 (eje del arma) en la M4; rear (entre tag_reflex y el poste) en la Kastov
& "C:\Program Files\Git\usr\bin\gawk.exe" -v RI=$ri -f "$PSScriptRoot\sway8.awk" "$Root\Saved\Logs\$log"
