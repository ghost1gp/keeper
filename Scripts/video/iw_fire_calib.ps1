param([string]$Tag = "cal", [string]$Extra = "", [string]$Roles = "fire,mech,lfe,atmo,first", [switch]$ADS)
# Calibración del sistema de alias de IW: en UNA sesión graba 3 tiros sueltos por cada papel solo (snd_iwSolo), sin el
# compresor del bus (snd_iwComp 0) y a volumen 0,5, más 3 tiros con todo. Sirve para verificar que cada capa sale del juego
# igual que su wav (nivel y forma) y para separar el efecto del bus. Saved/AudioRec/iwcal_<Tag>.wav.
# Los tiros quedan cada 1,6 s en el orden de $Roles y después "all".
$mute = "cg_casingMaxSounds 0;snd_hitMarkerVolume 0;snd_hitMarkerHeadVolume 0;snd_hitMarkerKillVolume 0;snd_fleshLayerVolume 0;cg_impactFX 0;snd_iwDebug 1;snd_iwComp 0;snd_iwVolume 0.5"
if ($Extra) { $mute = "$mute;$Extra" }
# Mira al cielo (look_up 1 s a 90 °/s): sin impactos de bala (cg_impactFX 0 solo apaga los efectos visuales).
$steps = @("idle 5", "exec=cg_giveWeapon~MP5 3", "look_up 1")
foreach ($e in $mute.Split(";")) { $steps += "exec=$($e.Trim().Replace(" ", "~")) 0.05" }
$f = if ($ADS) { "ads+fire" } else { "fire" }
$w = if ($ADS) { "ads" } else { "idle" }
$steps += @("$w 1", "arec 0.5", "$f 0.03", "$w 1.6")   # tiro de descarte (el primero de la grabación)
foreach ($r in ($Roles.Split(",") + @("all"))) {
  $solo = if ($r -eq "all") { "snd_iwSolo~all" } else { "snd_iwSolo~$r" }
  $steps += "exec=$solo 0.05"
  for ($i = 0; $i -lt 3; $i++) { $steps += @("$f 0.03", "$w 1.6") }
}
$steps += @("arecstop=iwcal_$Tag 0.5", "idle 0.5")
$cmds = (($steps | ForEach-Object { "cg_autoTest $_" }) + @("cg_autoTest quit")) -join ","
$p = Start-Process -FilePath "D:\Program Files\Epic Games\UE_5.5\Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList ('"D:\Unreal Projects\keeper\keeper.uproject" /Game/proto -game -windowed -ResX=960 -ResY=540 -ini:Engine:[Audio]:UnfocusedVolumeMultiplier=1.0 -log=iwcal_' + $Tag + '.log -ExecCmds="' + $cmds + '"') -PassThru
$p.WaitForExit(600000) | Out-Null
"D:\Unreal Projects\keeper\Saved\AudioRec\iwcal_$Tag.wav"
