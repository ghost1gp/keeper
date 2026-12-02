param([string]$Weapon = "kastov", [string]$Tag = "a", [string]$Extra = "", [double]$Burst = 2.0)
# Ráfaga en ADS con [CAMLOG] por cuadro (rotación de la cámara con retroceso, sacudón y roll; FOV del mundo) para medir el
# temblor tiro a tiro con Scripts/video/shot_jitter.awk igual que en un video de MW19.
$steps = @("idle 5", "exec=cg_testCamLog~1 0.05", "exec=cg_testSightLog~1 0.05")
if ($Extra) { foreach ($e in $Extra.Split(";")) { $steps += "exec=$($e.Trim().Replace(" ", "~")) 0.05" } }
if ($Weapon -eq "m4") { $steps += @("slot2 3", "idle 1.5") }
$steps += @("seed=1+name=quieto+ads 2.0", "seed=1+name=rafaga+ads+fire $Burst", "seed=1+name=fin+ads 0.5")
$cmds = (($steps | ForEach-Object { "cg_autoTest $_" }) + @("cg_autoTest quit")) -join ","
$log = "burst_$($Weapon)_$Tag.log"
$p = Start-Process -FilePath "D:\Program Files\Epic Games\UE_5.5\Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList ('"D:\Unreal Projects\keeper\keeper.uproject" /Game/proto -game -windowed -ResX=960 -ResY=540 -UseFixedTimeStep -FPS=60 -log=' + $log + ' -ExecCmds="' + $cmds + '"') -PassThru
$p.WaitForExit(600000) | Out-Null
# Serie "t vx vy" (px a 1080p por cuadro; +x derecha, +y abajo como el fondo del video invertido) con tiempo continuo.
$out = "D:\Unreal Projects\keeper\Saved\Logs\burst_$($Weapon)_$Tag.txt"
& "C:\Program Files\Git\usr\bin\gawk.exe" -f "$PSScriptRoot\camlog_to_view.awk" "D:\Unreal Projects\keeper\Saved\Logs\$log" | Set-Content -Encoding ascii $out
$out
