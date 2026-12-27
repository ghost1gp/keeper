param([string]$Script,[string]$Log='py.log')
$p=Start-Process 'D:\Program Files\Epic Games\UE_5.5\Engine\Binaries\Win64\UnrealEditor-Cmd.exe' -ArgumentList ('"D:\Unreal Projects\keeper\keeper.uproject" -run=pythonscript "-script='+$Script.Replace('\','/')+'" -nullrhi -unattended -nosplash -AllowCommandletAudio "-abslog=D:\Unreal Projects\keeper\Saved\Logs\'+$Log+'"') -PassThru -WindowStyle Hidden
$p.WaitForExit(280000)|Out-Null; "salida $($p.ExitCode)"
