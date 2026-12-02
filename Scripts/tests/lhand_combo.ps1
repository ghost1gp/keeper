param([string]$Weapon = "kastov", [string]$Tag = "a", [int]$Laps = 1)
# Secuencias de prueba de la mano izquierda: base, inspect y combos "tryhard". Cada paso lleva +lhand.
$pre = @("cg_autoTest idle 5")
if ($Weapon -eq "m4") { $pre += @("cg_autoTest slot2 3", "cg_autoTest idle 2") }
$seq = @(
  # Base
  "idle+lhand 0.4", "fire+lhand 0.5", "idle+lhand 0.5", "ads+lhand 0.8", "ads+fire+lhand 0.5", "idle+lhand 0.6",
  # Inspect completo y cortado por sprint / ADS / slide
  "inspect+lhand 7", "idle+lhand 0.4",
  "inspect+lhand 0.9", "turn_right+lhand 2", "sprint+lhand 1.0", "idle+lhand 0.8",
  "inspect+lhand 0.9", "ads+lhand 0.8", "idle+lhand 0.6",
  "inspect+lhand 0.9", "sprint+lhand+crouch@0.8 1.4", "idle+lhand 1.0",
  "turn_right+lhand 2",
  # Combo 1: sprint -> slide -> cancel con salto -> en el aire ADS + disparo -> cae -> sprint
  "sprint+lhand+crouch@0.9+jump@1.35 1.6", "walk_forward+ads+fire+lhand 0.7", "sprint+lhand 1.2", "idle+lhand 0.8",
  "turn_right+lhand 2",
  # Combo 2: slide -> dispara deslizando -> cancel a sprint -> slide de nuevo -> cancel con salto -> termina corriendo
  "sprint+lhand+crouch@0.9 1.1", "walk_forward+fire+lhand+sprintpress@0.3 0.5", "walk_forward+lhand+crouch@0.25+jump@0.65 1.0", "sprint+lhand 1.2", "idle+lhand 0.8",
  "turn_right+lhand 2",
  # Combo 3: slide -> ADS deslizando -> salto -> recarga en el aire -> sprint (corta la recarga)
  "sprint+lhand+crouch@0.9 1.1", "walk_forward+ads+lhand+jump@0.35 0.7", "walk_forward+reload+lhand 0.6", "sprint+lhand 1.2", "idle+lhand 1.5"
)
$all = @(); for ($i = 0; $i -lt $Laps; $i++) { $all += $seq }
# Laps > 1: la secuencia se repite en la misma sesión (en la 2ª vuelta el mapa ya está cargado: separa los tirones de streaming de los de animación).
$cmds = ($pre + ($all | ForEach-Object { "cg_autoTest $_" }) + @("cg_autoTest quit")) -join ","
$log = "combo_" + $Weapon + "_" + $Tag + ".log"
$p = Start-Process -FilePath "D:\Program Files\Epic Games\UE_5.5\Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList ('"D:\Unreal Projects\keeper\keeper.uproject" /Game/proto -game -windowed -ResX=960 -ResY=540 -log=' + $log + ' -ExecCmds="' + $cmds + '"') -PassThru
$p.WaitForExit(500000) | Out-Null
"done $log"
