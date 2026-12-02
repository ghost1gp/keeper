# Corre una secuencia de cg_autoTest en /Game/proto a 60 fps fijos y copia el log.
# Uso: run_steps.ps1 <etiqueta> <carpeta_salida> "paso1" "paso2" ...   (cada paso = argumentos de cg_autoTest o "cmd:<comando>")
param([string]$Tag, [string]$OutDir, [Parameter(ValueFromRemainingArguments = $true)][string[]]$Steps)
$ue = "D:\Program Files\Epic Games\UE_5.5\Engine\Binaries\Win64\UnrealEditor.exe"
$proj = "D:\Unreal Projects\keeper\keeper.uproject"
$cmds = @("cg_fireLog 1", "cg_autoTest idle 6")
foreach ($s in $Steps) { if ($s.StartsWith("cmd:")) { $cmds += $s.Substring(4) } else { $cmds += "cg_autoTest $s" } }
$cmds += "cg_autoTest quit"
$log = "$Tag.log"
$a = @("`"$proj`"", "/Game/proto", "-game", "-windowed", "-ResX=960", "-ResY=540",
  "-ExecCmds=`"$($cmds -join ',')`"", "-log=$log", "-nosound")
# KEEPER_FPS: paso fijo (por defecto 60); 0 = tiempo real (para probar enganches con t.MaxFPS).
$fps = if ($env:KEEPER_FPS) { [int]$env:KEEPER_FPS } else { 60 }
if ($fps -gt 0) { $a += "-benchmark", "-fps=$fps" }
$p = Start-Process -FilePath $ue -ArgumentList $a -PassThru
if (-not $p.WaitForExit(420000)) { Write-Output "TIMEOUT $Tag (el juego sigue abierto)" }
New-Item -ItemType Directory -Force $OutDir | Out-Null
Copy-Item "D:\Unreal Projects\keeper\Saved\Logs\$log" (Join-Path $OutDir $log) -Force
Write-Output "OK $Tag"
