param([string]$Weapon = "kastov", [string]$Tag = "a", [string]$Extra = "")
# Pose del arma agachado contra jump-crouch-prone-to-implement.mp4 (40-47 s): corrimiento en pantalla (px a 1080p) de
# poste delantero, alza y muñeca izquierda (el reloj) entre parado y agachado. Video, promedio de dos agachadas:
# poste (-18, +21), alza (-25, +42), muñeca (-46, +105). -Extra "cg_crouchGunZ -2;cg_crouchGunPitch 3" prueba valores.
$steps = @("idle 5", "exec=cg_testCamLog~1 0.05")
if ($Extra) { foreach ($e in $Extra.Split(";")) { $steps += "exec=$($e.Trim().Replace(" ", "~")) 0.05" } }
if ($Weapon -eq "m4") { $steps += @("slot2 3", "idle 1.5") }
$steps += @("seed=1+name=parado 1.2", "seed=1+name=agachado+crouch 1.2", "seed=1+name=parado2+crouch 1.2", "idle 0.3")
$cmds = (($steps | ForEach-Object { "cg_autoTest $_" }) + @("cg_autoTest quit")) -join ","
$log = "crouchpose_$($Weapon)_$Tag.log"
$p = Start-Process -FilePath "D:\Program Files\Epic Games\UE_5.5\Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList ('"D:\Unreal Projects\keeper\keeper.uproject" /Game/proto -game -windowed -ResX=960 -ResY=540 -UseFixedTimeStep -FPS=60 -log=' + $log + ' -ExecCmds="' + $cmds + '"') -PassThru
$p.WaitForExit(600000) | Out-Null
# Promedio de los últimos 0,5 s de cada paso (pasos separados por el reloj que vuelve a 0).
$rows = @(); $step = 0; $pt = 0
foreach ($l in (Select-String -Path "D:\Unreal Projects\keeper\Saved\Logs\$log" -Pattern '\[POSELOG\] (\S+) post (\S+) (\S+) rear (\S+) (\S+) wrist (\S+) (\S+)')) {
	$g = $l.Matches[0].Groups; $t = [double]::Parse($g[1].Value, [Globalization.CultureInfo]::InvariantCulture)
	if ($t -lt $pt) { $step++ }; $pt = $t
	if ($t -ge 0.7) { $v = @(); for ($i = 2; $i -le 7; $i++) { $v += [double]::Parse($g[$i].Value, [Globalization.CultureInfo]::InvariantCulture) }; $rows += ,@($step, $v) }
}
function Avg($s) { $sel = $rows | Where-Object { $_[0] -eq $s }; $a = @(0, 0, 0, 0, 0, 0); foreach ($r in $sel) { for ($i = 0; $i -lt 6; $i++) { $a[$i] += $r[1][$i] / $sel.Count } }; $a }
$p0 = Avg 0; $p1 = Avg 1
$vid = @(-18, 21, -25, 42, -46, 105); $names = "poste", "alza", "muneca"; $err = 0
"$Weapon ($Tag) $Extra"
for ($k = 0; $k -lt 3; $k++) {
	$dx = $p1[2 * $k] - $p0[2 * $k]; $dy = $p1[2 * $k + 1] - $p0[2 * $k + 1]
	$err += [math]::Pow($dx - $vid[2 * $k], 2) + [math]::Pow($dy - $vid[2 * $k + 1], 2)
	"  {0,-7} parado ({1,6:F1},{2,6:F1})  agachado-parado keeper ({3,6:F1},{4,6:F1})  video ({5},{6})" -f $names[$k], $p0[2 * $k], $p0[2 * $k + 1], $dx, $dy, $vid[2 * $k], $vid[2 * $k + 1]
}
"  error medio {0:F1} px" -f [math]::Sqrt($err / 3)
