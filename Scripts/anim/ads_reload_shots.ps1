param([string]$Tag = "a", [string]$Weapon = "kastov", [string]$Extra = "", [int]$Every = 6)
# Recarga en ADS (video 2026-12-02 03-11-31: Kastov 26,8-30 s, M4 57,6-59,6 s). Capturas a 1280x720 cada $Every cuadros:
# ADS quieto, recarga apuntando y un rato después. Sale un montaje en Saved\adsreload_<arma>_<tag>.jpg.
$steps = @("idle 5")
if ($Extra) { foreach ($e in $Extra.Split(";")) { $steps += "exec=$($e.Trim().Replace(" ", "~")) 0.05" } }
if ($Weapon -eq "m4") { $steps += @("slot2 3", "idle 1.5") }
$steps += @("ads 1.2", "ads+fire 0.35", "ads 0.6", "ads+reload+rec 0.05", "ads+rec 3.2", "idle 0.3")
$cmds = (($steps | ForEach-Object { "cg_autoTest $_" }) + @("cg_autoTest quit")) -join ","
$shotDir = "D:\Unreal Projects\keeper\Saved\Screenshots\WindowsEditor"
$before = @(Get-ChildItem $shotDir -Filter *.png -ErrorAction SilentlyContinue | ForEach-Object FullName)
$p = Start-Process -FilePath "D:\Program Files\Epic Games\UE_5.5\Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList ('"D:\Unreal Projects\keeper\keeper.uproject" /Game/proto -game -windowed -ResX=1280 -ResY=720 -UseFixedTimeStep -FPS=60 -log=adsreload_' + $Weapon + '_' + $Tag + '.log -ExecCmds="' + $cmds + '"') -PassThru
$p.WaitForExit(600000) | Out-Null
$new = Get-ChildItem $shotDir -Filter *.png | Where-Object { $before -notcontains $_.FullName } | Sort-Object LastWriteTime
$out = "D:\Unreal Projects\keeper\Saved\adsreload_$($Weapon)_$Tag"; Remove-Item -Recurse -Force $out -ErrorAction SilentlyContinue; New-Item -ItemType Directory -Force $out | Out-Null
$i = 0; foreach ($f in $new) { if ($i % $Every -eq 0) { Copy-Item $f.FullName (Join-Path $out ("f_{0:D3}_{1:F2}.png" -f $i, ($i / 60))) }; $i++ }
& "$PSScriptRoot\..\video\montage.ps1" -Dir $out -Out "D:\Unreal Projects\keeper\Saved\adsreload_$($Weapon)_$Tag.jpg" -Cols 7 -TileW 280 -Filter "*.png"
"$i capturas"
