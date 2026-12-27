param([string]$W,[string]$Tag,[string[]]$Sets,[string]$Dirs="walk_right,walk_left")
# un bloque por juego de cvars: quieto .1 + cada direccion 1.7 s grabada desde el segundo .5
$st=@("ads 1.5","ads+rec 0.1"); foreach($c in $Sets){ foreach($e in $c.Split(';')){ if($e.Trim()){ $st+="exec=$($e.Trim().Replace(' ','~')) 0.05" } }; $st+="ads 0.8"; foreach($d in $Dirs.Split(',')){ $st+="ads+$d 0.5"; $st+="ads+$d+rec 1.6" } }
& "$PSScriptRoot\rec.ps1" -Weapon $W -Tag $Tag -Steps $st
