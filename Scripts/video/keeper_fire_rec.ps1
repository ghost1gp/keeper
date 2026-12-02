param([string]$Weapon = "kastov", [string]$Tag = "a", [string]$Extra = "", [double]$Burst = 1.0)
# Graba el sonido de keeper disparando para compararlo con un video de MW19 usando audio_ana.cs
# (Scripts/video/audio_compare.ps1). Sin paso de tiempo fijo: el audio se graba en tiempo real (con -UseFixedTimeStep
# sale comprimido). Queda en Saved/AudioRec/fire_<arma>_<Tag>.wav.
# Orden: 5 tiros sueltos en semiautomático (uno cada 2,5 s, desde 0,5 s), ráfaga automática de $Burst s (a los 13 s),
# tiro suelto en ADS (a los ~17,5 s) y ráfaga en ADS (a los ~20 s).
$steps = @("idle 5")
if ($Extra) { foreach ($e in $Extra.Split(";")) { $steps += "exec=$($e.Trim().Replace(" ", "~")) 0.05" } }
if ($Weapon -eq "m4") { $steps += @("slot2 3", "idle 1.5") }
$steps += @("firemode 0.5", "arec 0.5")
for ($i = 0; $i -lt 5; $i++) { $steps += @("fire 0.1", "idle 2.4") }
$steps += @("firemode 0.5", "fire $Burst", "idle 3", "ads 1.0", "firemode 0.1", "ads+fire 0.1", "ads 2.4", "firemode 0.1", "ads+fire $Burst", "ads 3", "arecstop=fire_$($Weapon)_$Tag 0.5", "idle 0.5")
$cmds = (($steps | ForEach-Object { "cg_autoTest $_" }) + @("cg_autoTest quit")) -join ","
$p = Start-Process -FilePath "D:\Program Files\Epic Games\UE_5.5\Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList ('"D:\Unreal Projects\keeper\keeper.uproject" /Game/proto -game -windowed -ResX=960 -ResY=540 -ini:Engine:[Audio]:UnfocusedVolumeMultiplier=1.0 -log=firerec_' + $Weapon + '_' + $Tag + '.log -ExecCmds="' + $cmds + '"') -PassThru
$p.WaitForExit(600000) | Out-Null
"D:\Unreal Projects\keeper\Saved\AudioRec\fire_$($Weapon)_$Tag.wav"
