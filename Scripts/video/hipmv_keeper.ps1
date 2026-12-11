param([string]$Weapon = "MP5", [string]$Tag = "a", [string]$Extra = "")
# Movimiento de cadera (sin ADS) con [POSELOG] por cuadro: arranca, camina en cada dirección y frena. Sirve para comparar
# con el video mp5-movement.mp4 (medido con hipmv_video.ps1): forma del arco por paso (x/y del poste), canteo (ángulo
# poste-alza) y asentamiento al frenar / cambiar de dirección. Salida: log Saved/Logs/hipmv_<arma>_<tag>.log.
$Root = (Resolve-Path "$PSScriptRoot\..\..").Path
$steps = @("idle 5", "exec=cg_giveWeapon~$Weapon 0.05", "idle 3", "exec=cg_testCamLog~1 0.05")
if ($Extra) { foreach ($e in $Extra.Split(";")) { $steps += "exec=$($e.Trim().Replace(" ", "~")) 0.05" } }
$steps += @("turn_left 2 90", "idle 1.5", "name=reposo+idle 1.5",
	"name=adelante+walk_forward 3", "name=frena_adelante+idle 1.5",
	"name=derecha+walk_right 3", "name=cambio_izq+walk_left 3", "name=frena_izq+idle 1.5",
	"name=atras+walk_back 3", "name=frena_atras+idle 1.5",
	"name=adel_der+walk_forward+walk_right 3", "name=frena_diag+idle 1.5")
$cmds = (($steps | ForEach-Object { "cg_autoTest $_" }) + @("cg_autoTest quit")) -join ","
$log = "hipmv_$($Weapon)_$Tag.log"
$p = Start-Process -FilePath "D:\Program Files\Epic Games\UE_5.5\Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList ('"' + $Root + '\keeper.uproject" /Game/proto -game -windowed -ResX=960 -ResY=540 -UseFixedTimeStep -FPS=60 -log=' + $log + ' -ExecCmds="' + $cmds + '"') -PassThru
$p.WaitForExit(900000) | Out-Null
& "C:\Program Files\Git\usr\bin\gawk.exe" -f "$PSScriptRoot\hipmv.awk" "$Root\Saved\Logs\$log"
