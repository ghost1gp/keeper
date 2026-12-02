param([string]$Tag = "a", [string]$Extra = "", [string]$Weapon = "kastov")
# Canteo del arma en ADS (video jump-crouch-prone-to-implement.mp4, 61,9-62,5 s: el alza queda girada ~3,5° y el fondo
# nivelado). Capturas a 1920x1080: cadera y ADS a 0,1 / 0,25 / 0,5 / 1,0 s de apretar.
$steps = @("idle 5")
if ($Extra) { foreach ($e in $Extra.Split(";")) { $steps += "exec=$($e.Trim().Replace(" ", "~")) 0.05" } }
if ($Weapon -eq "m4") { $steps += @("slot2 3", "idle 1.5") }
$steps += @("shot 0.5", "ads 0.1", "ads+shot 0.15", "ads+shot 0.25", "ads+shot 0.5", "ads+shot 0.3", "idle 0.3")
$cmds = (($steps | ForEach-Object { "cg_autoTest $_" }) + @("cg_autoTest quit")) -join ","
$shotDir = "D:\Unreal Projects\keeper\Saved\Screenshots\WindowsEditor"
$before = @(Get-ChildItem $shotDir -Filter *.png -ErrorAction SilentlyContinue | ForEach-Object FullName)
$p = Start-Process -FilePath "D:\Program Files\Epic Games\UE_5.5\Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList ('"D:\Unreal Projects\keeper\keeper.uproject" /Game/proto -game -windowed -ResX=1920 -ResY=1080 -UseFixedTimeStep -FPS=60 -log=adscant_' + $Tag + '.log -ExecCmds="' + $cmds + '"') -PassThru
$p.WaitForExit(600000) | Out-Null
$new = Get-ChildItem $shotDir -Filter *.png | Where-Object { $before -notcontains $_.FullName } | Sort-Object LastWriteTime
$out = "D:\Unreal Projects\keeper\Saved\adscant_$Tag"; New-Item -ItemType Directory -Force $out | Out-Null
Add-Type -AssemblyName System.Drawing
$i = 0; foreach ($f in $new) { $b = [Drawing.Image]::FromFile($f.FullName); $b.Save((Join-Path $out ("f_{0:D2}_{1}.jpg" -f $i, $i)), [Drawing.Imaging.ImageFormat]::Jpeg); $b.Dispose(); $i++ }
"$i capturas en $out"
