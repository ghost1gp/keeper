param([string]$Tag = "a", [string]$Weapon = "kastov", [string]$Extra = "", [int]$Every = 15, [double]$Secs = 7)
# Capturas del inspect a 1280x720 cada $Every cuadros (para ver la bala en la recámara con el cerrojo abierto, el
# cargador, etc.). Montaje en Saved\inspect_<arma>_<tag>.jpg.
$steps = @("idle 5")
if ($Extra) { foreach ($e in $Extra.Split(";")) { $steps += "exec=$($e.Trim().Replace(" ", "~")) 0.05" } }
if ($Weapon -eq "m4") { $steps += @("slot2 3", "idle 1.5") }
$steps += @("inspect+rec 0.05", "rec $Secs", "idle 0.3")
$cmds = (($steps | ForEach-Object { "cg_autoTest $_" }) + @("cg_autoTest quit")) -join ","
$shotDir = "D:\Unreal Projects\keeper\Saved\Screenshots\WindowsEditor"
$before = @(Get-ChildItem $shotDir -Filter *.png -ErrorAction SilentlyContinue | ForEach-Object FullName)
$p = Start-Process -FilePath "D:\Program Files\Epic Games\UE_5.5\Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList ('"D:\Unreal Projects\keeper\keeper.uproject" /Game/proto -game -windowed -ResX=1280 -ResY=720 -UseFixedTimeStep -FPS=60 -log=inspect_' + $Weapon + '_' + $Tag + '.log -ExecCmds="' + $cmds + '"') -PassThru
$p.WaitForExit(600000) | Out-Null
$new = Get-ChildItem $shotDir -Filter *.png | Where-Object { $before -notcontains $_.FullName } | Sort-Object LastWriteTime
$out = "D:\Unreal Projects\keeper\Saved\inspect_$($Weapon)_$Tag"; Remove-Item -Recurse -Force $out -ErrorAction SilentlyContinue; New-Item -ItemType Directory -Force $out | Out-Null
$i = 0; foreach ($f in $new) { if ($i % $Every -eq 0) { Copy-Item $f.FullName (Join-Path $out ("f_{0:D3}_{1:F2}.png" -f $i, ($i / 60))) }; $i++ }
& "$PSScriptRoot\..\video\montage.ps1" -Dir $out -Out "D:\Unreal Projects\keeper\Saved\inspect_$($Weapon)_$Tag.jpg" -Cols 7 -TileW 280 -Filter "*.png"
"$i capturas"
