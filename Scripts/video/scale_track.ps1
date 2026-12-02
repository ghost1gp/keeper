param([string]$Dir, [int]$Ref, [string]$Tpl, [string]$Search, [double]$S0 = 0.5, [double]$S1 = 1.4, [double]$Ds = 0.02, [int]$Stride = 2, [int]$PosStep = 1)
# Tpl "x,y,w,h" en el cuadro Ref; Search "x,y,w,h" = rango del centro de la pieza en los demás cuadros.
Add-Type -ReferencedAssemblies System.Drawing -Path @("$PSScriptRoot\ana.cs", "$PSScriptRoot\scale_track.cs")
$t = $Tpl.Split(',') | % { [int]$_ }; $s = $Search.Split(',') | % { [int]$_ }
[ScaleTrack]::Run($Dir, $Ref, $t[0], $t[1], $t[2], $t[3], $s[0], $s[1], $s[2], $s[3], $S0, $S1, $Ds, $Stride, $PosStep)
