param([string]$SrcDir = "D:\Unreal Projects\keeper\Saved\ref\prone_anims", [string]$Out = "D:\Unreal Projects\keeper\Source\keeper\Private\MW19StanceAnimData.inl")
# Genera MW19StanceAnimData.inl: las pistas tag_ads (viewmodel) y tag_camera (cámara) de las animaciones genéricas de
# IW de tirarse y arrastrarse, muestreadas por cuadro (30 fps). En IW estas animaciones solo mueven esos dos tags.
# Conversión IW -> Unreal: pulgadas -> cm (x2,54); Y de IW es a la izquierda -> se invierte; cuaternión (-x, y, -z, w).
# Por cuadro: ads px py pz qx qy qz qw, cam px py pz qx qy qz qw (14 floats).
$clips = [ordered]@{ ProneDrop = "vm_iw9_default_prone_drop"; CrawlIn = "vm_iw8_default_prone_crawl_in"; CrawlF = "vm_iw8_default_prone_crawl_f"; CrawlL = "vm_iw8_default_prone_crawl_l"; CrawlR = "vm_iw8_default_prone_crawl_r"; Jump = "iw8_vm_default_jump"; Land = "iw8_vm_default_land" }
$ci = [Globalization.CultureInfo]::InvariantCulture
function Read-SeAnim([string]$File) {
	$script:b = [IO.File]::ReadAllBytes($File); $script:p = 6
	function U8 { $script:p++; $script:b[$script:p - 1] }
	function U16 { $v = [BitConverter]::ToUInt16($script:b, $script:p); $script:p += 2; $v }
	function U32 { $v = [BitConverter]::ToUInt32($script:b, $script:p); $script:p += 4; $v }
	function F32 { $v = [BitConverter]::ToSingle($script:b, $script:p); $script:p += 4; $v }
	function Str { $s = $script:p; while ($script:b[$script:p] -ne 0) { $script:p++ }; $r = [Text.Encoding]::ASCII.GetString($script:b, $s, $script:p - $s); $script:p++; $r }
	$null = U16; $null = U16; $null = U8; $null = U8; $flag = U8; $null = U8; $null = U16
	$fps = F32; $script:frames = U32; $bones = U32; $mods = U8; $script:p += 3; $null = U32
	$names = @(); for ($i = 0; $i -lt $bones; $i++) { $names += Str }
	for ($i = 0; $i -lt $mods; $i++) { if ($bones -le 255) { $null = U8 } else { $null = U16 }; $null = U8 }
	function Frame { if ($script:frames -le 255) { U8 } elseif ($script:frames -le 65535) { U16 } else { U32 } }
	$res = @{ fps = $fps; frames = $script:frames }
	for ($bi = 0; $bi -lt $bones; $bi++) {
		$null = U8; $pos = @(); $rot = @()
		if ($flag -band 1) { $n = Frame; for ($k = 0; $k -lt $n; $k++) { $f = Frame; $pos += ,@($f, (F32), (F32), (F32)) } }
		if ($flag -band 2) { $n = Frame; for ($k = 0; $k -lt $n; $k++) { $f = Frame; $rot += ,@($f, (F32), (F32), (F32), (F32)) } }
		if ($flag -band 4) { $n = Frame; for ($k = 0; $k -lt $n; $k++) { $null = Frame; $null = F32; $null = F32; $null = F32 } }
		$res[$names[$bi]] = @{ pos = $pos; rot = $rot }
	}
	$res
}
function Sample-Track($keys, [int]$f, [int]$dim, $def) {
	if (-not $keys -or $keys.Count -eq 0) { return $def }
	if ($f -le $keys[0][0]) { return $keys[0][1..$dim] }
	for ($i = 1; $i -lt $keys.Count; $i++) {
		if ($keys[$i][0] -ge $f) { $a = $keys[$i - 1]; $c = $keys[$i]; $t = ($f - $a[0]) / [double]([math]::Max(1, $c[0] - $a[0]))
			$v = @(); for ($d = 1; $d -le $dim; $d++) { $v += $a[$d] + ($c[$d] - $a[$d]) * $t }
			if ($dim -eq 4) { $dot = 0; for ($d = 1; $d -le 4; $d++) { $dot += $a[$d] * $c[$d] }; if ($dot -lt 0) { $v = @(); for ($d = 1; $d -le 4; $d++) { $v += $a[$d] - ($c[$d] + $a[$d]) * $t } }
				$len = [math]::Sqrt(($v | ForEach-Object { $_ * $_ } | Measure-Object -Sum).Sum); $v = $v | ForEach-Object { $_ / $len } }
			return $v } }
	return $keys[-1][1..$dim]
}
$sb = New-Object Text.StringBuilder
[void]$sb.AppendLine("// Generado por Scripts/anim/seanim_to_inl.ps1 desde las animaciones genericas de IW (tag_ads = viewmodel,")
[void]$sb.AppendLine("// tag_camera = camara). Unidades de Unreal (cm, eje Y a la derecha). Por cuadro, 30 fps: ads px py pz qx qy qz qw, cam px py pz qx qy qz qw.")
foreach ($k in $clips.Keys) {
	$a = Read-SeAnim (Join-Path $SrcDir "$($clips[$k]).seanim")
	$vals = New-Object Collections.Generic.List[string]
	for ($f = 0; $f -lt $a.frames; $f++) {
		foreach ($bone in "tag_ads", "tag_camera") {
			$t = $a[$bone]; $pp = Sample-Track $t.pos $f 3 @(0, 0, 0); $q = Sample-Track $t.rot $f 4 @(0, 0, 0, 1)
			$vals.Add(($pp[0] * 2.54).ToString("0.0####", $ci) + "f"); $vals.Add((-$pp[1] * 2.54).ToString("0.0####", $ci) + "f"); $vals.Add(($pp[2] * 2.54).ToString("0.0####", $ci) + "f")
			$vals.Add((-$q[0]).ToString("0.0#####", $ci) + "f"); $vals.Add(($q[1]).ToString("0.0#####", $ci) + "f"); $vals.Add((-$q[2]).ToString("0.0#####", $ci) + "f"); $vals.Add(($q[3]).ToString("0.0#####", $ci) + "f")
		}
	}
	[void]$sb.AppendLine("// $($clips[$k]): $($a.frames) cuadros a $($a.fps) fps")
	[void]$sb.AppendLine("static const int32 GStance$($k)Frames = $($a.frames);")
	[void]$sb.Append("static const float GStance$($k)[] = {")
	for ($i = 0; $i -lt $vals.Count; $i++) { if ($i % 14 -eq 0) { [void]$sb.Append("`n`t") }; [void]$sb.Append($vals[$i] + ", ") }
	[void]$sb.AppendLine("`n};")
}
[IO.File]::WriteAllText($Out, $sb.ToString(), (New-Object Text.UTF8Encoding $false))
"escrito $Out"
