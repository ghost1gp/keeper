param([string]$Tag = "a", [string]$Extra = "", [string]$Weapon = "MP5", [switch]$Short, [string]$Cmd = "", [switch]$World)
# Graba el disparo de keeper con la MISMA secuencia que el video de referencia de la MP5 de MW19
# (Saved/ref/2026-12-11 03-21-09.mp4) para compararlos tiro por tiro con audio_ana.cs / ana2.cs:
#   cadera: 3 sueltos, ráfagas de 5, 9 y 13 (vacía el cargador de 30 -> recarga)
#   ADS:    ráfagas de 10 y 12, 4 sueltos, ráfaga de 3 y la última bala suelta (30)
# Solo el arma: casquillos, impactos y hitmarker en silencio (Extra suma comandos separados por ";").
# Sale en Saved/AudioRec/iwfire_<Weapon>_<Tag>.wav y el registro [IWSND] en Saved/Logs/iwfire_<Weapon>_<Tag>.log.
# Cmd suma argumentos de línea de comando (p. ej. -ini:Engine:[...]:Clave=Valor).
$mute = "cg_casingMaxSounds 0;snd_hitMarkerVolume 0;snd_hitMarkerHeadVolume 0;snd_hitMarkerKillVolume 0;snd_fleshLayerVolume 0;set MW19AudioComponent ImpactMaxDistanceCm 1;cg_impactFX 0;snd_iwDebug 1"
if ($World) { $mute = "snd_iwDebug 1" } # como se juega: con impactos y casquillos, mirando al frente
if ($Extra) { $mute = "$mute;$Extra" }
# Mira al cielo (look_up 1 s a 90 °/s): sin impactos de bala en la grabación (cg_impactFX 0 solo apaga los efectos visuales).
$steps = @("idle 5", "exec=cg_giveWeapon~$Weapon 3", $(if ($World) { "idle 1" } else { "look_up 1" }))
foreach ($e in $mute.Split(";")) { $steps += "exec=$($e.Trim().Replace(" ", "~")) 0.05" }
$steps += @("idle 1", "arec 0.5")
# Ráfaga de n tiros a 800 rpm (75 ms): se mantiene el gatillo (n-1)*0.075 + 0.03 s.
function Hold([int]$n) { return [string]::Format([Globalization.CultureInfo]::InvariantCulture, "{0:F3}", ($n - 1) * 0.075 + 0.03) }
$hip = if ($Short) { @(1, 1, 1) } else { @(1, 1, 1, 5, 9, 13) }
foreach ($n in $hip) { $steps += @("fire $(Hold $n)", "idle 1.6") }
if ($Short) { $steps += @("arecstop=iwfire_$($Weapon)_$Tag 0.5", "idle 0.5") } else {
$steps += @("idle 3.5", "ads 1.0")
foreach ($n in 10, 12, 1, 1, 1, 1, 3) { $steps += @("ads+fire $(Hold $n)", "ads 1.3") }
$steps += @("ads 0.4", "ads+fire $(Hold 1)", "ads 2.5", "arecstop=iwfire_$($Weapon)_$Tag 0.5", "idle 0.5")
}
$cmds = (($steps | ForEach-Object { "cg_autoTest $_" }) + @("cg_autoTest quit")) -join ","
$p = Start-Process -FilePath "D:\Program Files\Epic Games\UE_5.5\Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList ('"D:\Unreal Projects\keeper\keeper.uproject" /Game/proto -game -windowed -ResX=960 -ResY=540 -ini:Engine:[Audio]:UnfocusedVolumeMultiplier=1.0 -log=iwfire_' + $Weapon + '_' + $Tag + '.log ' + $Cmd + ' -ExecCmds="' + $cmds + '"') -PassThru
$p.WaitForExit(600000) | Out-Null
"D:\Unreal Projects\keeper\Saved\AudioRec\iwfire_$($Weapon)_$Tag.wav"
