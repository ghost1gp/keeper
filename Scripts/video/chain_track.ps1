# Sigue parches cuadro a cuadro (cada cuadro contra el anterior, posiciones acumuladas).
# Uso: chain_track.ps1 -Dir <carpeta jpg> -Patches "a:x,y,w,h;b:x,y,w,h" [-R 12] -> "idx t a_x a_y b_x b_y ..."
param([string]$Dir, [string]$Patches, [int]$R = 12)
Add-Type -ReferencedAssemblies System.Drawing -Path "$PSScriptRoot\ana.cs"
$fs = Get-ChildItem "$Dir\f_*.jpg" | Sort-Object Name
$ps = $Patches.Split(';') | % { $a = $_.Split(':'); $n = $a[1].Split(',') | % { [int]$_ }; [pscustomobject]@{N=$a[0]; X=[double]$n[0]; Y=[double]$n[1]; W=$n[2]; H=$n[3]; CX=0.0; CY=0.0} }
$prev = [Ana]::Gray($fs[0].FullName)
$ci = [Globalization.CultureInfo]::InvariantCulture
$out = @()
for ($i = 0; $i -lt $fs.Count; $i++) {
  if ($i -eq 0) { $g = $prev } else { $g = [Ana]::Gray($fs[$i].FullName) }
  $t = ($fs[$i].BaseName -split '_')[2]
  $line = "$i $t"
  foreach ($p in $ps) {
    if ($i -gt 0) {
      $m = ([Ana]::Match($prev, $g, [int][math]::Round($p.X + $p.CX), [int][math]::Round($p.Y + $p.CY), $p.W, $p.H, $R)).Split(' ')
      # Match es contra la posición redondeada en $prev: se suma el desplazamiento
      $p.CX += [double]::Parse($m[0], $ci) + ([math]::Round($p.X + $p.CX) - ($p.X + $p.CX)) * 0
      $p.CY += [double]::Parse($m[1], $ci)
    }
    $line += " " + $p.CX.ToString("F2", $ci) + " " + $p.CY.ToString("F2", $ci)
  }
  $out += $line; $prev = $g
}
$out
