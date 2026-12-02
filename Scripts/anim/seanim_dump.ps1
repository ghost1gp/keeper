param([string]$File, [switch]$Keys)
# Lee un .seanim (misma lógica que ParseSeAnim de MW19EditorTools.cpp) y muestra por hueso las claves de posición
# (pulgadas) y rotación (cuaternión -> pitch/yaw/roll en grados), muestreadas por cuadro.
$b = [IO.File]::ReadAllBytes($File); $p = 6
function U8 { $script:p++; $b[$script:p - 1] }
function U16 { $v = [BitConverter]::ToUInt16($b, $script:p); $script:p += 2; $v }
function U32 { $v = [BitConverter]::ToUInt32($b, $script:p); $script:p += 4; $v }
function F32 { $v = [BitConverter]::ToSingle($b, $script:p); $script:p += 4; $v }
function Str { $s = $script:p; while ($b[$script:p] -ne 0) { $script:p++ }; $r = [Text.Encoding]::ASCII.GetString($b, $s, $script:p - $s); $script:p++; $r }
$null = U16; $null = U16; $null = U8; $null = U8; $flag = U8; $null = U8; $null = U16
$fps = F32; $frames = U32; $bones = U32; $mods = U8; $script:p += 3; $notes = U32
$names = @(); for ($i = 0; $i -lt $bones; $i++) { $names += Str }
for ($i = 0; $i -lt $mods; $i++) { if ($bones -le 255) { $null = U8 } else { $null = U16 }; $null = U8 }
function Frame { if ($frames -le 255) { U8 } elseif ($frames -le 65535) { U16 } else { U32 } }
$out = @{}
for ($bi = 0; $bi -lt $bones; $bi++) {
	$null = U8; $pos = @(); $rot = @()
	if ($flag -band 1) { $n = Frame; for ($k = 0; $k -lt $n; $k++) { $f = Frame; $pos += ,@($f, (F32), (F32), (F32)) } }
	if ($flag -band 2) { $n = Frame; for ($k = 0; $k -lt $n; $k++) { $f = Frame; $rot += ,@($f, (F32), (F32), (F32), (F32)) } }
	if ($flag -band 4) { $n = Frame; for ($k = 0; $k -lt $n; $k++) { $f = Frame; $null = F32; $null = F32; $null = F32 } }
	$out[$names[$bi]] = @{ pos = $pos; rot = $rot }
}
"$([IO.Path]::GetFileName($File)): $fps fps, $frames cuadros, huesos $($names -join ','), flags $flag"
foreach ($n in $names) {
	"  $n : $($out[$n].pos.Count) claves pos, $($out[$n].rot.Count) claves rot"
	if ($Keys) {
		foreach ($k in $out[$n].pos) { "    pos f{0,3} {1,8:F3} {2,8:F3} {3,8:F3}" -f $k[0], $k[1], $k[2], $k[3] }
		foreach ($k in $out[$n].rot) { "    q f{0,3} x {1,7:F4} y {2,7:F4} z {3,7:F4} w {4,7:F4}" -f $k[0], $k[1], $k[2], $k[3], $k[4]; $x = $k[1]; $y = $k[2]; $z = $k[3]; $w = $k[4]
			$roll = [math]::Atan2(2 * ($w * $x + $y * $z), 1 - 2 * ($x * $x + $y * $y)) * 57.29578
			$pitch = [math]::Asin([math]::Max(-1, [math]::Min(1, 2 * ($w * $y - $z * $x)))) * 57.29578
			$yaw = [math]::Atan2(2 * ($w * $z + $x * $y), 1 - 2 * ($y * $y + $z * $z)) * 57.29578
			"    rot f{0,3} roll {1,7:F2} pitch {2,7:F2} yaw {3,7:F2}" -f $k[0], $roll, $pitch, $yaw }
	}
}
