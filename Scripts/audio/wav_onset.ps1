param([Parameter(ValueFromRemainingArguments = $true)][string[]]$Files)
# Ataque de un .wav PCM (16/24/32 bit): tiempo del primer pico sobre el 50 % del máximo y del máximo absoluto.
# Sirve para alinear el foley con el movimiento de la animación (el transitorio del sonido cae en el cuadro del golpe).
foreach ($f in $Files) {
	$b = [System.IO.File]::ReadAllBytes($f)
	$ch = [BitConverter]::ToInt16($b, 22); $sr = [BitConverter]::ToInt32($b, 24); $bits = [BitConverter]::ToInt16($b, 34)
	$p = 12; $data = -1; $len = 0
	while ($p -lt $b.Length - 8) {
		$id = [System.Text.Encoding]::ASCII.GetString($b, $p, 4); $sz = [BitConverter]::ToInt32($b, $p + 4)
		if ($id -eq "data") { $data = $p + 8; $len = $sz; break }
		$p += 8 + $sz + ($sz % 2)
	}
	$bps = $bits / 8; $frame = $bps * $ch; $n = [Math]::Floor([Math]::Min($len, $b.Length - $data) / $frame)
	$env = New-Object double[] $n; $max = 0.0; $imax = 0
	for ($i = 0; $i -lt $n; $i++) {
		$o = $data + $i * $frame
		if ($bits -eq 16) { $v = [BitConverter]::ToInt16($b, $o) / 32768.0 }
		elseif ($bits -eq 24) { $v = ([int]$b[$o] -bor ([int]$b[$o + 1] -shl 8) -bor ([int]([sbyte]$b[$o + 2]) -shl 16)) / 8388608.0 }
		else { $v = [BitConverter]::ToSingle($b, $o) }
		$a = [Math]::Abs($v); $env[$i] = $a
		if ($a -gt $max) { $max = $a; $imax = $i }
	}
	$ion = 0; for ($i = 0; $i -lt $n; $i++) { if ($env[$i] -ge 0.5 * $max) { $ion = $i; break } }
	"{0}: {1:N3} s, ataque {2:N3} s, pico {3:N3} s ({4} Hz {5} bit)" -f [IO.Path]::GetFileName($f), ($n / $sr), ($ion / $sr), ($imax / $sr), $sr, $bits
}
