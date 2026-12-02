param([string]$Wav, [string]$Name = "keeper", [double]$From = 0, [double]$To = 13, [double]$Thr = -30)
# Promedio de los tiros sueltos de una grabación (keeper_fire_rec.ps1 o un video de MW19): bloque, colas y caídas.
# Cada tiro = primer milisegundo que supera $Thr dB después de 1,5 s de silencio relativo (el detector de agudos
# confundía reflexiones fuertes con el tiro).
Add-Type -Path "$PSScriptRoot\audio_ana.cs"
$ci = [Globalization.CultureInfo]::InvariantCulture
$env = @([AudioAna]::Env($Wav, $From, $To, 1) -split "`n" | Where-Object { $_ } | ForEach-Object { $p = $_ -split ' '; ,@([double]::Parse($p[0], $ci), [double]::Parse($p[1], $ci)) })
$singles = @(); $last = -9
foreach ($e in $env) { if ($e[1] -gt $Thr -and $e[0] - $last -gt 1.5) { $singles += $e[0] }; if ($e[1] -gt $Thr) { $last = $e[0] } }
$rows = foreach ($i in 0..($singles.Count - 1)) { $t = $singles[$i]; $u = if ($i + 1 -lt $singles.Count) { $singles[$i + 1] - 0.02 } else { $t + 2.4 }; [AudioAna]::Profile($Wav, "$Name $i", $t, $u) }
$rows
$num = { param($r, $k) [double]::Parse(([regex]::Match($r, "$k\s+(-?[0-9.]+)").Groups[1].Value), $ci) }
"{0} promedio de {1} tiros: " -f $Name, $rows.Count + ((("bloque", "temprana", "larga") | ForEach-Object { $k = $_; "{0} {1:F1}" -f $k, (($rows | ForEach-Object { & $num $_ $k }) | Measure-Object -Average).Average }) -join "  ")
