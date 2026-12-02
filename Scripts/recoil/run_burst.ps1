# Graba la referencia de recoil de una arma: 3 x (cargador ADS + vuelta, ráfaga en cadera + vuelta, tiro aislado).
# Uso: run_burst.ps1 <etiqueta> <M4|Kastov> <carpeta_salida>
param([string]$Tag, [string]$Weapon, [string]$OutDir)
$ue = "D:\Program Files\Epic Games\UE_5.5\Engine\Binaries\Win64\UnrealEditor.exe"
$proj = "D:\Unreal Projects\keeper\keeper.uproject"
$steps = @("cg_fireLog 1", "cg_autoTest idle 6")
if ($Weapon -eq "M4") { $steps += "cg_autoTest slot2 2.6" }
for ($i = 0; $i -lt 3; $i++) {
  $steps += "cg_autoTest ads 1.0", "cg_autoTest ads+fire 3.2", "cg_autoTest ads+release 1.5",
            "cg_autoTest reload 3.5", "cg_autoTest idle 0.5",
            "cg_autoTest fire 0.75", "cg_autoTest release 1.5",
            "cg_autoTest fire 0.05", "cg_autoTest release 1.2",
            "cg_autoTest reload 3.5", "cg_autoTest idle 0.5"
}
$steps += "cg_autoTest quit"
$log = "$Tag.log"
$args = @("`"$proj`"", "/Game/proto", "-game", "-windowed", "-ResX=960", "-ResY=540",
  "-ExecCmds=`"$($steps -join ',')`"", "-log=$log", "-benchmark", "-fps=60", "-nosound")
$p = Start-Process -FilePath $ue -ArgumentList $args -PassThru
if (-not $p.WaitForExit(420000)) { $p.Kill(); Write-Output "TIMEOUT $Tag" }
New-Item -ItemType Directory -Force $OutDir | Out-Null
Copy-Item "D:\Unreal Projects\keeper\Saved\Logs\$log" (Join-Path $OutDir $log) -Force
Write-Output "OK $Tag -> $OutDir\$log"
