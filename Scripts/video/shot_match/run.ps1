param([string[]]$Steps,[string]$Log,[int]$Fps=60,[int]$W=1280,[int]$H=720)
$cmds=(($Steps | % { "cg_autoTest $_" }) + @("cg_autoTest quit")) -join ","
$p=Start-Process "D:\Program Files\Epic Games\UE_5.5\Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList ('"D:\Unreal Projects\keeper\keeper.uproject" /Game/proto -game -windowed -ResX='+$W+' -ResY='+$H+' -UseFixedTimeStep -FPS='+$Fps+' -log='+$Log+'.log -ExecCmds="'+$cmds+'"') -PassThru
$p.WaitForExit(500000) | Out-Null
