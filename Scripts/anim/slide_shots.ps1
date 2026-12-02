param([string]$Tag = "a", [string]$Extra = "")
# Capturas por cuadro (rec) de un slide en cadera para comparar con Call of Duty 2026-11-27 00-10-29.mp4 (7,6-8,3 s).
$steps = @("idle 5")
if ($Extra) { foreach ($e in $Extra.Split(";")) { $steps += "exec=$($e.Trim().Replace(" ", "~")) 0.05" } }
$steps += @("turn_right 1 180", "idle 1", "seed=1+name=sl+sprint+crouch@0.9+rec 1.5", "sprint+rec 0.9", "idle 0.3")
$cmds = (($steps | ForEach-Object { "cg_autoTest $_" }) + @("cg_autoTest quit")) -join ","
$shotDir = "D:\Unreal Projects\keeper\Saved\Screenshots\WindowsEditor"
$before = @(Get-ChildItem $shotDir -Filter *.png -ErrorAction SilentlyContinue | ForEach-Object FullName)
$p = Start-Process -FilePath "D:\Program Files\Epic Games\UE_5.5\Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList ('"D:\Unreal Projects\keeper\keeper.uproject" /Game/proto -game -windowed -ResX=1920 -ResY=1080 -UseFixedTimeStep -FPS=60 -log=slideshots_' + $Tag + '.log -ExecCmds="' + $cmds + '"') -PassThru
$p.WaitForExit(600000) | Out-Null
$new = Get-ChildItem $shotDir -Filter *.png | Where-Object { $before -notcontains $_.FullName } | Sort-Object LastWriteTime
$out = "D:\Unreal Projects\keeper\Saved\slideshots_$Tag"; New-Item -ItemType Directory -Force $out | Out-Null
$i = 0; foreach ($f in $new) { Copy-Item $f.FullName (Join-Path $out ("f_{0:D2}.png" -f $i)); $i++ }
"$i capturas en $out"
