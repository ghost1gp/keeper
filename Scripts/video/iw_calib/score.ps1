param([string[]]$Tags, [switch]$Detail, [string]$Video = "D:\Unreal Projects\keeper\Saved\ref\2026-12-11 03-21-09_audio16.wav")
# Uso: score.ps1 -Tags fin1,fin2 [-Detail]. Las grabaciones salen de Scripts/video/iw_fire_rec.ps1 -Tag <tag>.
# Video: audio PCM 16 bits del video de referencia (los rangos de tiempo de cada grupo son los de ese video y esa secuencia).
# Compara grabaciones iwfire_MP5_<tag> con el video en tercios de octava (40 Hz-16 kHz), 4 grupos x 3 ventanas.
$s = $PSScriptRoot
if (-not ("SP" -as [type])) { Add-Type -TypeDefinition ((Get-Content "$s\ana2.cs" -Raw) + "`n" + (Get-Content "$s\spec.cs" -Raw)) }
. "$s\report.ps1"
$V = $Video; $Rec = "D:\Unreal Projects\keeper\Saved\AudioRec"
$IC = [Globalization.CultureInfo]::InvariantCulture
function Sel($f, $rng, $burst) { $rows = Rows $f 0.2 40; ($rows | Where-Object { $_.t -ge $rng[0] -and $_.t -lt $rng[1] -and ($(if ($burst) { $_.dT -lt 100 } else { $_.dT -gt 300 })) } | ForEach-Object { $_.t.ToString($IC) }) -join ";" }
$cases = @( @("cad suelto", @(2.3,7), @(0.2,5.4), $false), @("cad rafaga", @(7.5,12.3), @(5.4,11), $true), @("ADS rafaga", @(17.3,20.3), @(16.5,20.5), $true), @("ADS suelto", @(21,26), @(20.5,26), $false) )
$wins = @(@(-2,30), @(30,120), @(120,500)); $bands = 1..27
if (-not $script:VCache) { $script:VCache = @{} }
foreach ($tag in $Tags) {
  $K = "$Rec\iwfire_MP5_$tag.wav"; $all = @(); $rowsOut = @()
  foreach ($c in $cases) {
    $tk = Sel $K $c[2] $c[3]
    foreach ($w in $wins) {
      $key = "$($c[0])|$($w[0])"
      if (-not $script:VCache.ContainsKey($key)) { $tv = Sel $V $c[1] $c[3]; $script:VCache[$key] = [SP]::Third($V, $tv, $w[0], $w[1], "m") }
      $a = $script:VCache[$key]; $b = [SP]::Third($K, $tk, $w[0], $w[1], "m")
      $d = $bands | ForEach-Object { $b[$_] - $a[$_] }; $all += $d
      $lo = ($d[2..6] | Measure-Object -Average).Average      # 63-125
      $mi = ($d[8..13] | Measure-Object -Average).Average     # 250-800
      $hi = ($d[19..24] | Measure-Object -Average).Average    # 3,15-10 kHz
      $ab = ($d | ForEach-Object { [math]::Abs($_) } | Measure-Object -Average).Average
      $rowsOut += "{0,-11} {1,4}..{2,-4} |err| {3,4:F1}  graves {4,5:F1}  medios {5,5:F1}  agudos {6,5:F1}" -f $c[0], $w[0], $w[1], $ab, $lo, $mi, $hi
      if ($Detail) { $rowsOut += "      " + (($bands | ForEach-Object { "{0}:{1:F0}" -f [SP]::Centers[$_], ($b[$_] - $a[$_]) }) -join " ") } } }
  $tot = ($all | ForEach-Object { [math]::Abs($_) } | Measure-Object -Average).Average
  "===== $tag  error medio {0:F2} dB" -f $tot; $rowsOut }

