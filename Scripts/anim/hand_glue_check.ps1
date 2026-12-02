param([string]$Tag = "a", [string]$Extra = "", [string]$Weapon = "kastov")
# Mano izquierda pegada al arma: recorre caminar, correr, slide, salto, ADS, disparo de cadera y ADS, agacharse y tumbarse
# con [LHAND] por cuadro (muñeca izquierda en espacio de j_gun). hand_glue.awk marca los tramos donde la muñeca se corre
# más de 2 cm de su lugar en el arma fuera de recarga/inspect/cambio de arma.
$steps = @("idle 5")
if ($Extra) { foreach ($e in $Extra.Split(";")) { $steps += "exec=$($e.Trim().Replace(" ", "~")) 0.05" } }
if ($Weapon -eq "m4") { $steps += @("slot2 3", "idle 1.5") }
$L = "+lhand"
$steps += @("idle$L 1", "walk_forward$L 1", "walk_right$L 1", "sprint$L 1.2", "sprint+crouch@0.6$L 1.4", "jump$L 1.2", "ads$L 1", "ads+walk_left$L 1",
	"ads+fire$L 0.6", "idle$L 0.6", "fire$L 0.6", "walk_forward+fire$L 0.8", "crouch$L 1.2", "crouch$L 1.2", "prone$L 2", "prone+walk_forward$L 1.5", "prone$L 2", "idle$L 1")
$cmds = (($steps | ForEach-Object { "cg_autoTest $_" }) + @("cg_autoTest quit")) -join ","
$log = "handglue_$($Weapon)_$Tag.log"
$p = Start-Process -FilePath "D:\Program Files\Epic Games\UE_5.5\Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList ('"D:\Unreal Projects\keeper\keeper.uproject" /Game/proto -game -windowed -ResX=960 -ResY=540 -UseFixedTimeStep -FPS=60 -log=' + $log + ' -ExecCmds="' + $cmds + '"') -PassThru
$p.WaitForExit(600000) | Out-Null
& "C:\Program Files\Git\usr\bin\gawk.exe" -f "$PSScriptRoot\hand_glue.awk" "D:\Unreal Projects\keeper\Saved\Logs\$log"
