param([string]$Weapon = "m4", [string]$Side = "999", [string]$Fwd = "999", [string]$Up = "999", [string]$Tag = "a", [string]$Extra = "")
# Calibración del sway caminando en ADS: corre las 8 direcciones de un arma en keeper con valores de prueba
# (cg_adsStrideSide / Forward / Up) y compara contra lo medido en el video M4-Kastov-ADS-Sway-8dir.mp4 (px a 1080p,
# relativo al reposo; x + = derecha, y + = abajo). 999 = el valor del Data Asset.
$video = @{
	m4 = @{ adelante = @(-0.5, -3.6, 14.5, 6.7); atras = @(-1.7, -1.9, 11.5, 6.3); derecha = @(-11.5, -2.1, 10.6, 5.4); izquierda = @(7.1, -2.7, 10.9, 5.1);
	        atras_der = @(-6.9, -1.3, 10.1, 5.6); adel_izq = @(5.3, -3.0, 13.1, 6.1); atras_izq = @(3.0, -1.5, 8.8, 6.3); adel_der = @(-8.5, -3.3, 13.3, 6.2) }
	kastov = @{ adelante = @(-1.3, -1.3, 5.6, 2.5); atras = @(-1.4, -1.6, 5.2, 2.1); derecha = @(-3.1, -1.0, 4.5, 1.5); izquierda = @(2.8, -1.5, 5.7, 1.9);
	        adel_der = @(-2.8, -1.2, 5.6, 2.0); atras_izq = @(0.1, -1.5, 5.1, 2.0); atras_der = @(-3.3, -1.5, 5.4, 3.0); adel_izq = @(1.4, -1.6, 6.7, 2.2) }
}
$dirs = [ordered]@{ adelante = "walk_forward"; atras = "walk_back"; derecha = "walk_right"; izquierda = "walk_left"; adel_der = "walk_forward+walk_right";
	atras_izq = "walk_back+walk_left"; atras_der = "walk_back+walk_right"; adel_izq = "walk_forward+walk_left" }
$steps = @("idle 5", "exec=cg_adsStrideSide~$Side 0.05", "exec=cg_adsStrideForward~$Fwd 0.05", "exec=cg_adsStrideUp~$Up 0.05")
if ($Extra) { foreach ($e in $Extra.Split(";")) { $steps += "exec=$($e.Replace(" ", "~")) 0.05" } }
if ($Weapon -eq "m4") { $steps += @("slot2 3", "idle 1.5") }
$steps += @("ads 1.0", "seed=1+name=reposo+ads 1.6")
foreach ($d in $dirs.Keys) { $steps += "seed=1+name=$d+ads+$($dirs[$d]) 3.0"; $steps += "ads 1.0" }
$cmds = (($steps | ForEach-Object { "cg_autoTest $_" }) + @("cg_autoTest quit")) -join ","
$log = "swaycal_$($Weapon)_$Tag.log"
$p = Start-Process -FilePath "D:\Program Files\Epic Games\UE_5.5\Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList ('"D:\Unreal Projects\keeper\keeper.uproject" /Game/proto -game -windowed -ResX=960 -ResY=540 -UseFixedTimeStep -FPS=60 -log=' + $log + ' -ExecCmds="' + $cmds + '"') -PassThru
$p.WaitForExit(600000) | Out-Null
$m = @{}
foreach ($l in (Select-String -Path "D:\Unreal Projects\keeper\Saved\Logs\$log" -Pattern '\[METRIC\] (\w+)\.(sight_\w+)=(-?[0-9.]+)')) { $g = $l.Matches[0].Groups; $m["$($g[1].Value).$($g[2].Value)"] = [double]::Parse($g[3].Value, [Globalization.CultureInfo]::InvariantCulture) }
$rx = $m["reposo.sight_x"]; $ry = $m["reposo.sight_y"]
"$Weapon side=$Side fwd=$Fwd up=$Up | reposo keeper ({0:F1}, {1:F1}) px" -f $rx, $ry
"{0,-10} {1,15} {2,15} {3,13} {4,13}" -f "direccion", "keeper dx/dy", "video dx/dy", "osc keeper", "osc video"
$err = 0.0; $ex = @(); $ey = @()
foreach ($d in $dirs.Keys) {
	$v = $video[$Weapon][$d]; $kx = $m["$d.sight_x"] - $rx; $ky = $m["$d.sight_y"] - $ry
	$err += [math]::Pow($kx - $v[0], 2) + [math]::Pow($ky - $v[1], 2); $ex += $kx - $v[0]; $ey += $ky - $v[1]
	"{0,-10} {1,7:F1}/{2,6:F1} {3,7:F1}/{4,6:F1} {5,6:F1}/{6,5:F1} {7,6:F1}/{8,5:F1}" -f $d, $kx, $ky, $v[0], $v[1], $m["$d.sight_osc_x"], $m["$d.sight_osc_y"], $v[2], $v[3]
}
"error medio por direccion: {0:F2} px" -f [math]::Sqrt($err / 8)
# El reposo del video se tomó en un momento cualquiera del sway quieto (en MW la mira se mueve ~2-3 px aun quieto), así
# que un corrimiento común a las 8 direcciones no dice nada del stride: este es el error de la forma, sin ese corrimiento.
$bx = ($ex | Measure-Object -Average).Average; $by = ($ey | Measure-Object -Average).Average; $e2 = 0.0
for ($i = 0; $i -lt 8; $i++) { $e2 += [math]::Pow($ex[$i] - $bx, 2) + [math]::Pow($ey[$i] - $by, 2) }
"sin el corrimiento comun ({0:F1}, {1:F1}): {2:F2} px  (medir con -Extra `"cg_idleSwaySpeed 0`")" -f $bx, $by, [math]::Sqrt($e2 / 8)
