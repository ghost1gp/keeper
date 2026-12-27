function Rows($f, $t0, $t1) { [A4]::Bangs($f, $t0, $t1, -30, 40) -split "`n" | Select-Object -Skip 1 | Where-Object { $_.Trim() } | ForEach-Object { $c = $_.Trim() -split "\s+"; [pscustomobject]@{ t = [double]$c[0]; dT = [double]$c[1]; hi = [double]$c[2]; pre = [double]$c[3]; sub = [double]$c[4]; low = [double]$c[5]; mid = [double]$c[6]; hi2 = [double]$c[7]; mid2 = [double]$c[8] } } | Where-Object { $_.hi -gt -14 } }
function Grp($rows, $name, [scriptblock]$sel) { $r = @($rows | Where-Object $sel); if ($r.Count -eq 0) { return "{0,-16} -" -f $name }; $avg = { param($p) ($r | Measure-Object -Property $p -Average).Average }
 "{0,-16} n={1,2}  bang {2,6:F1}  clic {3,6:F1}  sub {4,6:F1}  low {5,6:F1}  mid {6,6:F1}  hi {7,6:F1}  mid2 {8,6:F1}" -f $name, $r.Count, (& $avg hi), (& $avg pre), (& $avg sub), (& $avg low), (& $avg mid), (& $avg hi2), (& $avg mid2) }
function Report($f, $hipS, $hipB, $adsB, $adsS) {
 $R = Rows $f 0.2 40
 Grp $R "cadera suelto" { $_.t -ge $hipS[0] -and $_.t -lt $hipS[1] -and $_.dT -gt 300 }
 Grp $R "cadera 1o raf" { $_.t -ge $hipB[0] -and $_.t -lt $hipB[1] -and $_.dT -gt 300 }
 Grp $R "cadera raf>=4" { $_.t -ge $hipB[0] -and $_.t -lt $hipB[1] -and $_.dT -lt 100 }
 Grp $R "ADS 1o raf" { $_.t -ge $adsB[0] -and $_.t -lt $adsB[1] -and $_.dT -gt 300 }
 Grp $R "ADS raf" { $_.t -ge $adsB[0] -and $_.t -lt $adsB[1] -and $_.dT -lt 100 }
 Grp $R "ADS suelto" { $_.t -ge $adsS[0] -and $_.t -lt $adsS[1] -and $_.dT -gt 300 } }
