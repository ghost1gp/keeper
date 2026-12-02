param([string]$Weapon = "m4", [string]$Tag = "a", [double]$Burst = 1.5, [string]$Extra = "")
# Mide el recoil por tiro ([FIRELOG], cg_fireLog 1) en cadera y en ADS, y el golpe de cámara ([CAMLOG]) de una ráfaga.
# Usa la carpeta del proyecto donde está este script (sirve en worktrees: Binaries enlazado).
$Root = (Resolve-Path "$PSScriptRoot\..\..").Path
$steps = @("idle 5", "exec=cg_fireLog~1 0.05", "exec=cg_testCamLog~1 0.05")
if ($Extra) { foreach ($e in $Extra.Split(";")) { $steps += "exec=$($e.Trim().Replace(" ", "~")) 0.05" } }
if ($Weapon -eq "m4") { $steps += @("slot2 3", "idle 1.5") }
$steps += @("seed=1+name=cadera+fire $Burst", "idle 1.5", "ads 1.0", "seed=1+name=ads+ads+fire $Burst", "ads 0.5")
$cmds = (($steps | ForEach-Object { "cg_autoTest $_" }) + @("cg_autoTest quit")) -join ","
$log = "firerec_$($Weapon)_$Tag.log"
$p = Start-Process -FilePath "D:\Program Files\Epic Games\UE_5.5\Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList ('"' + $Root + '\keeper.uproject" /Game/proto -game -windowed -ResX=960 -ResY=540 -UseFixedTimeStep -FPS=60 -log=' + $log + ' -ExecCmds="' + $cmds + '"') -PassThru
$p.WaitForExit(600000) | Out-Null
$L = "$Root\Saved\Logs\$log"
$v = @(); foreach ($l in (Select-String -Path $L -Pattern '\[FIRELOG\] SHOT (\d+) t=([0-9.]+) recoil p=(-?[0-9.]+) y=(-?[0-9.]+)')) { $g = $l.Matches[0].Groups; $v += [pscustomobject]@{ n = [int]$g[1].Value; t = [double]::Parse($g[2].Value, [Globalization.CultureInfo]::InvariantCulture); p = [double]::Parse($g[3].Value, [Globalization.CultureInfo]::InvariantCulture); y = [double]::Parse($g[4].Value, [Globalization.CultureInfo]::InvariantCulture) } }
"$Weapon tiros: $($v.Count)"
$groups = @($v | Where-Object { $_.n -le 40 }); 
$hip = @($v | Where-Object { $_.t -lt ($v[0].t + 4) }); $ads = @($v | Where-Object { $_.t -ge ($v[0].t + 4) })
foreach ($pair in @(@("cadera", $hip), @("ads", $ads))) { $a = $pair[1]; if ($a.Count -gt 0) { "{0,-7} n={1,3} |v| medio {2:F3} deg  |h| medio {3:F3}  suma vertical {4:F2}  primeros3: {5}" -f $pair[0], $a.Count, ($a | % { [math]::Abs($_.p) } | Measure-Object -Average).Average, ($a | % { [math]::Abs($_.y) } | Measure-Object -Average).Average, ($a | % { $_.p } | Measure-Object -Sum).Sum, (($a | select -First 3 | % { '{0:F2}' -f $_.p }) -join ' ') } }
