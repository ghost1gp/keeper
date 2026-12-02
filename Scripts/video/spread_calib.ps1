param([string]$Weapon = "kastov", [string]$Tag = "a", [string]$Extra = "", [switch]$Skip)
# Cruz de cadera en movimiento (video kastov-hip-spread-in-movmnt.mp4): quieto, caminando, frenando, girando rápido.
# Video (px a 1080p, del centro al borde interno de la raya): quieto 46, caminando ~100, girando quieto 47-48;
# sube al 90 % en ~0,2 s al arrancar y baja en ~0,25 s al frenar. Sprint: la cruz desaparece.
$steps = @("idle 5", "exec=cg_testSightLog~1 0.05")
if ($Extra) { foreach ($e in $Extra.Split(";")) { $steps += "exec=$($e.Trim().Replace(" ", "~")) 0.05" } }
if ($Weapon -eq "m4") { $steps += @("slot2 3", "idle 1.5") }
$steps += @("seed=1+name=quieto 2.5", "seed=1+name=camina+walk_forward 3.0", "seed=1+name=frena 2.5", "seed=1+name=gira+turn_right 2.0 120", "seed=1+name=gira2+turn_left 2.0 120", "seed=1+name=quieto2 1.5")
$cmds = (($steps | ForEach-Object { "cg_autoTest $_" }) + @("cg_autoTest quit")) -join ","
$log = "spreadcal_$($Weapon)_$Tag.log"
if (-not $Skip) {
	$p = Start-Process -FilePath "D:\Program Files\Epic Games\UE_5.5\Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList ('"D:\Unreal Projects\keeper\keeper.uproject" /Game/proto -game -windowed -ResX=960 -ResY=540 -UseFixedTimeStep -FPS=60 -log=' + $log + ' -ExecCmds="' + $cmds + '"') -PassThru
	$p.WaitForExit(600000) | Out-Null
}
$src = "D:\Unreal Projects\keeper\Saved\Logs\$log"
"$Weapon ($Tag) keeper; video: quieto 46, camina ~100 (90 % en ~0,2 s), frena -> 46 en ~0,25 s, gira 47-48"
foreach ($l in (Select-String -Path $src -Pattern '\[METRIC\] (\w+)\.(spread_px\w*)=(-?[0-9.]+)')) { $g = $l.Matches[0].Groups; "  {0,-8} {1,-14} {2}" -f $g[1].Value, $g[2].Value, $g[3].Value }
# Curva cuadro a cuadro (t del paso, gap px, spread °, velocidad): líneas [SPREADLOG] del log.
"log: $src  (buscar [SPREADLOG])"
