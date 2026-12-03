param([string]$Weapon = "m4", [string]$Tag = "a", [string]$Extra = "")
# Dispara 1,5 s en cadera y en ADS y reporta la suavidad (lhand_smooth.awk) de la muneca izq y del arma.
$pre = @("idle 5"); if ($Extra) { foreach ($e in $Extra.Split(";")) { $pre += "exec=$($e.Trim().Replace(' ','~')) 0.05" } }
if ($Weapon -eq "m4") { $pre += @("slot2 3", "idle 1.5") }
$steps = $pre + @("seed=1+name=hipb+lhand+fire 1.5", "idle 1.5", "ads 1.0", "seed=1+name=adsb+lhand+ads+fire 1.5")
$cmds = (($steps | % { "cg_autoTest $_" }) + @("cg_autoTest quit")) -join ","
$log = "lhs_$($Weapon)_$Tag.log"
$p = Start-Process "D:\Program Files\Epic Games\UE_5.5\Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList ('"D:\Unreal Projects\keeper\keeper.uproject" /Game/proto -game -windowed -ResX=960 -ResY=540 -UseFixedTimeStep -FPS=60 -log=' + $log + ' -ExecCmds="' + $cmds + '"') -PassThru
$p.WaitForExit(400000) | Out-Null
foreach ($s in "hipb", "adsb") { "$Weapon $Tag $s : " + (& "C:\Program Files\Git\usr\bin\gawk.exe" -v "STEP=name=$s" -f "$PSScriptRoot\lhand_smooth.awk" "D:\Unreal Projects\keeper\Saved\Logs\$log") }
