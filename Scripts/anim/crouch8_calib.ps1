param([string]$Weapon = "kastov", [string]$Tag = "a", [string]$Extra = "")
# Caminar agachado desde la cadera (video jump-crouch-prone-to-implement.mp4, 47-61 s): corrimiento medio del poste y la
# muñeca izquierda (px a 1080p) respecto de agachado quieto, por dirección, y la oscilación del poste (p10-p90).
$video = [ordered]@{ adelante = @(-22, -27, -5, -42, 14, 10); atras = @(-13, -19, -30, 16, 14, 11); derecha = @(-16, -5, -27, -31, 27, 16); izquierda = @(-3, -20, -1, 17, 17, 10) }
$dirs = [ordered]@{ adelante = "walk_forward"; atras = "walk_back"; derecha = "walk_right"; izquierda = "walk_left" }
$steps = @("idle 5", "exec=cg_testCamLog~1 0.05", "exec=cg_vmBreath~0 0.05")
if ($Extra) { foreach ($e in $Extra.Split(";")) { $steps += "exec=$($e.Trim().Replace(" ", "~")) 0.05" } }
if ($Weapon -eq "m4") { $steps += @("slot2 3", "idle 1.5") }
$steps += @("crouch 1.0", "seed=1+name=quieto 1.0")
foreach ($d in $dirs.Keys) { $steps += "seed=1+name=$d+$($dirs[$d]) 2.2"; $steps += "seed=1+name=pausa_$d 0.8" }
$cmds = (($steps | ForEach-Object { "cg_autoTest $_" }) + @("cg_autoTest quit")) -join ","
$log = "crouch8_$($Weapon)_$Tag.log"
$p = Start-Process -FilePath "D:\Program Files\Epic Games\UE_5.5\Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList ('"D:\Unreal Projects\keeper\keeper.uproject" /Game/proto -game -windowed -ResX=960 -ResY=540 -UseFixedTimeStep -FPS=60 -log=' + $log + ' -ExecCmds="' + $cmds + '"') -PassThru
$p.WaitForExit(600000) | Out-Null
$names = @("quieto"); foreach ($d in $dirs.Keys) { $names += $d; $names += "pausa_$d" }
$data = @{}; $step = -1; $pt = 99; $ci = [Globalization.CultureInfo]::InvariantCulture
foreach ($l in (Select-String -Path "D:\Unreal Projects\keeper\Saved\Logs\$log" -Pattern '\[POSELOG\] (\S+) post (\S+) (\S+) rear \S+ \S+ wrist (\S+) (\S+)')) {
	$g = $l.Matches[0].Groups; $t = [double]::Parse($g[1].Value, $ci); if ($t -lt $pt) { $step++ }; $pt = $t
	if ($t -lt 0.6 -or $step -ge $names.Count) { continue }
	$n = $names[$step]; if (-not $data.ContainsKey($n)) { $data[$n] = New-Object Collections.ArrayList }
	[void]$data[$n].Add(@([double]::Parse($g[2].Value, $ci), [double]::Parse($g[3].Value, $ci), [double]::Parse($g[4].Value, $ci), [double]::Parse($g[5].Value, $ci)))
}
function Mean($n, $i) { ($data[$n] | ForEach-Object { $_[$i] } | Measure-Object -Average).Average }
function Osc($n, $i) { $a = @($data[$n] | ForEach-Object { $_[$i] } | Sort-Object); $a[[int](0.9 * ($a.Count - 1))] - $a[[int](0.1 * ($a.Count - 1))] }
$q = @((Mean "quieto" 0), (Mean "quieto" 1), (Mean "quieto" 2), (Mean "quieto" 3)); $err = 0
"$Weapon ($Tag) $Extra"
"{0,-10} {1,15} {2,15} {3,15} {4,15} {5,13} {6,13}" -f "direccion", "poste keeper", "poste video", "muneca keeper", "reloj video", "osc keeper", "osc video"
foreach ($d in $dirs.Keys) {
	$v = $video[$d]; $k = @(((Mean $d 0) - $q[0]), ((Mean $d 1) - $q[1]), ((Mean $d 2) - $q[2]), ((Mean $d 3) - $q[3]))
	$err += [math]::Pow($k[0] - $v[0], 2) + [math]::Pow($k[1] - $v[1], 2)
	"{0,-10} {1,7:F1}/{2,6:F1} {3,7:F1}/{4,6:F1} {5,7:F1}/{6,6:F1} {7,7:F1}/{8,6:F1} {9,6:F1}/{10,5:F1} {11,6:F1}/{12,5:F1}" -f $d, $k[0], $k[1], $v[0], $v[1], $k[2], $k[3], $v[2], $v[3], (Osc $d 0), (Osc $d 1), $v[4], $v[5]
}
"error medio del poste: {0:F1} px" -f [math]::Sqrt($err / 4)
