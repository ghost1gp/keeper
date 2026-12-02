param([string]$Weapon = "kastov", [string]$Tag = "a", [string]$Extra = "", [double]$Dur = 24, [switch]$Skip)
# Sway quieto en ADS (video kastov-m4-sway-ads.mp4): keeper apunta $Dur segundos sin tocar nada y escribe [SIGHTLOG]
# por cuadro; sway_fit.awk ajusta período y amplitud de la vista y de la mira igual que en el video.
# -Extra "cvar valor;cvar valor" prueba valores sin recompilar. -Skip reusa el log de una corrida anterior con el mismo -Tag.
$steps = @("idle 5", "exec=cg_testSightLog~1 0.05")
if ($Extra) { foreach ($e in $Extra.Split(";")) { $steps += "exec=$($e.Trim().Replace(" ", "~")) 0.05" } }
if ($Weapon -eq "m4") { $steps += @("slot2 3", "idle 1.5") }
$steps += @("seed=1+name=quieto+ads $Dur")
$cmds = (($steps | ForEach-Object { "cg_autoTest $_" }) + @("cg_autoTest quit")) -join ","
$log = "idlecal_$($Weapon)_$Tag.log"
if (-not $Skip) {
	$p = Start-Process -FilePath "D:\Program Files\Epic Games\UE_5.5\Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList ('"D:\Unreal Projects\keeper\keeper.uproject" /Game/proto -game -windowed -ResX=960 -ResY=540 -UseFixedTimeStep -FPS=60 -log=' + $log + ' -ExecCmds="' + $cmds + '"') -PassThru
	$p.WaitForExit(600000) | Out-Null
}
$gawk = "C:\Program Files\Git\usr\bin\gawk.exe"
$src = "D:\Unreal Projects\keeper\Saved\Logs\$log"
"$Weapon ($Tag) keeper, quieto en ADS:"
& $gawk -f "$PSScriptRoot\sightlog.awk" $src | & $gawk -v T0=3 -v T1=999 -v SCALE=1 -f "$PSScriptRoot\sway_fit.awk"
