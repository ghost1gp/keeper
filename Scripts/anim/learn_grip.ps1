param([string]$Asset = "/Game/_main/DA_Weapon_Kastov762", [int]$Slot = 1, [switch]$DryRun)
# Mide el agarre de la mano izquierda de un arma (donde la pone la animación de IW: muñeca j_wrist_le en el espacio de
# j_gun) y lo escribe en su Data Asset (bHasLeftHandGrip / LeftHandGripLocation / LeftHandGripRotation). Es el paso para
# cada arma nueva: con eso la mano se pega desde el primer cuadro (MW19ArmsMeshComponent) y no flota.
#   learn_grip.ps1 -Asset /Game/_main/DA_Weapon_M4 -Slot 2
# El arma tiene que estar en ese slot del personaje de prueba (/Game/proto). -DryRun = solo medir.
$steps = @("exec=cg_leftGripFromAsset~0 0.05", "idle 5")
if ($Slot -ne 1) { $steps += @("slot$Slot 3") }
$steps += @("idle 3")
$cmds = (($steps | ForEach-Object { "cg_autoTest $_" }) + @("cg_autoTest quit")) -join ","
$log = "learngrip_slot$Slot.log"
$p = Start-Process -FilePath "D:\Program Files\Epic Games\UE_5.5\Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList ('"D:\Unreal Projects\keeper\keeper.uproject" /Game/proto -game -windowed -ResX=960 -ResY=540 -UseFixedTimeStep -FPS=60 -log=' + $log + ' -ExecCmds="' + $cmds + '"') -PassThru
$p.WaitForExit(600000) | Out-Null
$l = Select-String -Path "D:\Unreal Projects\keeper\Saved\Logs\$log" -Pattern '\[LGRIP\] (.*)' | Select-Object -Last 1
if (-not $l) { "No se aprendio el agarre: la mano tiene que quedarse quieta en el arma unos cuadros. Log: Saved\Logs\$log"; return }
$v = $l.Matches[0].Groups[1].Value.Trim().Split(" ")
"agarre medido: pos ($($v[0]), $($v[1]), $($v[2])) cm  rot (pitch $($v[3]), yaw $($v[4]), roll $($v[5]))"
if ($DryRun) { return }
$py = Join-Path $env:TEMP "learn_grip_write.py"
@"
import unreal
d = unreal.load_asset("$Asset")
d.set_editor_property("has_left_hand_grip", True)
d.set_editor_property("left_hand_grip_location", unreal.Vector($($v[0]), $($v[1]), $($v[2])))
d.set_editor_property("left_hand_grip_rotation", unreal.Rotator(roll=$($v[5]), pitch=$($v[3]), yaw=$($v[4])))
unreal.EditorAssetLibrary.save_loaded_asset(d)
unreal.log("[LGRIP-WRITE] %s %s %s" % ("$Asset", d.get_editor_property("left_hand_grip_location"), d.get_editor_property("left_hand_grip_rotation")))
"@ | Set-Content $py -Encoding UTF8
$file = "D:\Unreal Projects\keeper\Content" + ($Asset -replace '^/Game', '' -replace '/', '\') + ".uasset"
if (Test-Path $file) { Set-ItemProperty $file -Name IsReadOnly -Value $false }
& "D:\Program Files\Epic Games\UE_5.5\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "D:\Unreal Projects\keeper\keeper.uproject" -run=pythonscript -script="$($py.Replace('\','/'))" -unattended -nosplash | Out-Null
Select-String -Path "D:\Unreal Projects\keeper\Saved\Logs\keeper.log" -Pattern "LGRIP-WRITE|LogSavePackage: Error" | ForEach-Object { $_.Line.Substring([Math]::Max(0, $_.Line.IndexOf("["))) }
