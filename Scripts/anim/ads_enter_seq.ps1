param([string]$Tag = "a", [string]$Extra = "", [string]$Weapon = "kastov", [double]$Step = 0.0333, [int]$N = 12)
# Secuencia de la ENTRADA al ADS (una captura cada $Step s a 60 fps de paso fijo) para compararla con el video de MW19.
$steps = @("idle 5")
if ($Extra) { foreach ($e in $Extra.Split(";")) { $steps += "exec=$($e.Trim().Replace(" ", "~")) 0.05" } }
if ($Weapon -eq "m4") { $steps += @("slot2 3", "idle 1.5") }
$steps += @("shot 0.3")
for ($i = 0; $i -lt $N; $i++) { $steps += "ads+shot $Step" }
$steps += @("ads+shot 0.5", "idle 0.3")
$cmds = (($steps | ForEach-Object { "cg_autoTest $_" }) + @("cg_autoTest quit")) -join ","
$shotDir = "D:\Unreal Projects\keeper\Saved\Screenshots\WindowsEditor"
$before = @(Get-ChildItem $shotDir -Filter *.png -ErrorAction SilentlyContinue | ForEach-Object FullName)
$p = Start-Process -FilePath "D:\Program Files\Epic Games\UE_5.5\Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList ('"D:\Unreal Projects\keeper\keeper.uproject" /Game/proto -game -windowed -ResX=960 -ResY=540 -UseFixedTimeStep -FPS=60 -log=adsenter_' + $Tag + '.log -ExecCmds="' + $cmds + '"') -PassThru
$p.WaitForExit(600000) | Out-Null
$new = Get-ChildItem $shotDir -Filter *.png | Where-Object { $before -notcontains $_.FullName } | Sort-Object LastWriteTime
$out = "D:\Unreal Projects\keeper\Saved\adsenter_$Tag"; New-Item -ItemType Directory -Force $out | Out-Null
Add-Type -AssemblyName System.Drawing
$i = 0; foreach ($f in $new) { $b = [Drawing.Image]::FromFile($f.FullName); $b.Save((Join-Path $out ("f_{0:D5}_{1:F3}.jpg" -f $i, (($i - 1) * $Step))), [Drawing.Imaging.ImageFormat]::Jpeg); $b.Dispose(); $i++ }
"$i capturas en $out"
