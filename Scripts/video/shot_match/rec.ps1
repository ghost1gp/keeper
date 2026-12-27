param([string]$Weapon,[string]$Tag,[string[]]$Steps,[int]$W=1920,[int]$H=1080,[int]$Fps=60)
# corre los pasos (los que lleven +rec graban cada cuadro) y mueve los PNG a kf\<Tag>\00001.png
$s=Split-Path $MyInvocation.MyCommand.Path; $d='D:\Unreal Projects\keeper\Saved\Screenshots\WindowsEditor'; $t0=Get-Date
& "$s\run.ps1" -Steps (@("idle 5","exec=cg_giveWeapon~$Weapon 3")+$Steps) -Log "kf_$Tag" -W $W -H $H -Fps $Fps
$o="$s\kf\$Tag"; if(Test-Path $o){ Get-ChildItem $o -Filter *.png | Remove-Item }; New-Item -ItemType Directory -Force $o | Out-Null
$f=Get-ChildItem $d -Filter *.png | ? LastWriteTime -ge $t0 | Sort Name; $i=0; foreach($x in $f){ $i++; Move-Item $x.FullName ("$o\{0:d5}.png" -f $i) }; "$Tag cuadros $i"

