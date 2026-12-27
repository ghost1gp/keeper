param([string]$Tag="a",[string]$Only="",[string]$EV="0",[string]$Yaw="-25",[string]$Dir="")
# Fotos de materiales con luces fijas -> <Dir>\<Tag>\*.png (por defecto Saved\MatStudio)
$Root=(Resolve-Path "$PSScriptRoot\..\..").Path; if(!$Dir){ $Dir="$Root\Saved\MatStudio" }
$env:STUDIO_OUT="$Dir\$Tag"; $env:STUDIO_PY="$PSScriptRoot\studio.py"; $env:STUDIO_ONLY=$Only; $env:STUDIO_EV=$EV; $env:STUDIO_YAW=$Yaw; New-Item -ItemType Directory -Force $env:STUDIO_OUT | Out-Null
$p=Start-Process 'D:\Program Files\Epic Games\UE_5.5\Engine\Binaries\Win64\UnrealEditor.exe' -ArgumentList ('"'+$Root+'\keeper.uproject" -ExecCmds="py import os;exec(open(os.environ[''STUDIO_PY'']).read())" -nosplash -nosound -unattended -log=studio.log') -PassThru
if(!$p.WaitForExit(480000)){ $p.Kill(); "se paso del tiempo" }
Select-String "$Root\Saved\Logs\studio.log" -Pattern '\[STUDIO\]|LogPython: Error' | % { $_.Line -replace '^.*?LogPython: ','' } | select -First 40
Get-ChildItem $env:STUDIO_OUT -Filter *.png | % { "$($_.Name) $($_.LastWriteTime.ToString('HH:mm:ss'))" }
