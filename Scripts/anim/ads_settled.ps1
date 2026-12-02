param([string]$Tag = "a", [string]$Extra = "", [string]$Weapon = "kastov", [switch]$Hip)
# Captura del ADS ya asentado (1,3 s apuntando) con cvars de prueba (Extra "cvar valor;cvar valor"). Salida: Saved\adsset_<Tag>.png
$steps = @("idle 5")
if ($Extra) { foreach ($e in $Extra.Split(";")) { $steps += "exec=$($e.Trim().Replace(" ", "~")) 0.05" } }
if ($Weapon -eq "m4") { $steps += @("slot2 3", "idle 1.5") }
if ($Hip) { $steps += @("idle 1.3", "shot 0.3", "idle 0.2") } else { $steps += @("ads 1.3", "ads+shot 0.3", "idle 0.2") }
$cmds = (($steps | ForEach-Object { "cg_autoTest $_" }) + @("cg_autoTest quit")) -join ","
$shotDir = "D:\Unreal Projects\keeper\Saved\Screenshots\WindowsEditor"
$before = @(Get-ChildItem $shotDir -Filter *.png -ErrorAction SilentlyContinue | ForEach-Object FullName)
$p = Start-Process -FilePath "D:\Program Files\Epic Games\UE_5.5\Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList ('"D:\Unreal Projects\keeper\keeper.uproject" /Game/proto -game -windowed -ResX=960 -ResY=540 -UseFixedTimeStep -FPS=60 -log=adsset_' + $Tag + '.log -ExecCmds="' + $cmds + '"') -PassThru
$p.WaitForExit(300000) | Out-Null
$new = Get-ChildItem $shotDir -Filter *.png | Where-Object { $before -notcontains $_.FullName } | Sort-Object LastWriteTime | Select-Object -Last 1
Copy-Item $new.FullName "D:\Unreal Projects\keeper\Saved\adsset_$Tag.png" -Force
"adsset_$Tag.png"
