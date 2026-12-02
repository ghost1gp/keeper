param([string]$Tag = "a", [string]$Extra = "")
# Capturas de las animaciones de postura (tirarse y arrastrarse) para comparar con jump-crouch-prone-to-implement.mp4.
$steps = @("idle 5")
if ($Extra) { foreach ($e in $Extra.Split(";")) { $steps += "exec=$($e.Trim().Replace(" ", "~")) 0.05" } }
$steps += @("shot 0.5", "prone 0.25", "shot 1.5", "shot 0.5", "walk_forward 0.45", "walk_forward+shot 0.6", "walk_forward+shot 0.6", "walk_forward+shot 0.6", "walk_forward+shot 0.6", "walk_right+shot 0.8", "shot 0.5", "idle 0.5")
$cmds = (($steps | ForEach-Object { "cg_autoTest $_" }) + @("cg_autoTest quit")) -join ","
$shotDir = "D:\Unreal Projects\keeper\Saved\Screenshots\WindowsEditor"
$before = @(Get-ChildItem $shotDir -Filter *.png -ErrorAction SilentlyContinue | ForEach-Object FullName)
$p = Start-Process -FilePath "D:\Program Files\Epic Games\UE_5.5\Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList ('"D:\Unreal Projects\keeper\keeper.uproject" /Game/proto -game -windowed -ResX=960 -ResY=540 -UseFixedTimeStep -FPS=60 -log=proneshots_' + $Tag + '.log -ExecCmds="' + $cmds + '"') -PassThru
$p.WaitForExit(600000) | Out-Null
$new = Get-ChildItem $shotDir -Filter *.png | Where-Object { $before -notcontains $_.FullName } | Sort-Object LastWriteTime
$out = "D:\Unreal Projects\keeper\Saved\proneshots_$Tag"; New-Item -ItemType Directory -Force $out | Out-Null
$i = 0; foreach ($f in $new) { Copy-Item $f.FullName (Join-Path $out ("f_{0:D2}_{1}.png" -f $i, $Tag)); $i++ }
"$i capturas en $out"
