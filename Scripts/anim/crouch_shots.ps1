param([string]$Tag = "a", [string]$Extra = "")
# Capturas a 1920x1080 parado y agachado (cadera) para comparar la pose con jump-crouch-prone-to-implement.mp4 (40,6 / 41,45 s).
$steps = @("idle 5")
if ($Extra) { foreach ($e in $Extra.Split(";")) { $steps += "exec=$($e.Trim().Replace(" ", "~")) 0.05" } }
$steps += @("idle 1", "shot 0.5", "crouch 1.2", "shot 0.5", "idle 0.3")
$cmds = (($steps | ForEach-Object { "cg_autoTest $_" }) + @("cg_autoTest quit")) -join ","
$shotDir = "D:\Unreal Projects\keeper\Saved\Screenshots\WindowsEditor"
$before = @(Get-ChildItem $shotDir -Filter *.png -ErrorAction SilentlyContinue | ForEach-Object FullName)
$p = Start-Process -FilePath "D:\Program Files\Epic Games\UE_5.5\Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList ('"D:\Unreal Projects\keeper\keeper.uproject" /Game/proto -game -windowed -ResX=1920 -ResY=1080 -UseFixedTimeStep -FPS=60 -log=crouchshots_' + $Tag + '.log -ExecCmds="' + $cmds + '"') -PassThru
$p.WaitForExit(600000) | Out-Null
$new = Get-ChildItem $shotDir -Filter *.png | Where-Object { $before -notcontains $_.FullName } | Sort-Object LastWriteTime
$out = "D:\Unreal Projects\keeper\Saved\crouchshots_$Tag"; New-Item -ItemType Directory -Force $out | Out-Null
$i = 0; foreach ($f in $new) { Copy-Item $f.FullName (Join-Path $out ("f_{0:D2}.png" -f $i)); $i++ }
"$i capturas en $out"
